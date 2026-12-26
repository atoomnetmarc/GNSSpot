# ADR-006: StatusCollector Injection Point for Doxing-Free Mode

**Status**: Accepted

## Context

GNSSpot has a "doxing-free screenshot" feature: a toggle that replaces sensitive data (GPS coordinates, WiFi details, IP addresses, NMEA client counts) with fake values on the TFT display. The screenshot feature captures whatever is on the physical TFT, so sanitizing the display also sanitizes the screenshot.

This ADR decides where in the code the fake data replaces the real data. There are three alternatives to the chosen place.

## Decision

[`StatusCollector::collect()`](lib/StatusCollector/src/StatusCollector.cpp) injects the fake data **after** it gathers real data from all sources, but **before** it returns the `StatusData` struct. A private `sanitize(StatusData &data)` method overwrites 18 sensitive fields when the volatile `mDoxFreeEnabled` flag is set.

[`TftStatus::renderData()`](lib/TftStatus/src/TftStatus.cpp) remains a pure function of `StatusData`. It renders data that is already sanitized and knows nothing about dox-free mode.

### Rejected Alternatives

**A. Overlay on the screenshot RGB565 buffer (WebServer)**

In this alternative, WebServer changes the raw pixel buffer after it reads the TFT. This needs font rendering in WebServer and ties WebServer to TftStatus's pixel layout. It duplicates rendering work and breaks when the TFT layout changes.

**B. Conditional rendering in TftStatus**

In this alternative, `renderData()` gets `if (doxFree) { drawFake(); } else { drawReal(); }` branches throughout. It is then no longer a pure function, and the dox-free logic is scattered across the rendering code. The StatusCollector injection point keeps the sanitization in one place.

**C. NVS-persisted configuration toggle (AppConfig)**

In this alternative, the dox-free flag is stored in NVS and survives reboots, so the device can be left in sanitized mode after a debugging session. The volatile flag in StatusCollector resets to `false` on construction. This is intentional, for safety.

## Consequences

- **Single responsibility**: StatusCollector gathers and sanitizes data; TftStatus renders it. Neither knows about the other's work.
- **No impact on screenshot code**: [`WebServer::handleApiScreenshot()`](lib/WebServer/src/WebServer.cpp) reads the physical TFT, which already shows sanitized data. No changes are needed.
- **Volatile by design**: `mDoxFreeEnabled` resets on reboot. It adds nothing to NVS, and the device cannot stay sanitized by accident.
- **Testable**: `sanitize()` is plain data assignment. A test can call `collect()` with the flag set or unset and check that the fields are overwritten or preserved.
- **WebServer coupling**: WebServer holds a `StatusCollector*` pointer, so that the `/api/doxfree` endpoint can call `setDoxFreeEnabled()`. WebServer uses the same pattern for `TftDisplay*` (screenshot) and `MqttPublisher*` (live topic base update).
- **Fake data is compile-time**: The 18 fake values are hardcoded in `sanitize()`. To change them, you must rebuild the firmware. This is intentional: users cannot configure the fake data, so it adds no complexity to the WebUI or API.
