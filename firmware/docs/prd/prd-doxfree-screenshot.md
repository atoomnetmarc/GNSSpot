# PRD: Doxing-Free Screenshot Mode

## Problem Statement

GNSSpot displays sensitive operational data on its TFT screen: GPS coordinates,
WiFi SSID, IP address, NMEA client counts, and mDNS hostnames. When a user wants
to share a screenshot — for debugging, community posts, or documentation — they
inadvertently expose real GPS location, network topology, and device identity.

The user must either
manually redact the image after saving, or avoid sharing screenshots entirely.

## Solution

A toggle in the WebUI System tab enables "doxing-free" mode. When active, the
TFT display replaces sensitive data with fake placeholder values. The screenshot
feature captures the sanitized display automatically — no post-processing needed.

The toggle is **volatile** — it resets to off on reboot. This prevents accidental
persistent sanitization and keeps the NVS clean.

### Fake Data

| Field         | Fake Value      |
| ------------- | --------------- |
| GPS Latitude  | `52.133438`     |
| GPS Longitude | `6.006702`      |
| GPS Altitude  | `42.0 m`        |
| GPS Fix       | `3D`            |
| Satellites    | `12`            |
| HDOP          | `0.8`           |
| Time          | `13:37:37 UTC`  |
| Date          | `2026-05-23`    |
| WiFi SSID     | `MyWiFi`        |
| WiFi RSSI     | `-42 dBm`       |
| IP Address    | `192.168.1.100` |
| AP Password   | `doxfree`       |
| NMEA Clients  | `4/10`          |
| mDNS Hostname | `gnsspot`       |

### Non-Sanitized Fields

The following fields are left untouched — they contain no sensitive data:

- WiFi mode (AP/STA), connection state
- NMEA server running state, mDNS enabled state
- MQTT connected state
- VDOP, PDOP (not shown on display, available via MQTT only)

## Architecture

The sanitization happens in [`StatusCollector::collect()`](lib/StatusCollector/src/StatusCollector.cpp),
the single choke point where all display data converges. After gathering real data
from GPSDataHub, WiFiManager, NmeaServer, and MqttPublisher, the `sanitize()` method
overwrites sensitive fields if the volatile `mDoxFreeEnabled` flag is set.

[`TftStatus::renderData()`](lib/TftStatus/src/TftStatus.cpp) is a pure function —
it renders whatever `StatusData` it receives, with no knowledge of dox-free mode.
The screenshot feature captures whatever is on the physical TFT, so sanitized
screenshots require no changes to screenshot code.

### Data Flow

```
WebUI Toggle → POST /api/doxfree → WebServer → StatusCollector::setDoxFreeEnabled()
                                                      ↓
                                              mDoxFreeEnabled = true (volatile)
                                                      ↓
TFT refresh (1s) → StatusCollector::collect() → sanitize(data) → TftStatus::renderData()
                                                      ↓
                                              Screenshot captures sanitized TFT
```

## User Stories

1. As a developer, I want to share a GNSSpot screenshot in a public forum without
   revealing my GPS location or network details, so that I can ask for help safely.
2. As a hackerspace operator, I want to document the device display for onboarding
   materials without exposing the actual WiFi credentials or IP addresses.
3. As a firmware maintainer, I want the dox-free mode to reset on reboot, so that
   I never accidentally leave the device in sanitized mode after a debugging session.
4. As a user, I want a single toggle to switch between real and sanitized display,
   so that I can capture both real and safe screenshots without complex workflows.

## Testing Decisions

The `sanitize()` method writes directly to `StatusData` fields — plain data
assignment with no side effects. A host test can verify that all sensitive
fields are overwritten with the expected fake values and that non-sensitive
fields pass through unchanged. The volatile flag behavior (reset on construction)
is verified by the existing test infrastructure.

Manual verification: toggle dox-free ON in WebUI, verify TFT shows fake GPS coords
(`52.133438, 6.006702`), fake time (`13:37:37 UTC`), fake WiFi (`MyWiFi`, `-42 dBm`,
`192.168.1.100`), fake clients (`4/10`). Capture screenshot, verify PNG contains
fake data. Toggle OFF, verify real data returns. Reboot device, verify dox-free
is OFF by default.

## Out of Scope

- Per-field customization of fake data (all fake values are compile-time constants)
- Sanitizing MQTT-published data (only the TFT display is affected)
- Sanitizing the WebUI status API response (real data is visible in the browser)
- Persisting dox-free mode across reboots (intentionally volatile)
- Sanitizing in AP mode config prompt (AP mode shows setup instructions, not operational data)
