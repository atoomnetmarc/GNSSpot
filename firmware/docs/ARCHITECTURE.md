# GNSSpot Architecture

## Module Overview

```
┌──────────────────────────────────────────────────────────────────┐
│  setup() — Dependency Injection Wiring                           │
│  [src/main.cpp]                                                  │
├──────────────────────────────────────────────────────────────────┤
│  Config Stack                                                    │
│  ┌───────────┐ ┌────────────┐ ┌──────────────┐ ┌──────────┐      │
│  │ AppConfig │ │WiFiManager │ │ DevicePortal │ │SerialCli │      │
│  │ (Config-  │ │(STA + AP   │ │+PortalRoutes │ │ (serial  │      │
│  │  Store)   │ │ fallback)  │ │(UI, REST, AP)│ │ commands)│      │
│  └───────────┘ └────────────┘ └──────────────┘ └──────────┘      │
│                                                                  │
│  ┌───────────────────────────────────────────────────┐           │
│  │                GPS Pipeline                        │           │
│  │  Serial2 → gpsTask (FreeRTOS)                     │           │
│  │         → GpsDataAssembler (pure function)        │           │
│  │         → GPSDataHub (pub/sub)                    │           │
│  │         → NmeaRingBuffer (raw NMEA adapter)       │           │
│  └───────────────────────────────────────────────────┘           │
│                                                                  │
│  ┌───────────────────────────────────────────────────┐           │
│  │              NMEA Pipeline                         │           │
│  │  NmeaRingBuffer → NmeaDispatcher                  │           │
│  │                → NmeaServer (TCP/mDNS)            │           │
│  │                → NmeaMqttBridge (raw NMEA MQTT)   │           │
│  └───────────────────────────────────────────────────┘           │
│                                                                  │
│  ┌───────────────────────────────────────────────────┐           │
│  │              MQTT Pipeline                         │           │
│  │  GPSDataHub → MqttPublisher (FreeRTOS)            │           │
│  │            → PubSubClient                         │           │
│  │            → JSON (GPSData) topics                │           │
│  │            → retained gnss/last (last fix)        │           │
│  │  NmeaDispatcher → NmeaMqttBridge → IMqttPublisher │           │
│  │            → raw NMEA topics                      │           │
│  └───────────────────────────────────────────────────┘           │
│                                                                  │
│  ┌───────────────────────────────────────────────────┐           │
│  │              Display Pipeline                      │           │
│  │  GPSDataHub ┐                                     │           │
│  │  WiFiManager ├→ StatusCollector → TftStatus       │           │
│  │  NmeaServer  │   (data snapshot)    (renderer)    │           │
│  │  MqttPublisher┘                                   │           │
│  │              TftDisplay (ILI9341 via TFT_eSPI)    │           │
│  └───────────────────────────────────────────────────┘           │
└──────────────────────────────────────────────────────────────────┘
```

## Library Structure

- Library code in `lib/<Name>/src/`
- Application code in `src/`
- All module instances created as `static` globals in [`src/main.cpp`](src/main.cpp)
- Dependencies injected via `begin()` methods, not constructors (consistent with Arduino initialization model)
- Forward declarations in headers minimize coupling

