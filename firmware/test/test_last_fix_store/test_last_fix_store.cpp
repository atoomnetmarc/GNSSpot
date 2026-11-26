/**
 * @file test_last_fix_store.cpp
 * @brief Host-based unit tests for the remembered-fix write policy
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "LastFixPolicy.h"

#include <unity.h>

static constexpr time_t BASE_TIME = 1769000000;
static constexpr double BASE_LAT = 52.3702;
static constexpr double BASE_LON = 4.8952;

static LastFix makeStored(time_t timestamp) {
    LastFix stored;
    stored.valid = true;
    stored.latitude = BASE_LAT;
    stored.longitude = BASE_LON;
    stored.altitude = 42.0;
    stored.timestamp = timestamp;
    return stored;
}

void test_distance_meters(void) {
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 0.0F,
                             static_cast<float>(LastFixPolicy::distanceMeters(BASE_LAT, BASE_LON, BASE_LAT, BASE_LON)));
    TEST_ASSERT_FLOAT_WITHIN(1.0F, 100.08F,
                             static_cast<float>(LastFixPolicy::distanceMeters(BASE_LAT, BASE_LON, 52.3711, BASE_LON)));
    TEST_ASSERT_FLOAT_WITHIN(1.0F, 122.2F,
                             static_cast<float>(LastFixPolicy::distanceMeters(BASE_LAT, BASE_LON, BASE_LAT, 4.8970)));
}

void test_first_fix_is_always_stored(void) {
    LastFix stored;
    TEST_ASSERT_TRUE(LastFixPolicy::shouldWrite(stored, BASE_LAT, BASE_LON, BASE_TIME));
}

void test_small_move_within_interval_is_ignored(void) {
    const LastFix stored = makeStored(BASE_TIME);
    TEST_ASSERT_FALSE(LastFixPolicy::shouldWrite(stored, 52.3703, BASE_LON, BASE_TIME + 1800));
}

void test_large_move_before_interval_is_ignored(void) {
    const LastFix stored = makeStored(BASE_TIME);
    TEST_ASSERT_FALSE(LastFixPolicy::shouldWrite(stored, 52.3711, BASE_LON, BASE_TIME + 1800));
}

void test_large_move_after_interval_is_stored(void) {
    const LastFix stored = makeStored(BASE_TIME);
    TEST_ASSERT_TRUE(LastFixPolicy::shouldWrite(stored, 52.3711, BASE_LON, BASE_TIME + 3600));
}

void test_heartbeat_stores_stationary_fix(void) {
    const LastFix stored = makeStored(BASE_TIME);
    TEST_ASSERT_FALSE(LastFixPolicy::shouldWrite(stored, BASE_LAT, BASE_LON, BASE_TIME + 86399));
    TEST_ASSERT_TRUE(LastFixPolicy::shouldWrite(stored, BASE_LAT, BASE_LON, BASE_TIME + 86400));
}

void test_clock_backwards_blocks_write_and_zeroes_age(void) {
    const LastFix stored = makeStored(BASE_TIME);
    TEST_ASSERT_FALSE(LastFixPolicy::shouldWrite(stored, 52.3711, BASE_LON, BASE_TIME - 10));
    TEST_ASSERT_EQUAL_UINT32(0, LastFixPolicy::ageSeconds(stored, BASE_TIME - 10));
}

void test_age_seconds(void) {
    const LastFix stored = makeStored(BASE_TIME);
    TEST_ASSERT_EQUAL_UINT32(3661, LastFixPolicy::ageSeconds(stored, BASE_TIME + 3661));

    LastFix empty;
    TEST_ASSERT_EQUAL_UINT32(0, LastFixPolicy::ageSeconds(empty, BASE_TIME + 3661));
}

void test_format_age_units(void) {
    char buffer[12];

    LastFixPolicy::formatAge(0, buffer, sizeof(buffer));
    TEST_ASSERT_EQUAL_STRING("0s", buffer);
    LastFixPolicy::formatAge(45, buffer, sizeof(buffer));
    TEST_ASSERT_EQUAL_STRING("45s", buffer);
    LastFixPolicy::formatAge(90, buffer, sizeof(buffer));
    TEST_ASSERT_EQUAL_STRING("1m", buffer);
    LastFixPolicy::formatAge(3700, buffer, sizeof(buffer));
    TEST_ASSERT_EQUAL_STRING("1h", buffer);
    LastFixPolicy::formatAge(90000, buffer, sizeof(buffer));
    TEST_ASSERT_EQUAL_STRING("1d", buffer);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_distance_meters);
    RUN_TEST(test_first_fix_is_always_stored);
    RUN_TEST(test_small_move_within_interval_is_ignored);
    RUN_TEST(test_large_move_before_interval_is_ignored);
    RUN_TEST(test_large_move_after_interval_is_stored);
    RUN_TEST(test_heartbeat_stores_stationary_fix);
    RUN_TEST(test_clock_backwards_blocks_write_and_zeroes_age);
    RUN_TEST(test_age_seconds);
    RUN_TEST(test_format_age_units);

    return UNITY_END();
}
