/**
 * @file ILastFixStore.h
 * @brief Narrow interface for the last-fix cache, mockable in host tests
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "LastFix.h"

/**
 * @brief Storage seam for the last valid GNSS fix
 */
class ILastFixStore {
public:
    virtual ~ILastFixStore() = default;

    /// Open the backing store and load any cached fix
    virtual void begin() = 0;

    /// Return the cached fix; invalid when no fix has ever been stored
    virtual LastFix get() const = 0;

    /// Apply the write policy to a live fix and persist it when eligible
    virtual void observe(double latitude, double longitude, double altitude, time_t now) = 0;
};
