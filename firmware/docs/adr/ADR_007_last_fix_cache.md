# ADR-007: Last-Fix Cache

**Status**: Accepted

## Context

The TFT showed `--` coordinates whenever GNSS had no fix, even though the device
may have had a valid position minutes or hours earlier. A configured fallback
position existed for generated NMEA sentences, but those sentences claimed a
valid fix with fabricated quality values. Presenting a real but stale position
inside such a claim would make the claim more convincing, not less.

## Decision

- `LastFixStore` persists the last valid `GPSData` position and its UTC
  timestamp in its own NVS namespace (`gnsspot_fix`).
- Writes are bounded: the first fix is always stored; afterwards a fix is
  stored when it is more than 100 m away **and** at least one hour has passed,
  or when 24 hours have passed regardless of movement.
- `StatusCollector` observes live fixes and merges the cached position into
  `StatusData` only when there is no live fix. `gpsValid` stays false, so the
  TFT renders fix, satellites, HDOP and time as `--`. The `Age:` row under
  `Alt` is always present: `--` when no fix was ever stored, otherwise the
  stored fix age in seconds, minutes, hours or days, including after reboot.
- The cache never feeds NMEA output. NTP sync stays as the system clock source
  when GNSS has no fix.
- `MqttPublisher` publishes the last known position to `{topicBase}/gnss/last`
  as a retained JSON message with `lat`, `lon`, `alt` and `time` (ISO 8601 UTC).
  Every valid GNSS update refreshes it. On MQTT connect the live fix is used
  when available, otherwise the cached fix. Invalid fixes never overwrite the
  retained value.
- Dox-free mode replaces cached coordinates with fake values without turning
  the cached state into a live fix.
- The title-bar clock uses GPS time while a fix is live and system time once
  NTP has synced or a live fix has been seen this boot. Before either event it
  shows `--:--:-- UTC`; a stored fix alone does not imply a valid clock after
  a cold reboot.

## Consequences

- A stale position is always visibly labelled `cached` and carries an age on
  the TFT.
- NVS wear is bounded to at most one write per hour while moving and one per
  day while stationary.
- TCP clients receive no position until a real fix arrives; MQTT clients can
  subscribe to the retained `{topicBase}/gnss/last` for the last known position.
- Config API clients sending `fallback_lat`, `fallback_lon` or `fallback_alt`
  are ignored; old NVS keys remain unused on upgraded devices.
- The write policy and age formatting are pure functions with host tests in
  `test/test_last_fix_store/`.
