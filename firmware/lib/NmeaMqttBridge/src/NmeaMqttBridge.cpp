/**
 * @file NmeaMqttBridge.cpp
 * @brief Bridge between NmeaDispatcher and IMqttPublisher — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaMqttBridge.h"
#include "IMqttPublisher.h"
#include <cstring>

NmeaMqttBridge::NmeaMqttBridge(IMqttPublisher &mqtt, const String &topicBase)
    : mMqtt(mqtt), mTopicBase(topicBase) {}

void NmeaMqttBridge::setEnabled(bool enabled) {
    mEnabled = enabled;
}

void NmeaMqttBridge::onNmeaSentence(const char *sentence) {
    if (!mEnabled) {
        return;
    }

    // Extract sentence type from NMEA sentence (e.g., "GGA" from "$GPGGA,...")
    const char *comma = strchr(sentence, ',');
    if (comma != nullptr && (comma - sentence) >= 4) {
        char type[4];
        memcpy(type, comma - 3, 3);
        type[3] = '\0';
        type[0] = tolower(type[0]);
        type[1] = tolower(type[1]);
        type[2] = tolower(type[2]);
        String topic = mTopicBase + "/nmea/raw/" + type;
        mMqtt.publish(topic.c_str(), sentence, false);
    } else {
        // Fallback for malformed NMEA sentences
        String topic = mTopicBase + "/nmea/raw";
        mMqtt.publish(topic.c_str(), sentence, false);
    }
}
