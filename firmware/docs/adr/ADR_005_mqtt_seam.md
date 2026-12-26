# ADR-005: IMqttPublisher Seam for Testability

**Status**: Accepted

## Context

MQTT publishing needs a network connection, which makes the logic that depends on it hard to test. Two modules publish to MQTT: the MqttPublisher (parsed GPS JSON) and the NmeaMqttBridge (raw NMEA sentences). Without a Seam, a test of the Bridge needs a real MQTT broker, and a test of the MqttPublisher's JSON serialisation needs a mocked network.

## Decision

An IMqttPublisher interface defines the publish operation. One Adapter implements it in the firmware: MqttPublisher wraps PubSubClient for real MQTT transport. NmeaMqttBridge is a caller: it calls publish() for raw NMEA topics. Tests use a mock Adapter that records calls, so that they can check them.

This is a real Seam: MqttPublisher and the mock both sit behind the interface, so the abstraction is not hypothetical.

## Consequences

- You can test the NmeaMqttBridge logic on the host, without a network.
- The Seam does not cover the MqttPublisher itself: its JSON serialisation has no host test.
- A third MQTT publishing path (e.g. status heartbeat) needs no interface change, only a new caller of IMqttPublisher::publish().
- The interface is minimal (two methods: publish a message and get the topic base), so an Adapter takes little work to write.
