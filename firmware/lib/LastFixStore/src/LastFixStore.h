/**
 * @file LastFixStore.h
 * @brief NVS-backed implementation of the last-fix cache
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ILastFixStore.h"

#include <Preferences.h>

/**
 * @brief Persists the last valid GNSS fix in its own NVS namespace
 */
class LastFixStore : public ILastFixStore {
public:
    LastFixStore() = default;

    void begin() override;
    LastFix get() const override;
    void observe(double latitude, double longitude, double altitude, time_t now) override;

    // Non-copyable, non-movable
    LastFixStore(const LastFixStore &) = delete;
    LastFixStore &operator=(const LastFixStore &) = delete;
    LastFixStore(LastFixStore &&) = delete;
    LastFixStore &operator=(LastFixStore &&) = delete;

private:
    mutable Preferences mPrefs;
    mutable LastFix mCache;
    mutable bool mLoaded = false;

    void load() const;
    void save(const LastFix &fix);
};
