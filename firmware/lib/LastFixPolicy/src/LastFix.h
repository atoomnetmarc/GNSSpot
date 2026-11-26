/**
 * @file LastFix.h
 * @brief Plain data struct holding the last remembered GNSS fix
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <time.h>

/**
 * @brief A previously observed valid GNSS position
 */
struct LastFix {
    bool valid = false;
    double latitude = -999999.0;
    double longitude = -999999.0;
    double altitude = -999999.0;
    time_t timestamp = 0;
};
