# ADR-003: Pub/Sub for GPS Data via GPSDataHub

**Status**: Accepted

## Context

Parsed GPS data (position, fix type, DOP, timestamp) has multiple consumers:
the MQTT publisher (for JSON telemetry), the status display, and potentially
future consumers (logging, geofencing). A direct-call chain from the GPS
parser to each consumer would create tight coupling and force the parser to
know about all downstream modules.

## Decision

GPS data flows through a Hub — a publish/subscribe mechanism where the GPS
parser publishes GPSData snapshots and consumers subscribe for notifications.
The Hub uses FreeRTOS task notification as its wake-up primitive, making
subscription wait zero-cost when no new data is available.

## Consequences

- The GPS parser has no knowledge of its consumers. Adding a new consumer
  requires only a new subscription, not a parser change.
- Consumers receive data at their own pace — the Hub buffers the latest
  snapshot and notifies subscribers.
- The Hub is a single point of data flow for parsed GPS data. If it fails,
  all consumers lose data.
- Only the latest GPSData snapshot is retained; consumers that need every
  sample must poll fast enough or use a different mechanism.
