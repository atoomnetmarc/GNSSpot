/**
 * @file NmeaMqttBridge.h
 * @brief Bridge between NmeaDispatcher callbacks and IMqttPublisher
 *
 * Receives NMEA sentences from NmeaDispatcher (running in dispatcher task context)
 * and publishes them as raw NMEA to MQTT via the IMqttPublisher seam.
 * Topic format: {topicBase}/nmea/raw/{type} (e.g., gga, rmc, gns).
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>

class IMqttPublisher;

/**
 * @brief Stateless bridge — NmeaDispatcher callback to MQTT raw NMEA topics
 *
 * Thread safety: onNmeaSentence() runs in NmeaDispatcher task context and calls
 * IMqttPublisher::publish() which handles its own internal mutex. No additional
 * synchronization needed.
 */
class NmeaMqttBridge {
public:
    /// Store reference to IMqttPublisher; topic base is pulled live via IMqttPublisher::getTopicBase()
    explicit NmeaMqttBridge(IMqttPublisher &mqtt);

    /// Enable/disable raw NMEA MQTT publishing
    void setEnabled(bool enabled);

    /// NmeaDispatcher callback — publishes raw NMEA sentence to MQTT when enabled
    void onNmeaSentence(const char *sentence);

private:
    IMqttPublisher &mMqtt;
    bool mEnabled = false;
};
