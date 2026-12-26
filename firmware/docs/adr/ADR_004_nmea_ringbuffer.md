# ADR-004: Lock-Free NMEA Ringbuffer for Inter-Task Communication

**Status**: Accepted

## Context

Raw NMEA sentences arrive in the GPS parser task. That task must pass them to the NMEA Dispatcher task, which distributes them to TCP clients and MQTT. The two tasks run at different FreeRTOS priorities and must not block each other. A mutex adds overhead to every sentence and risks priority inversion.

## Decision

A lock-free FreeRTOS ringbuffer carries NMEA sentences between the tasks. An Adapter wraps the ringbuffer and offers operations to send, receive, return, and count drops. There is only one producer (GPS task) and one consumer (NMEA Dispatcher task), so no extra synchronisation is needed.

## Consequences

- NMEA sentences pass between the tasks without any locking overhead.
- The memory footprint is fixed: the ringbuffer size is set at creation time.
- On overflow, the oldest item is dropped and a drop counter goes up. Consumers can use the counter to detect data loss.
- A FreeRTOS ringbuffer has a single consumer, so the NMEA Dispatcher must be the only reader. The Dispatcher distributes sentences to multiple consumers; the ringbuffer does not.
