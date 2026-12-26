# GNSSpot Domain Language

This glossary defines the core concepts of the GNSSpot system. All architecture
discussions, ADRs, and code reviews use these terms consistently.

## System Concepts

- **Config Stack** — the modules responsible for device configuration and
  connectivity: AppConfig (ConfigStore-backed settings), WiFiManager (STA
  state machine with AP fallback trigger), DevicePortal with PortalRoutes
  (web UI, REST API, config AP, firmware OTA) and SerialCli (serial
  commands). Together they do the work that is not about GPS.

- **GPS Pipeline** — the path from the GNSS hardware to the consumers of
  parsed data: Serial UART → NMEA sentence buffering → TinyGPS++ parsing →
  GpsDataAssembler extraction → GPSDataHub publication.

- **NMEA Pipeline** - the path that distributes raw NMEA sentences. The GPS Pipeline puts sentences into the NmeaRingBuffer. NmeaDispatcher reads them and passes each one to NmeaServer (TCP) and NmeaMqttBridge (MQTT).

- **MQTT Pipeline** — all MQTT publishing paths: parsed GPS JSON via
  MqttPublisher (subscribed to GPSDataHub), and raw NMEA via
  NmeaMqttBridge (driven by NmeaDispatcher). Both flow through the
  IMqttPublisher seam.

- **Display Pipeline** — the status rendering path: StatusCollector polls
  GPSDataHub, LastFixStore, WiFiManager, NmeaServer, and MqttPublisher for a
  StatusData snapshot; TftStatus renders it to TftDisplay on a periodic
  FreeRTOS tick.

- **Remembered Fix** — the last valid GNSS position persisted in NVS by
  LastFixStore. It never feeds NMEA output. A live fix is a position
  that the GNSS module refreshed in the last 5 seconds. When no live fix exists, the TFT and
  the web UI show its coordinates, and MQTT clients get it on
  `{topicBase}/gnss/last`. On the TFT, fix, satellites and HDOP then stay `---`. The `Age:` row is
  always visible: `--` until a fix has been stored, then the stored age.

## Data Structures

- **GPSData** — the canonical parsed GNSS data struct. Contains position,
  altitude, fix type, satellite count, DOP values, speed, course, and UTC timestamp.
  Defined in GpsDataTypes; produced by GpsDataAssembler; consumed via
  GPSDataHub.

- **StatusData** — a display-oriented snapshot struct aggregating GPS,
  remembered fix (`hasStoredFix`, `fixAgeSec`), WiFi, NMEA server, and MQTT
  state. Produced by StatusCollector; consumed by TftStatus.

- **LastFix** — a persisted position snapshot with UTC timestamp. Produced by
  LastFixStore; consumed by StatusCollector, MqttPublisher and PortalRoutes when no
  live fix is available.

- **NMEA Sentence** — a raw ASCII string conforming to NMEA-0183 format
  (e.g. `$GPGGA,...`). Produced by the GPS module over UART; transported
  through the NMEA Pipeline without parsing.

- **Fix** — a GPS position solution. Three states: None (no position),
  2D (horizontal only), 3D (horizontal + altitude). Stored in
  GPSData.FixType.

- **DOP** — Dilution of Precision values (PDOP, HDOP, VDOP) extracted from
  GSA sentences to qualify fix accuracy. Stored in GPSData.

## Communication Primitives

- **Hub** — a publish/subscribe (pub/sub) mechanism: producers publish data
  and consumers subscribe to notifications. In GNSSpot: GPSDataHub publishes GPSData;
  MqttPublisher subscribes for JSON publishing; StatusCollector polls for
  display snapshots.

- **Ringbuffer** — a fixed-size circular buffer for inter-task
  communication. In GNSSpot: NmeaRingBuffer transports raw NMEA sentences
  from the GPS task to the NMEA dispatcher task.

- **Dispatcher** - the single consumer of a ringbuffer, which passes each item to many subscribers (fan-out). It reads items one by one and calls all registered callbacks synchronously. In GNSSpot: NmeaDispatcher fans out NMEA sentences.

- **Bridge** — a stateless adapter that translates between two domains
  without owning resources. In GNSSpot: NmeaMqttBridge translates
  NmeaDispatcher callbacks into IMqttPublisher::publish() calls.

- **Collector** - a read-only module that polls several data sources and combines the results into one snapshot. In GNSSpot: StatusCollector gathers from five sources into StatusData.

- **Seam** - a place in the architecture where you can change behaviour by swapping an adapter, without changing the callers. In GNSSpot: IMqttPublisher is the primary seam, with MqttPublisher as its adapter. Host tests swap in a mock.

- **Adapter** — a concrete implementation behind a seam. MqttPublisher
  adapts PubSubClient to the IMqttPublisher interface. NmeaMqttBridge is not an
  adapter of this seam, but a caller.

## Timing and Synchronisation

- **PPS** — Pulse Per Second, a hardware signal from the GNSS module on a
  dedicated GPIO. An interrupt timestamps each pulse. The GPS task uses it for RTC discipline to ~10 ms.

- **RTC Discipline** - keeping the ESP32 system clock (RTC, real-time clock) aligned to GPS time. Phase 1 sets the absolute time from the NMEA time + PPS. The NMEA time received before a pulse belongs to the previous second, so the pulse starts the next one. Every minute the GPS task compares the whole second with GPS time and repeats phase 1 when they differ. Phase 2 uses PPS edges to keep correcting the sub-second part when it is off by more than 1 ms. The GPS task handles an edge up to ~10 ms late, because it polls every 10 ms.

## Operational Concepts

- **Topic** — an MQTT topic path. GNSSpot topics follow the pattern
  `{topicBase}/gnss` (parsed JSON), `{topicBase}/gnss/last` (last known
  position), `{topicBase}/status` (LWT), and
  `{topicBase}/nmea/raw/{type}` (raw sentences per NMEA type).

- **LWT** — Last Will and Testament, an MQTT retained message
  ("offline") published by the broker when the client disconnects
  unexpectedly.
