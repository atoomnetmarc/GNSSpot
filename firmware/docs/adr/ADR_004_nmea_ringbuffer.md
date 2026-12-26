# ADR-004: NMEA Ringbuffer for Inter-Task Communication

**Status**: Accepted

## Context

Raw NMEA sentences arrive in the GPS parser task. That task must pass them to the NMEA Dispatcher task, which distributes them to TCP clients and MQTT. The two tasks run at different FreeRTOS priorities and must not block each other. A mutex held while a sentence is processed makes the other task wait.

## Decision

A FreeRTOS ringbuffer carries NMEA sentences between the tasks. An Adapter wraps the ringbuffer and offers operations to send, receive, return, and count drops. There is only one producer (GPS task) and one consumer (NMEA Dispatcher task), and the ringbuffer protects its own state with short critical sections, so the tasks need no mutex.

## Consequences

- The GPS task never waits for the NMEA Dispatcher: it sends without a timeout.
- The memory footprint is fixed: the ringbuffer size is set at creation time.
- On overflow, the new sentence is dropped and a drop counter goes up. The producer can use the counter to detect data loss.
- Each sentence goes to one reader, so the NMEA Dispatcher must be the only reader. The Dispatcher distributes sentences to multiple consumers; the ringbuffer does not.
