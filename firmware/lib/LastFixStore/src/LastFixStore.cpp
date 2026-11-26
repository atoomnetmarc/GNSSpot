/**
 * @file LastFixStore.cpp
 * @brief NVS-backed last-fix cache implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "LastFixStore.h"

#include "LastFixPolicy.h"

#include <esp_log.h>

static const char *TAG = "LastFixStore";

static constexpr const char *NVS_NAMESPACE = "gnsspot_fix";
static constexpr const char *KEY_LAT = "lf_lat";
static constexpr const char *KEY_LON = "lf_lon";
static constexpr const char *KEY_ALT = "lf_alt";
static constexpr const char *KEY_TIME = "lf_time";

void LastFixStore::begin() {
    mPrefs.begin(NVS_NAMESPACE, false);
    mLoaded = false;
    load();
    ESP_LOGI(TAG, "Store opened (cached fix: %s)", mCache.valid ? "yes" : "no");
}

void LastFixStore::load() const {
    if (mLoaded) {
        return;
    }
    mLoaded = true;

    if (!mPrefs.isKey(KEY_LAT) || !mPrefs.isKey(KEY_LON) ||
        !mPrefs.isKey(KEY_ALT) || !mPrefs.isKey(KEY_TIME)) {
        return;
    }

    const String lat = mPrefs.getString(KEY_LAT, "");
    const String lon = mPrefs.getString(KEY_LON, "");
    if (lat.isEmpty() || lon.isEmpty()) {
        return;
    }

    mCache.valid = true;
    mCache.latitude = lat.toDouble();
    mCache.longitude = lon.toDouble();
    mCache.altitude = mPrefs.getString(KEY_ALT, "0").toDouble();
    mCache.timestamp = static_cast<time_t>(mPrefs.getLong(KEY_TIME, 0));
}

LastFix LastFixStore::get() const {
    load();
    return mCache;
}

void LastFixStore::save(const LastFix &fix) {
    mPrefs.putString(KEY_LAT, String(fix.latitude, 6));
    mPrefs.putString(KEY_LON, String(fix.longitude, 6));
    mPrefs.putString(KEY_ALT, String(fix.altitude, 1));
    mPrefs.putLong(KEY_TIME, static_cast<int64_t>(fix.timestamp));

    mCache = fix;
    mLoaded = true;
}

void LastFixStore::observe(double latitude, double longitude, double altitude, time_t now) {
    const LastFix stored = get();
    if (!LastFixPolicy::shouldWrite(stored, latitude, longitude, now)) {
        return;
    }

    LastFix next;
    next.valid = true;
    next.latitude = latitude;
    next.longitude = longitude;
    next.altitude = altitude;
    next.timestamp = now;

    save(next);
    ESP_LOGI(TAG, "Stored fix: %.6f, %.6f, %.1fm", latitude, longitude, altitude);
}
