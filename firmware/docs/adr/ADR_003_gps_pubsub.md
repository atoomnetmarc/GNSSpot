# ADR-003: Pub/Sub for GPS Data via GPSDataHub

**Status**: Accepted

## Context

Several consumers need the parsed GPS data (position, fix type, DOP, timestamp): the MQTT publisher (for JSON telemetry), the status display, and possibly others, such as logging or geofencing. If the GPS parser calls each consumer directly, it must know all of them. That is tight coupling.

## Decision

GPS data flows through a Hub, a publish/subscribe mechanism. The GPS parser publishes GPSData snapshots, and consumers subscribe to notifications. The Hub wakes subscribers with FreeRTOS task notifications, so waiting costs nothing when there is no new data.

## Consequences

- The GPS parser does not know its consumers. A new consumer needs only a new subscription, not a parser change.
- Consumers receive data at their own pace: the Hub keeps the latest snapshot and notifies subscribers.
- All parsed GPS data flows through the Hub. If it fails, all consumers lose data.
- The Hub keeps only the latest GPSData snapshot. A consumer that needs every sample must poll fast enough or use a different mechanism.
