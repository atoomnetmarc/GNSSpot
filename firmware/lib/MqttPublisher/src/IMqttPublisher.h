/**
 * @file IMqttPublisher.h
 * @brief Narrow MQTT publisher interface for testability and decoupling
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
