# ADR-007: Last-Fix Cache

**Status**: Accepted

## Context

Without a cache, the TFT shows no coordinates whenever GNSS has no fix, even if the device had a valid position minutes or hours earlier.

A configured fallback position for generated NMEA sentences does not solve this. Such sentences claim a valid fix with fabricated quality values. A real but stale position inside such a claim makes the claim more convincing, not less.

## Decision

### Storage

- `LastFixStore` saves the last valid `GPSData` position and its UTC timestamp in its own NVS namespace (`gnsspot_fix`).
- The number of writes is limited. The first fix is always stored. After that, a fix is stored in two cases:
  - it is more than 100 m away **and** at least one hour has passed
  - 24 hours have passed, regardless of movement

### Display

- `StatusCollector` observes live fixes. It merges the cached position into `StatusData` only when there is no live fix. `gpsValid` stays false, so the TFT renders fix, satellites and HDOP as `---`.
- The `Age:` row under `Alt` is empty while a fix is live. Without a live fix, it shows `--` when no fix was ever stored. Otherwise it shows the age of the stored fix in seconds, minutes, hours or days, also after a reboot.
- Dox-free mode replaces cached coordinates with fake values. It does not turn the cached state into a live fix.
- The title-bar clock uses GPS time while a fix is live. It uses system time once NTP has synced or a live fix has been seen this boot. Before either event it shows `--:--:-- UTC`, because a stored fix alone does not mean that the clock is valid after a cold reboot.

### NMEA and MQTT output

- The cache never feeds NMEA output. NTP sync stays the system clock source when GNSS has no fix.
- `MqttPublisher` publishes the last known position to `{topicBase}/gnss/last` as a retained JSON message with `lat`, `lon`, `alt` and `time` (ISO 8601 UTC).
  - Every valid GNSS update refreshes it.
  - On MQTT connect, it publishes the live fix if there is one, otherwise the cached fix.
  - Invalid fixes never overwrite the retained value.

## Consequences

- The TFT always labels a stale position as `cached` and shows its age.
- NVS wear is limited to at most one write per hour while moving and one per day while stationary.
- TCP clients receive no position until a real fix arrives. MQTT clients can subscribe to the retained `{topicBase}/gnss/last` for the last known position.
- The config API ignores `fallback_lat`, `fallback_lon` and `fallback_alt`. Old NVS keys remain unused on upgraded devices.
- The write policy and age formatting are pure functions with host tests in `test/test_last_fix_store/`.
