# ADR-005: IMqttPublisher Seam for Testability

**Status**: Accepted

## Context

MQTT publishing is an I/O operation that requires a network connection,
making it difficult to test logic that depends on it. Two modules publish to
MQTT: the MqttPublisher (parsed GPS JSON) and the NmeaMqttBridge (raw NMEA
sentences). Without a Seam, testing the Bridge would require a real MQTT
broker, and testing the MqttPublisher's JSON serialisation would require
network mocking.

## Decision

An IMqttPublisher interface defines the publish operation. Two Adapters
implement it: MqttPublisher wraps PubSubClient for real MQTT transport, and
NmeaMqttBridge calls publish() for raw NMEA topics. Tests substitute a mock
Adapter that records calls for assertion.

This is a real Seam: two concrete Adapters exist behind the interface,
proving the abstraction is not hypothetical.

## Consequences

- NmeaMqttBridge logic is host-testable without network dependencies.
- MqttPublisher JSON serialisation can be tested independently.
- Adding a third MQTT publishing path (e.g. status heartbeat) requires no
  interface change — only a new caller of IMqttPublisher::publish().
- The interface is minimal (one method), keeping Adapter implementation
  overhead low.