| Library | Purpose |
|---------|---------|
| `AppConfig` | ConfigStore wrapper — core keys (hostname, WiFi networks, time, portal password) plus the GNSSpot extension (MQTT, NMEA, AP password) |
| `WiFiManager` | Poll-based STA state machine over the stored networks + callback observer, AP fallback trigger |
| `PortalRoutes` | GNSSpot routes and status fields for DevicePortal — GNSS data with live or remembered position, settings, screenshot, dox-free and AP screen toggles, BIOS boot, reboot, factory reset |
| `GpsParser` | Serial2 NMEA reading, TinyGPS++ parsing, PPS clock sync |
| `GpsDataAssembler` | Pure function — extracts `GPSData` from `TinyGPSPlus` (host-testable) |
| `GpsDataHub` | Thread-safe GPSData pub/sub with FreeRTOS task notification |
| `GpsDataTypes` | `GPSData` struct — shared data contract |
| `LastFixPolicy` | Pure write policy, age helpers and `ILastFixStore` seam (host-testable) |
| `LastFixStore` | NVS-backed last valid fix using `LastFixPolicy` |
| `NmeaRingBuffer` | Adapter over FreeRTOS ringbuf — creation, send, receive, drop counting |
| `NmeaDispatcher` | Ringbuffer consumer — fan-out to `std::function` subscribers |
| `NmeaServer` | NMEA-0183 TCP server (port 10110) + mDNS advertisement (dual-stack IPv4/IPv6) |
| `NmeaMqttBridge` | Bridge: NmeaDispatcher callback → `IMqttPublisher::publish()` raw NMEA topics |
| `MqttPublisher` | FreeRTOS task + PubSubClient wrapper — GPS JSON, status, broker connect/reconnect |
| `StatusCollector` | Polls GPSDataHub, LastFixStore, WiFiManager, NmeaServer, MqttPublisher → `StatusData` snapshot |
| `BiosBoot` | Retro BIOS POST animation — runs during startup, non-blocking FreeRTOS task |
| `TftDisplay` | Low-level ILI9341 adapter via TFT_eSPI |
| `TftStatus` | CP437 layout renderer — consumes `StatusData`, renders to `TftDisplay` |

### External Libraries

| Library | Purpose |
|---------|---------|
| `ConfigStore` | Typed NVS-backed store with an extension hook for app keys |
| `DevicePortal` | Async web server, UI shell (Device, Settings, WiFi, Time, Firmware tabs), session login, SSE state stream, OTA upload, config AP with captive DNS |
| `SerialCLI` | Command line on the USB serial port |

The web UI is the DevicePortal shell. [`webui/app-extra.js`](../webui/app-extra.js) adds the GNSS tab (MQTT, NMEA, AP password, reboot, factory reset) and the Display tab (TFT screenshot, dox-free and AP screen toggles, BIOS boot). The DevicePortal generator gzips `webui/` into `include/WebContent.h` at build time. Write routes require an unlocked session unless no portal password is set or the config AP is active.

The serial CLI registers the ConfigStore commands (`hostname`, `time`) plus `status`, `wifi`, `portal`, `mqtt`, `display`, `info`, `heap`, `tasks`, `reboot` and `factoryreset` in [`src/SerialCliCommands.cpp`](../src/SerialCliCommands.cpp).

## FreeRTOS Tasks

| Task | Module | Purpose |
|------|--------|---------|
| `gps` | [`lib/Gps/src/GpsParser.cpp`](lib/Gps/src/GpsParser.cpp) | Read Serial2, parse NMEA with TinyGPS++, publish to GPSDataHub + NmeaRingBuffer |
| `nmeaDisp` | [`lib/NmeaDispatcher/src/NmeaDispatcher.cpp`](lib/NmeaDispatcher/src/NmeaDispatcher.cpp) | Consume NmeaRingBuffer, fan-out to NmeaServer + NmeaMqttBridge |
| `publisherTask` | [`lib/MqttPublisher/src/MqttPublisher.cpp`](lib/MqttPublisher/src/MqttPublisher.cpp) | Wait on GPSDataHub notifications, publish GPS JSON to MQTT, auto-reconnect |
| `bios` | [`lib/BiosBoot/src/BiosBoot.cpp`](lib/BiosBoot/src/BiosBoot.cpp) | Retro BIOS boot animation — runs ~8.5s during init, then hands off to TftStatus |
| `statusTask` | [`lib/TftStatus/src/TftStatus.cpp`](lib/TftStatus/src/TftStatus.cpp) | Periodic TFT refresh — polls StatusCollector, renders StatusData snapshot |

