# GNSSpot Domain Language

This glossary defines the core concepts of the GNSSpot system. All architecture
discussions, ADRs, and code reviews use these terms consistently.

## System Concepts

- **Config Stack** — the modules responsible for device configuration and
  connectivity: AppConfig (ConfigStore-backed settings), WiFiManager (STA
  state machine with AP fallback trigger), DevicePortal with PortalRoutes
  (web UI, REST API, config AP, firmware OTA) and SerialCli (serial
  commands). These form the non-GPS operational backbone.

- **GPS Pipeline** — the end-to-end flow from GNSS hardware to parsed data
  consumers: Serial UART → NMEA sentence buffering → TinyGPS++ parsing →
  GpsDataAssembler extraction → GPSDataHub publication.

- **NMEA Pipeline** — the fan-out path for raw NMEA sentences: GPS Pipeline
  deposits sentences into the NmeaRingBuffer; NmeaDispatcher consumes and
  fans out to NmeaServer (TCP) and NmeaMqttBridge (MQTT).

- **MQTT Pipeline** — all MQTT publishing paths: parsed GPS JSON via
  MqttPublisher (subscribed to GPSDataHub), and raw NMEA via
  NmeaMqttBridge (driven by NmeaDispatcher). Both flow through the
  IMqttPublisher seam.

- **Display Pipeline** — the status rendering path: StatusCollector polls
  GPSDataHub, LastFixStore, WiFiManager, NmeaServer, and MqttPublisher for a
  StatusData snapshot; TftStatus renders it to TftDisplay on a periodic
  FreeRTOS tick.

- **Remembered Fix** — the last valid GNSS position persisted in NVS by
  LastFixStore. It is display-only: when no live fix exists, the TFT shows its
  coordinates while fix, satellites and HDOP stay `--`. The `Age:` row is
  always visible: `--` until a fix has been stored, then the stored age.

## Data Structures

- **GPSData** — the canonical parsed GNSS data struct. Contains position,
  altitude, fix type, satellite count, DOP values, and UTC timestamp.
  Defined in GpsDataTypes; produced by GpsDataAssembler; consumed via
  GPSDataHub.

- **StatusData** — a display-oriented snapshot struct aggregating GPS,
  remembered fix (`hasStoredFix`, `fixAgeSec`), WiFi, NMEA server, and MQTT
  state. Produced by StatusCollector; consumed by TftStatus.

- **LastFix** — a persisted position snapshot with UTC timestamp. Produced by
  LastFixStore; consumed by StatusCollector when no live fix is available.

- **NMEA Sentence** — a raw ASCII string conforming to NMEA-0183 format
  (e.g. `$GPGGA,...`). Produced by the GPS module over UART; transported
  through the NMEA Pipeline without parsing.

- **Fix** — a GPS position solution. Three states: None (no position),
  2D (horizontal only), 3D (horizontal + altitude). Stored in
  GPSData.FixType.

- **DOP** — Dilution of Precision values (PDOP, HDOP, VDOP) extracted from
  GSA sentences to qualify fix accuracy. Stored in GPSData.

## Communication Primitives

- **Hub** — a pub/sub mechanism where producers publish data and consumers
  subscribe for notifications. In GNSSpot: GPSDataHub publishes GPSData;
  MqttPublisher subscribes for JSON publishing; StatusCollector polls for
  display snapshots.

- **Ringbuffer** — a lock-free, fixed-size circular buffer for inter-task
  communication. In GNSSpot: NmeaRingBuffer transports raw NMEA sentences
  from the GPS task to the NMEA dispatcher task.

- **Dispatcher** — a single-consumer, multi-subscriber fan-out for a
  ringbuffer. Reads items sequentially and invokes all registered callbacks
  synchronously. In GNSSpot: NmeaDispatcher fans out NMEA sentences.

- **Bridge** — a stateless adapter that translates between two domains
  without owning resources. In GNSSpot: NmeaMqttBridge translates
  NmeaDispatcher callbacks into IMqttPublisher::publish() calls.

- **Collector** — a read-only aggregator that polls multiple data sources
  and returns a composite snapshot. In GNSSpot: StatusCollector gathers
  from four sources into StatusData.

- **Seam** — a point in the architecture where behaviour can be altered by
  substituting an adapter without changing the callers. In GNSSpot:
  IMqttPublisher is the primary seam, with MqttPublisher and
  NmeaMqttBridge as adapters.

- **Adapter** — a concrete implementation behind a seam. MqttPublisher
  adapts PubSubClient to the IMqttPublisher interface; NmeaMqttBridge
  adapts NmeaDispatcher callbacks to the same interface.

## Timing and Synchronisation

- **PPS** — Pulse Per Second, a hardware signal from the GNSS module on a
  dedicated GPIO. Used for sub-microsecond RTC discipline via interrupt.

- **RTC Discipline** — the two-phase process of aligning the ESP32 system
  clock to GPS time: Phase 1 uses NMEA time-of-day + PPS for initial
  absolute sync; Phase 2 uses PPS edges for ongoing sub-second correction.

## Operational Concepts

- **Topic** — an MQTT topic path. GNSSpot topics follow the pattern
  `{topicBase}/gnss` (parsed JSON), `{topicBase}/status` (LWT), and
  `{topicBase}/nmea/raw/{type}` (raw sentences per NMEA type).

- **LWT** — Last Will and Testament, an MQTT retained message
  ("offline") published by the broker when the client disconnects
  unexpectedly.
