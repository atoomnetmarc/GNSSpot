# PRD: MQTT Device Discovery & Version Standardization

## Problem Statement

GNSSpot is a hackerspace integration hub: a device that publishes GNSS data via NMEA TCP and MQTT for others to build on. Visitors who find the device on the network must be able to discover what it is, what services it offers, and how to connect to it.

A retained `{topicBase}/status` topic (an LWT "online"/"offline" message) is not enough for that. If it is the only retained topic, a visitor running `mosquitto_sub -t '#' -v` sees nothing that identifies the device, its IP addresses, its mDNS hostname, its firmware version, or its capabilities. They must already know what GNSSpot is and which topics it publishes to.

The product name and version need a single source of truth. When "GNSSpot" and "v1.0" are hardcoded as raw strings in seven different source files, you must find and edit every occurrence by hand to change them.

## Solution

### Version Standardization
A single `Version` namespace provides the product name and version. PlatformIO build flags set them at compile time. The code uses `Version::Name`, `Version::Number`, or `Version::FullLabel` instead of hardcoded "GNSSpot" and "v1.0" strings. AppConfig builds the default hostname from `Version::Name` (lowercased), so the mDNS hostname automatically follows a product rename.

### MQTT Device Discovery
Nine MQTT topics describe the device, in two layers.

**Discovery Layer (6 topics, all retained)** - published once when the MQTT connection is established. These topics tell a new subscriber immediately everything about the device:

- Hostname
- Network addresses (IPv4 and all IPv6), WiFi mode and signal strength, NMEA TCP port, mDNS service type
- Firmware version and build date, SDK version
- A machine-readable list of capabilities
- The current configuration toggle states
- The last boot reason with the boot time in UTC

**Telemetry Layer (3 topics, periodic, not retained)** - published at regular intervals:

- WiFi RSSI (30s), to monitor signal quality
- NMEA server stats (10s), including client count and sentence drops
- System health (60s), including free heap and uptime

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
The compile-time `Version` namespace gets its values from the PlatformIO build flags `PRODUCT_NAME` and `PRODUCT_VERSION`. It provides four constants: `Name`, `Number`, `BuildDate`, and `FullLabel` (e.g., "GNSSpot v1.0.0"). Every module that needs the product name or version uses these constants.

### DeviceInfo Struct
A `DeviceInfo` struct groups the device identity data: hostname, firmware version, build date, configuration toggle states, and an optional pointer to the NMEA Server for periodic statistics. The setup code passes this struct to the MQTT Publisher, so that its initialization does not need too many parameters.

### Discovery Publication Timing
The MQTT Publisher's `onMqttConnected` handler publishes all six retained discovery topics, after the LWT "online" message. The handler runs on the initial connection and on every successful reconnect. The boot info topic is the exception: the boot time is absent while the clock is not set. The Publisher publishes the topic again once the clock is set. After that, a flag stops further publications, because the boot reason and boot time don't change across reconnects.

### Periodic Publication
Three millisecond-based timers in the Publisher's FreeRTOS task loop trigger the telemetry topics. The timers do not block: they check the elapsed time and publish if the interval has passed. The Publisher reads the NMEA Server statistics through the optional pointer in the DeviceInfo struct. If no NMEA Server is configured, it does not publish that topic.

### mDNS TXT Record De-duplication
The NMEA Server registers the mDNS TXT record ("device" = product name) in a single call, not in two different code paths. The value comes from the Version namespace.

### Hostname Derivation
The NMEA Server uses the hostname from the configuration as its mDNS hostname. The default hostname and the fallback hostname of the MQTT Publisher have the same form: the product name (lowercased) plus the last three bytes of the WiFi STA MAC address. If you change the product name, both change automatically. A hostname that the user saved stays the same.

## Testing Decisions

This PRD requires no automated tests. The existing module-level tests (GPS Data Hub, NMEA MQTT Bridge, NMEA Sentence Buffer) must continue to pass.

New tests can use the established pattern: test through the IMqttPublisher Seam with a mock Adapter that records published topics and payloads, so that the test can check them.

For manual verification, use an MQTT subscriber to check that all nine topics appear with correct content and timing.

## Out of Scope

- Home Assistant MQTT Discovery format (separate feature)
- Web UI version display (cosmetic, not architectural)
- Changing individual library version numbers in library.json files (these track per-library API versions, not the product version)
- Event-based topics (WiFi disconnect, MQTT disconnect), because the device cannot publish them when the connection is down
- Updating retained topics when the configuration changes at runtime (retained topics show the state at publish time; publishing again after a config change needs a separate PRD)
- Changing the PlatformIO environment name in platformio.ini (cosmetic)

## Further Notes

The capabilities list is intentionally static: it describes what this firmware build can do, not what is enabled. The config topic shows the current toggle states. This way, a dashboard knows "this device supports NMEA MQTT forwarding" even when it is disabled, and can offer a control to enable it.

The retained discovery topics stay on the MQTT broker until the broker restarts or someone clears them. When the device disconnects, the LWT mechanism sets `{topicBase}/status` to "offline" but leaves the discovery topics alone. This is intentional: the device identity and capabilities remain valid while the device is temporarily offline. A new connect overwrites them with fresh data.
