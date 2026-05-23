# PRD: MQTT Device Discovery & Version Standardization

## Problem Statement

GNSSpot is designed as a hackerspace integration hub — a device that publishes GNSS data via NMEA TCP and MQTT for others to build upon. However, when a hackerspace visitor first encounters the device on the network, they cannot discover what it is, what services it offers, or how to connect to it.

Currently, the only MQTT topic published with the retained flag is `{topicBase}/status` (an LWT "online"/"offline" message). A visitor running `mosquitto_sub -t '#' -v` sees nothing that identifies the device, its IP addresses, its mDNS hostname, its firmware version, or its capabilities. They must already know what GNSSpot is and which topics it publishes to — defeating the purpose of a discoverable integration hub.

Additionally, the product name "GNSSpot" and version "v1.0" are hardcoded as raw strings in seven different source files. Changing the product name or bumping the version requires finding and editing every occurrence manually. There is no single source of truth.

## Solution

### Version Standardization
A single `Version` namespace provides the canonical product name and version, injected at compile time via PlatformIO build flags. All hardcoded "GNSSpot" and "v1.0" strings are replaced with `Version::Name`, `Version::Number`, or `Version::FullLabel`. The hostname derivation logic in the NMEA Server and MQTT Publisher uses `Version::Name` (lowercased) as its base, making the mDNS hostname automatically follow any product rename.

### MQTT Device Discovery
Nine new MQTT topics are introduced in two layers:

**Discovery Layer (6 topics, all retained)** — published once when the MQTT connection is established. These topics give a new subscriber immediate, complete knowledge of the device: its hostname, network addresses (IPv4 and all IPv6), WiFi mode and signal strength, NMEA TCP port, mDNS service type, firmware version and build date, SDK version, a machine-readable list of capabilities, the current configuration toggle states, and the last boot reason with timestamp.

**Telemetry Layer (3 topics, periodic, not retained)** — published on regular intervals: WiFi RSSI (30s) for signal quality monitoring, NMEA server stats including client count and sentence drops (10s), and system health including free heap and uptime (60s).

## User Stories

1. As a hackerspace visitor, I want to see the device hostname as a retained MQTT topic, so that I can identify which device I'm looking at when browsing MQTT topics.
2. As a hackerspace visitor, I want the device to publish its IPv4 and all IPv6 addresses as a retained MQTT topic, so that I can connect to its services without scanning the network.
3. As a hackerspace visitor, I want the device to announce its NMEA TCP port and mDNS service type via MQTT, so that I know how to connect to the raw NMEA stream.
4. As a hackerspace visitor, I want the device to publish its mDNS hostname, so that I can use mDNS discovery instead of remembering IP addresses.
5. As a network administrator, I want to see the WiFi SSID, signal strength, and operating mode as retained MQTT data, so that I can verify the device is connected to the correct network.
6. As a firmware maintainer, I want the device to publish its firmware version, build date, and SDK version, so that I can check if devices are running outdated firmware.
7. As a dashboard builder, I want a machine-readable list of device capabilities (NMEA-TCP, NMEA-MQTT, GPS-JSON-MQTT, mDNS, web-config, OTA), so that my dashboard can automatically show relevant controls.
8. As an integrator, I want to see which features are currently enabled (TCP server, mDNS advertisement, NMEA MQTT forwarding), so that I know what data is available without guessing.
9. As a debugger, I want the device to publish its last boot reason and timestamp as a retained topic, so that I can diagnose unexpected restarts without physical access.
10. As a network monitor, I want periodic WiFi RSSI updates, so that I can graph signal quality over time and detect antenna issues.
11. As an NMEA data consumer, I want periodic NMEA server statistics (client count, sentence drops), so that I can monitor server load.
12. As an operator, I want periodic system health data (free heap, uptime), so that I can detect memory leaks or instability before they cause a crash.
13. As a product maintainer, I want to change the product name in exactly one place, so that a rebrand doesn't require hunting down hardcoded strings across the codebase.
14. As a product maintainer, I want to bump the firmware version in exactly one place, so that the display header, MQTT device info, and mDNS metadata all reflect the new version automatically.
15. As a developer, I want the mDNS hostname to automatically use the current product name (lowercased), so that renaming the product doesn't create a mismatch between the device identity and its mDNS hostname.
16. As a developer, I want the MQTT client ID to use the product name constant, so that client IDs remain consistent with the device identity.

## Implementation Decisions

### Version Namespace
A compile-time `Version` namespace is introduced, populated from PlatformIO build flags `PRODUCT_NAME` and `PRODUCT_VERSION`. This provides four constants: `Name`, `Number`, `BuildDate`, and `FullLabel` (e.g., "GNSSpot v1.0.0"). Every module that previously hardcoded the product name or version now includes this namespace and uses its constants.

### DeviceInfo Struct
The MQTT Publisher's initialization grows too many parameters. A `DeviceInfo` struct groups the device identity data: hostname, firmware version, build date, configuration toggle states, and an optional pointer to the NMEA Server for periodic statistics. This struct is passed to the Publisher during wiring, keeping the initialization interface manageable.

### Discovery Publication Timing
All six retained discovery topics are published from the MQTT Publisher's `onMqttConnected` handler — after the LWT "online" message. This fires on both initial connection and every successful reconnect. The boot info topic is only published on the first connect (tracked via a flag), since boot reason doesn't change across reconnects.

### Periodic Publication
Three millisecond-based timers in the Publisher's FreeRTOS task loop trigger the telemetry topics. Timers are non-blocking — they check elapsed time and publish if the interval has passed. The NMEA Server statistics are read via the optional pointer in the DeviceInfo struct; if no NMEA Server is configured, that topic is simply not published.

### mDNS TXT Record De-duplication
The NMEA Server currently registers the same mDNS TXT record ("device" = product name) in two different code paths. This is consolidated into a single registration call, using the Version namespace for the value.

### Hostname Derivation
Both the NMEA Server's mDNS hostname builder and the MQTT Publisher's hostname fallback logic use the product name (lowercased) plus the last three bytes of the WiFi STA MAC address. Changing the product name changes all derived hostnames automatically.

## Testing Decisions

Existing module-level tests (GPS Data Hub, NMEA MQTT Bridge, NMEA Sentence Buffer) continue to pass. New tests can follow the established pattern of testing through the IMqttPublisher Seam with a mock Adapter that records published topics and payloads for assertion. Manual MQTT verification with a subscriber confirms all nine topics appear with correct content and timing. No automated tests are required for this PRD.

## Out of Scope

- Home Assistant MQTT Discovery format (separate feature)
- Web UI version display (cosmetic, not architectural)
- Changing individual library version numbers in library.json files (these track per-library API versions, not the product version)
- Event-based topics (WiFi disconnect, MQTT disconnect) — these are inherently unpublishable when the transport is down
- Runtime configuration changes being reflected in retained topics (retained topics reflect the state at publish time; a future PRD could add re-publication on config change)
- Changing the PlatformIO environment name in platformio.ini (cosmetic)

## Further Notes

The capabilities list is intentionally static — it describes what this firmware build can do, not what's currently enabled. The config topic covers current toggle states. This separation allows a dashboard to know "this device supports NMEA MQTT forwarding" even if it's currently disabled, and offer a control to enable it.

The retained discovery topics will persist on the MQTT broker until the broker restarts or the topics are explicitly cleared. The LWT mechanism clears `{topicBase}/status` (by setting it to "offline" on disconnect) but does not clear the discovery topics — this is intentional, as the device identity and capabilities remain valid even when the device is temporarily offline. A new connect overwrites them with fresh data.
