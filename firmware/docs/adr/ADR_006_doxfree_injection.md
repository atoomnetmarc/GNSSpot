# ADR-006: StatusCollector Injection Point for Doxing-Free Mode

**Status**: Accepted

## Context

GNSSpot needed a "doxing-free screenshot" feature: a toggle that replaces
sensitive data (GPS coordinates, WiFi details, IP addresses, NMEA client counts)
with fake placeholder values on the TFT display. The screenshot feature captures
whatever is on the physical TFT, so sanitizing the display automatically sanitizes
the screenshot.

Three injection points were considered for where to apply the fake data.

## Decision

Fake data is injected in [`StatusCollector::collect()`](lib/StatusCollector/src/StatusCollector.cpp),
**after** gathering real data from all sources but **before** returning the
`StatusData` struct. A private `sanitize(StatusData &data)` method overwrites
18 sensitive fields when a volatile `mDoxFreeEnabled` flag is set.

[`TftStatus::renderData()`](lib/TftStatus/src/TftStatus.cpp) remains a pure
function of `StatusData` — it receives already-sanitized data and renders it
without any knowledge of dox-free mode.

### Rejected Alternatives

**A. Overlay on the screenshot RGB565 buffer (WebServer)**

Modifying the raw pixel buffer after reading the TFT would require font
rendering logic in WebServer and tight coupling to TftStatus's pixel layout.
This duplicates rendering concerns and breaks when the TFT layout changes.

**B. Conditional rendering in TftStatus**

Adding `if (doxFree) { drawFake(); } else { drawReal(); }` branches throughout
`renderData()` would violate its purity and scatter dox-free logic across
display rendering code. The StatusCollector injection point keeps the sanitization
in one place.

**C. NVS-persisted configuration toggle (AppConfig)**

Storing the dox-free flag in NVS would survive reboots, risking the device
being left in sanitized mode after a debugging session. The volatile flag in
StatusCollector resets to `false` on construction — intentional for safety.

## Consequences

- **Single responsibility**: StatusCollector owns data gathering and sanitization;
  TftStatus owns rendering. Neither knows about the other's concerns.
- **Zero-impact on screenshot code**: [`WebServer::handleApiScreenshot()`](lib/WebServer/src/WebServer.cpp)
  reads the physical TFT — which already shows sanitized data. No changes needed.
- **Volatile by design**: `mDoxFreeEnabled` resets on reboot. No NVS pollution,
  no accidental persistent sanitization.
- **Testable**: `sanitize()` is plain data assignment. `collect()` can be tested
  with the flag set/unset to verify fields are overwritten/preserved.
- **WebServer coupling**: WebServer now holds a `StatusCollector*` pointer to
  call `setDoxFreeEnabled()` from the `/api/doxfree` endpoint. This is the
  same pattern already used for `TftDisplay*` (screenshot) and `MqttPublisher*`
  (live topic base update).
- **Fake data is compile-time**: The 18 fake values are hardcoded in `sanitize()`.
  Changing them requires a firmware rebuild. This is intentional — fake data is
  not user-configurable and should not add complexity to the WebUI or API.
