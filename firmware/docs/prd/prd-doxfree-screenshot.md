# PRD: Doxing-Free Screenshot Mode

## Problem Statement

GNSSpot shows sensitive data on its TFT screen: GPS coordinates, WiFi SSID, IP address, NMEA client counts, and mDNS hostnames. Users share screenshots for debugging, community posts, or documentation. Such a screenshot exposes the real GPS location, the network topology, and the device identity.

Without a doxing-free mode, users must redact the image by hand or not share screenshots at all.

## Solution

A toggle in the WebUI Display tab enables "doxing-free" mode. When it is on, the TFT display shows fake values instead of sensitive data. The screenshot feature captures this sanitized display, so no post-processing is needed.

The toggle is **volatile**: it resets to off on reboot. The device cannot stay in sanitized mode by accident, and the NVS stays clean.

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

The fake GPS Fix, Satellites and HDOP appear only while there is a live fix. Without a live fix, the display shows the fake position as a cached position with an age of `2h`.

### Non-Sanitized Fields

The following fields are left untouched — they contain no sensitive data:

- WiFi mode (AP/STA), connection state
- NMEA server running state, mDNS enabled state
- MQTT connected state
- VDOP, PDOP (not shown on display, available via MQTT only)

## Architecture

The sanitization happens in [`StatusCollector::collect()`](../../lib/StatusCollector/src/StatusCollector.cpp), the single place where all display data comes together. It first gathers real data from GPSDataHub, LastFixStore, WiFiManager, NmeaServer, and MqttPublisher. Then the `sanitize()` method overwrites the sensitive fields if the volatile `mDoxFreeEnabled` flag is set.

[`TftStatus::renderData()`](../../lib/TftStatus/src/TftStatus.cpp) is a pure function: it renders whatever `StatusData` it receives and knows nothing about dox-free mode. The screenshot feature captures whatever is on the physical TFT, so the screenshot code needs no changes.

### Data Flow

```
WebUI Toggle → POST /api/doxfree → PortalRoutes → StatusCollector::setDoxFreeEnabled()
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

The `sanitize()` method writes directly to `StatusData` fields: plain data assignment with no side effects. A host test can check that all sensitive fields get the expected fake values and that the other fields pass through unchanged. A host test can also check that the volatile flag is off on construction.

Manual verification:

1. Turn dox-free ON in the WebUI.
2. Check that the TFT shows fake GPS coords (`52.133438, 6.006702`), fake time (`13:37:37 UTC`), fake WiFi (`MyWiFi`, `-42 dBm`, `192.168.1.100`), and fake clients (`4/10`).
3. Capture a screenshot and check that the PNG contains the fake data.
4. Turn dox-free OFF and check that the real data returns.
5. Reboot the device and check that dox-free is OFF by default.

## Out of Scope

- Per-field customization of fake data (all fake values are compile-time constants)
- Sanitizing MQTT-published data (only the TFT display is affected)
- Sanitizing the WebUI status API response (real data is visible in the browser)
- Persisting dox-free mode across reboots (intentionally volatile)
- Separate handling of the AP mode config prompt. The prompt uses the same `StatusData` fields, so it shows the fake SSID and password while dox-free mode is on.
