/**
 * @file LastFixPolicy.h
 * @brief Pure write policy and age helpers for the remembered GNSS fix
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "LastFix.h"

#include <cstddef>
#include <cstdint>
#include <time.h>

namespace LastFixPolicy {

    /// Minimum displacement that makes a live fix worth persisting early
    constexpr double MOVE_THRESHOLD_M = 100.0;

    /// Minimum interval between two persisted fixes
    constexpr time_t MIN_WRITE_INTERVAL_SEC = 3600;

    /// Maximum interval between persisted fixes for a stationary device
    constexpr time_t HEARTBEAT_INTERVAL_SEC = 86400;

    /// Great-circle distance between two WGS84 positions, in meters
    double distanceMeters(double latitude1, double longitude1, double latitude2, double longitude2);

    /// Decide whether a live fix should replace the stored one
    bool shouldWrite(const LastFix &stored, double latitude, double longitude, time_t now);

    /// Age of a stored fix in whole seconds, clamped to zero when the clock moved backwards
    uint32_t ageSeconds(const LastFix &stored, time_t now);

    /// Render an age as seconds, minutes, hours or days
    void formatAge(uint32_t seconds, char *buffer, size_t size);

} // namespace LastFixPolicy
