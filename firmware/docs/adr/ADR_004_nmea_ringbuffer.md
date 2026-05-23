# ADR-004: Lock-Free NMEA Ringbuffer for Inter-Task Communication

**Status**: Accepted

## Context

Raw NMEA sentences arrive in the GPS parser task and must be forwarded to
the NMEA Dispatcher task for fan-out to TCP clients and MQTT. These tasks
run at different FreeRTOS priorities and must not block each other. A mutex
would introduce priority inversion risk and add overhead on every sentence.

## Decision

NMEA sentences are transported between tasks through a lock-free FreeRTOS
ringbuffer. The ringbuffer is encapsulated in an Adapter that provides
send, receive, return, and drop-counting operations. Only one producer (GPS
task) and one consumer (NMEA Dispatcher task) exist, so no additional
synchronisation is needed.

## Consequences

- Zero locking overhead on the NMEA hot path.
- Fixed memory footprint — the ringbuffer size is set at creation time.
- Overflow is handled by dropping the oldest item and incrementing a drop
  counter; consumers can detect data loss.
- FreeRTOS ringbuffer semantics (single consumer) mean the NMEA Dispatcher
  must be the sole reader; fan-out to multiple consumers happens within
  the Dispatcher, not from the ringbuffer.
