/**
 * @file test_nmea_mqtt_bridge.cpp
 * @brief Host-based unit tests for NmeaMqttBridge
 *
 * Verifies the NMEA-to-MQTT bridge using a mock IMqttPublisher.
 * Zero FreeRTOS dependencies — pure logic test.
 *
 * Test cases:
 *   1. Disabled bridge → publish() never called
 *   2. GGA sentence → publish("base/nmea/raw/gga", ...)
 *   3. RMC sentence → publish("base/nmea/raw/rmc", ...)
 *   4. Malformed sentence → fallback topic "base/nmea/raw"
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaMqttBridge.h"
#include "IMqttPublisher.h"
#include <unity.h>

// ---------------------------------------------------------------------------
// Mock IMqttPublisher — records every publish() call for assertion
// ---------------------------------------------------------------------------

class MockMqttPublisher : public IMqttPublisher {
public:
    explicit MockMqttPublisher(const String &topicBase) : mTopicBase(topicBase) {}

    ~MockMqttPublisher() override {
        free(mLastTopic);
        free(mLastPayload);
    }

    bool publish(const char *topic, const char *payload, bool retained) override {
        mCallCount++;
        free(mLastTopic);
        free(mLastPayload);
        mLastTopic = topic ? strdup(topic) : nullptr;
        mLastPayload = payload ? strdup(payload) : nullptr;
        mLastRetained = retained;
        return true;
    }

    String getTopicBase() const override { return mTopicBase; }

    int mCallCount = 0;
    char *mLastTopic = nullptr;
    char *mLastPayload = nullptr;
    bool mLastRetained = false;

private:
    String mTopicBase;
};

// ---------------------------------------------------------------------------
// Test fixtures
// ---------------------------------------------------------------------------

static const char *kTopicBase = "gnsspot/test";

// ---------------------------------------------------------------------------
// Test 1: Disabled bridge does not call publish()
// ---------------------------------------------------------------------------

void test_disabled_bridge_does_not_publish(void) {
    MockMqttPublisher mock(kTopicBase);
    NmeaMqttBridge bridge(mock);
    bridge.setEnabled(false);

    bridge.onNmeaSentence("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47");

    TEST_ASSERT_EQUAL(0, mock.mCallCount);
    TEST_ASSERT_NULL(mock.mLastTopic);
    TEST_ASSERT_NULL(mock.mLastPayload);
}

// ---------------------------------------------------------------------------
// Test 2: GGA sentence → topic ends with /gga
// ---------------------------------------------------------------------------

void test_gga_sentence_publishes_to_gga_topic(void) {
    MockMqttPublisher mock(kTopicBase);
    NmeaMqttBridge bridge(mock);
    bridge.setEnabled(true);

    const char *sentence = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";
    bridge.onNmeaSentence(sentence);

    TEST_ASSERT_EQUAL(1, mock.mCallCount);
    TEST_ASSERT_NOT_NULL(mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING("gnsspot/test/nmea/raw/gga", mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING(sentence, mock.mLastPayload);
    TEST_ASSERT_FALSE(mock.mLastRetained);
}

// ---------------------------------------------------------------------------
// Test 3: RMC sentence → topic ends with /rmc
// ---------------------------------------------------------------------------

void test_rmc_sentence_publishes_to_rmc_topic(void) {
    MockMqttPublisher mock(kTopicBase);
    NmeaMqttBridge bridge(mock);
    bridge.setEnabled(true);

    const char *sentence = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A";
    bridge.onNmeaSentence(sentence);

    TEST_ASSERT_EQUAL(1, mock.mCallCount);
    TEST_ASSERT_NOT_NULL(mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING("gnsspot/test/nmea/raw/rmc", mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING(sentence, mock.mLastPayload);
    TEST_ASSERT_FALSE(mock.mLastRetained);
}

// ---------------------------------------------------------------------------
// Test 4: Malformed sentence → fallback topic without type suffix
// ---------------------------------------------------------------------------

void test_malformed_sentence_uses_fallback_topic(void) {
    MockMqttPublisher mock(kTopicBase);
    NmeaMqttBridge bridge(mock);
    bridge.setEnabled(true);

    // Sentence with no comma — strchr returns nullptr → fallback path
    const char *sentence = "NODATA";
    bridge.onNmeaSentence(sentence);

    TEST_ASSERT_EQUAL(1, mock.mCallCount);
    TEST_ASSERT_NOT_NULL(mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING("gnsspot/test/nmea/raw", mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING(sentence, mock.mLastPayload);
    TEST_ASSERT_FALSE(mock.mLastRetained);
}

// ---------------------------------------------------------------------------
// Test 4b: Short sentence (comma before position 4) → fallback topic
// ---------------------------------------------------------------------------

void test_short_sentence_uses_fallback_topic(void) {
    MockMqttPublisher mock(kTopicBase);
    NmeaMqttBridge bridge(mock);
    bridge.setEnabled(true);

    // "$GP,rest" — comma at offset 3, so (comma - sentence) = 3, not >= 4
    const char *sentence = "$GP,rest";
    bridge.onNmeaSentence(sentence);

    TEST_ASSERT_EQUAL(1, mock.mCallCount);
    TEST_ASSERT_NOT_NULL(mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING("gnsspot/test/nmea/raw", mock.mLastTopic);
    TEST_ASSERT_EQUAL_STRING(sentence, mock.mLastPayload);
    TEST_ASSERT_FALSE(mock.mLastRetained);
}

// ---------------------------------------------------------------------------
// Test runner
// ---------------------------------------------------------------------------

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_disabled_bridge_does_not_publish);
    RUN_TEST(test_gga_sentence_publishes_to_gga_topic);
    RUN_TEST(test_rmc_sentence_publishes_to_rmc_topic);
    RUN_TEST(test_malformed_sentence_uses_fallback_topic);
    RUN_TEST(test_short_sentence_uses_fallback_topic);

    return UNITY_END();
}
