/**
 * @file test_gps_data_hub.cpp
 * @brief Host-based unit tests for GPSDataHub
 *
 * Verifies the pub/sub mechanism using FreeRTOS stubs.
 * No hardware required.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "GpsData.h"
#include "GpsDataHub.h"
#include <unity.h>

// FreeRTOS stub globals — defined here since PlatformIO native only
// compiles sources within test/test_*/ directories
int g_xTaskNotifyCallCount = 0;
void *g_xTaskNotifyLastTask = nullptr;

// -- Test 1: Default state ------------------------------------------------

void test_default_state(void) {
    GPSDataHub hub;
    hub.begin();

    GPSData data = hub.getLatestData();

    TEST_ASSERT_FALSE(data.Valid);
    TEST_ASSERT_EQUAL(static_cast<int>(GPSData::GpsFixType::NONE),
                      static_cast<int>(data.FixType));
    TEST_ASSERT_EQUAL(0, data.Satellites);
    TEST_ASSERT_EQUAL(0, data.Year);
    TEST_ASSERT_EQUAL(0, data.Day);
    TEST_ASSERT_FLOAT_WITHIN(0.001, -999999.0, data.Latitude);
    TEST_ASSERT_FLOAT_WITHIN(0.001, -999999.0, data.Longitude);
}

// -- Test 2: Publish and retrieve -----------------------------------------

void test_publish_retrieve(void) {
    GPSDataHub hub;
    hub.begin();

    GPSData sent;
    sent.Valid = true;
    sent.FixType = GPSData::GpsFixType::D3;
    sent.Latitude = 52.3702;
    sent.Longitude = 4.8952;
    sent.Altitude = 42.0;
    sent.Satellites = 12;
    sent.Hdop = 0.9f;
    sent.Vdop = 1.2f;
    sent.Pdop = 1.5f;
    sent.Hour = 14;
    sent.Minute = 30;
    sent.Second = 45;
    sent.Year = 2026;
    sent.Month = 5;
    sent.Day = 23;
    sent.SpeedKmh = 55.5f;
    sent.CourseDeg = 180.0f;

    hub.publish(sent);
    GPSData received = hub.getLatestData();

    TEST_ASSERT_TRUE(received.Valid);
    TEST_ASSERT_EQUAL(static_cast<int>(GPSData::GpsFixType::D3),
                      static_cast<int>(received.FixType));
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 52.3702, received.Latitude);
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 4.8952, received.Longitude);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 42.0, received.Altitude);
    TEST_ASSERT_EQUAL(12, received.Satellites);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 0.9f, received.Hdop);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 1.2f, received.Vdop);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 1.5f, received.Pdop);
    TEST_ASSERT_EQUAL(14, received.Hour);
    TEST_ASSERT_EQUAL(30, received.Minute);
    TEST_ASSERT_EQUAL(45, received.Second);
    TEST_ASSERT_EQUAL(2026, received.Year);
    TEST_ASSERT_EQUAL(5, received.Month);
    TEST_ASSERT_EQUAL(23, received.Day);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 55.5f, received.SpeedKmh);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 180.0f, received.CourseDeg);
}

// -- Test 3: Subscriber notification --------------------------------------

void test_subscriber_notification(void) {
    GPSDataHub hub;
    hub.begin();

    // Reset global call counters
    g_xTaskNotifyCallCount = 0;
    g_xTaskNotifyLastTask = nullptr;

    TaskHandle_t dummyTask = reinterpret_cast<TaskHandle_t>(0x42);
    hub.subscribe(dummyTask);

    GPSData data;
    data.Valid = true;
    hub.publish(data);

    TEST_ASSERT_EQUAL(1, g_xTaskNotifyCallCount);
    TEST_ASSERT_EQUAL(dummyTask, g_xTaskNotifyLastTask);
}

// -- Test runner ----------------------------------------------------------

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_default_state);
    RUN_TEST(test_publish_retrieve);
    RUN_TEST(test_subscriber_notification);

    return UNITY_END();
}