## Data Flow

### GPS → Consumers
```
Serial2 (U-blox)
  → gpsTask [FreeRTOS]
    → TinyGPS++ encode
    → GpsDataAssembler::assemble() (pure function)
    → GPSDataHub.publish(GPSData)
      → MqttPublisher (JSON + retained gnss/last via GPSDataHub notification)
    → NmeaRingBuffer.send() (raw NMEA)
      → NmeaDispatcher
        → NmeaServer (TCP port 10110)
        → NmeaMqttBridge → IMqttPublisher::publish() (raw NMEA MQTT topic)
  → TftStatus ← StatusCollector ← GPSDataHub.getLatestData()
                StatusCollector → LastFixStore.observe() (valid fix only)
                StatusCollector ← LastFixStore.get() (no live fix)
```

### Remembered Fix
```
Valid GPSData (fix != NONE)
  → LastFixStore.observe(lat, lon, alt, UTC now)
    → write when: no stored fix, or (>100 m and >=1 h), or >=24 h heartbeat
  → NVS namespace "gnsspot_fix" (lf_lat, lf_lon, lf_alt, lf_time)
  → StatusData.hasStoredFix + fixAgeSec → TftStatus age row
  → MqttPublisher → gnss/last (retained, on connect when no live fix)
```

### WiFi State Machine
```
WiFiManager (tries the stored networks in order)
  → onConnected callback:
    → SNTP sync request
    → NmeaDispatcher.start()
    → NmeaServer.start() + mDNS
    → MQTT broker connect + NmeaMqttBridge.setEnabled()
  → onDisconnected callback:
    → NmeaServer.stop()
    → NmeaDispatcher.stop()
  → onAPFallback callback (after 2 failed cycles):
    → DevicePortal.startConfigAp() (WPA2, AppConfig AP password)
  → onStopAP callback (station connects while a fallback AP runs):
    → DevicePortal.stopConfigAp()
DevicePortal
  → ApStateCallback → WiFiManager.setAPActive()
  → CredentialsChangedCallback → loop() → WiFiManager.reconnect()
```

## Key Design Decisions

- **No dynamic allocation during operation**: All module instances are static globals
- **Poll-based WiFi state machine**: WiFiManager polls `WiFi.status()` in `update()` with connection timeout (15s) per network, explicit `WiFi.disconnect()` before retry, exponential backoff (5s→60s), and delayed AP fallback after 2 failed cycles. No dependency on Arduino WiFi events.
- **DevicePortal owns the config AP**: WiFiManager only triggers it. The station keeps retrying while the AP runs. A fallback AP, or an AP during a WiFi credentials change, stops once the station connects. An AP started at boot without networks, or with `portal on`, stays up until a network is saved or `portal off`.
- **Callback-based WiFi integration**: WiFiManager fires `std::function` callbacks on state changes (preserved from poll-based engine)
- **Pub/sub for GPS data**: GPSDataHub decouples GPS parser from consumers via FreeRTOS task notification
- **Ringbuffer for NMEA**: Lock-free IPC between GPS task and NMEA dispatcher, encapsulated in `NmeaRingBuffer`
- **IMqttPublisher interface**: Enables mock-based testing — two real adapters (`MqttPublisher` for JSON, `NmeaMqttBridge` for raw NMEA)
- **StatusCollector horizontal split**: Data gathering and rendering are separate concerns — `renderData(StatusData)` is a pure function, testable without hardware
- **GpsDataAssembler pure function**: GPS data extraction is separated from I/O concerns, host-testable with recorded NMEA sentences
- **Remembered fix never feeds NMEA output**: a cached position is shown with `--` for fix, satellites and HDOP plus an explicit age, and is published as retained state on `{topicBase}/gnss/last`
- **Bounded NVS writes**: movement >100 m is rate-limited to one write per hour, with a 24 h heartbeat for stationary devices
