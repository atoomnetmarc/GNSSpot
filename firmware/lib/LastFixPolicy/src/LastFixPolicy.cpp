/**
 * @file LastFixPolicy.cpp
 * @brief Pure implementation of the last-fix write policy
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "LastFixPolicy.h"

#include <cmath>
#include <stdio.h>

namespace LastFixPolicy {

    double distanceMeters(double latitude1, double longitude1, double latitude2, double longitude2) {
        constexpr double EARTH_RADIUS_M = 6371000.0;
        constexpr double DEG_TO_RAD = 3.14159265358979323846 / 180.0;

        const double lat1 = latitude1 * DEG_TO_RAD;
        const double lat2 = latitude2 * DEG_TO_RAD;
        const double deltaLat = (latitude2 - latitude1) * DEG_TO_RAD;
        const double deltaLon = (longitude2 - longitude1) * DEG_TO_RAD;

        const double halfChord = std::sin(deltaLat / 2.0) * std::sin(deltaLat / 2.0) +
                                 std::cos(lat1) * std::cos(lat2) *
                                     std::sin(deltaLon / 2.0) * std::sin(deltaLon / 2.0);

        return 2.0 * EARTH_RADIUS_M * std::asin(std::sqrt(halfChord));
    }

    bool shouldWrite(const LastFix &stored, double latitude, double longitude, time_t now) {
        if (!stored.valid) {
            return true;
        }

        const time_t elapsed = (now > stored.timestamp) ? (now - stored.timestamp) : 0;
        if (elapsed < MIN_WRITE_INTERVAL_SEC) {
            return false;
        }

        return distanceMeters(stored.latitude, stored.longitude, latitude, longitude) > MOVE_THRESHOLD_M ||
               elapsed >= HEARTBEAT_INTERVAL_SEC;
    }

    uint32_t ageSeconds(const LastFix &stored, time_t now) {
        if (!stored.valid || now <= stored.timestamp) {
            return 0;
        }
        return static_cast<uint32_t>(now - stored.timestamp);
    }

    void formatAge(uint32_t seconds, char *buffer, size_t size) {
        if (seconds < 60U) {
            snprintf(buffer, size, "%us", seconds);
        } else if (seconds < 3600U) {
            snprintf(buffer, size, "%um", seconds / 60U);
        } else if (seconds < 86400U) {
            snprintf(buffer, size, "%uh", seconds / 3600U);
        } else {
            snprintf(buffer, size, "%ud", seconds / 86400U);
        }
    }

} // namespace LastFixPolicy
