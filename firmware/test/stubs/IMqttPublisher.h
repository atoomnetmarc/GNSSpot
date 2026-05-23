/**
 * @file IMqttPublisher.h
 * @brief Shadow stub of the real IMqttPublisher interface for host testing
 *
 * Identical to lib/MqttPublisher/src/IMqttPublisher.h but placed in test/stubs/
 * so PlatformIO LDF does not pull in the full MqttPublisher library (which
 * depends on PubSubClient, unavailable on native).
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>

class IMqttPublisher {
public:
    virtual ~IMqttPublisher() = default;
    virtual bool publish(const char *topic, const char *payload, bool retained = false) = 0;
    virtual String getTopicBase() const = 0;
};
