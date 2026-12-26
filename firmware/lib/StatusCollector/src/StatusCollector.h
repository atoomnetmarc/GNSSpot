/**
 * @file StatusCollector.h
 * @brief Gathers status data from five data sources into a plain StatusData struct
 *
 * Horizontal split between data collection and rendering. StatusCollector
 * polls GPSDataHub, LastFixStore, WiFiManager, NmeaServer, and MqttPublisher
 * each cycle and returns a StatusData snapshot. TftStatus::renderData() consumes the
 * snapshot as a pure function — testable without hardware.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "StatusData.h"

class GPSDataHub;
class WiFiManager;
class NmeaServer;
class MqttPublisher;
class ILastFixStore;

class StatusCollector {
public:
    StatusCollector(GPSDataHub &gps, WiFiManager &wifi, NmeaServer &nmea,
                    MqttPublisher &mqtt);

    /// Inject the remembered-fix store; without it no cached position is shown
    void begin(ILastFixStore &lastFix);

    /// Poll all data sources and return a StatusData snapshot
    StatusData collect();

    /// Report a completed NTP sync; the flag stays set for this boot
    void setNtpSynced(bool synced);

    /// Enable/disable doxing-free mode (volatile, not persisted)
    void setDoxFreeEnabled(bool enabled);
    bool getDoxFreeEnabled() const;

    /// Force AP config screen on TFT display (volatile, not persisted)
    void setShowAPScreen(bool enabled);
    bool getShowAPScreen() const;

    // Non-copyable, non-movable
    StatusCollector(const StatusCollector &) = delete;
    StatusCollector &operator=(const StatusCollector &) = delete;
    StatusCollector(StatusCollector &&) = delete;
    StatusCollector &operator=(StatusCollector &&) = delete;

private:
    GPSDataHub *mGps = nullptr;
    WiFiManager *mWifi = nullptr;
    NmeaServer *mNmea = nullptr;
    MqttPublisher *mMqtt = nullptr;
    ILastFixStore *mLastFix = nullptr;
    bool mNtpSynced = false;
    bool mGpsFixSeen = false;
    bool mDoxFreeEnabled = false;
    bool mShowAPScreen = false;

    /// Overwrite sensitive fields with fake data when dox-free mode is active
    void sanitize(StatusData &data);
};
