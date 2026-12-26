/**
 * @file StatusCollector.cpp
 * @brief Implementation of StatusCollector — polls all data sources
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "StatusCollector.h"

#include "ILastFixStore.h"
#include "LastFixPolicy.h"

#include <GpsDataHub.h>
#include <MqttPublisher.h>
#include <NmeaServer.h>
#include <WiFiManager.h>
#include <time.h>

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

StatusCollector::StatusCollector(GPSDataHub &gps, WiFiManager &wifi, NmeaServer &nmea,
                                 MqttPublisher &mqtt)
    : mGps(&gps), mWifi(&wifi), mNmea(&nmea), mMqtt(&mqtt) {
}

void StatusCollector::begin(ILastFixStore &lastFix) {
    mLastFix = &lastFix;
}

// ---------------------------------------------------------------------------
// collect() — polls all data sources, returns snapshot
// ---------------------------------------------------------------------------

StatusData StatusCollector::collect() {
    StatusData data;

    // --- GPS ---
    const time_t now = time(nullptr);
    if (mGps) {
        GPSData gps = mGps->getLatestData();
        data.gpsValid = gps.Valid;
        data.latitude = gps.Latitude;
        data.longitude = gps.Longitude;
        data.altitude = static_cast<float>(gps.Altitude);
        data.fixType = gps.FixType;
        data.satellites = gps.Satellites;
        data.hdop = gps.Hdop;
        data.vdop = gps.Vdop;
        data.pdop = gps.Pdop;
        data.year = gps.Year;
        data.month = gps.Month;
        data.day = gps.Day;
        data.hour = gps.Hour;
        data.minute = gps.Minute;
        data.second = gps.Second;

        if (gps.Valid && gps.FixType != GPSData::GpsFixType::NONE) {
            mGpsFixSeen = true;
            if (mLastFix) {
                mLastFix->observe(gps.Latitude, gps.Longitude, gps.Altitude, now);
            }
        }
    }

    // --- Remembered fix: age is always available, coordinates only without a live fix ---
    if (mLastFix) {
        const LastFix stored = mLastFix->get();
        if (stored.valid) {
            data.hasStoredFix = true;
            data.fixAgeSec = LastFixPolicy::ageSeconds(stored, now);
            if (!data.gpsValid) {
                data.latitude = stored.latitude;
                data.longitude = stored.longitude;
                data.altitude = static_cast<float>(stored.altitude);
            }
        }
    }

    // --- Clock for the title bar: system time once NTP or a live fix synced it ---
    data.clockSynced = mNtpSynced || mGpsFixSeen;
    if (!data.gpsValid && data.clockSynced) {
        struct tm *utc = gmtime(&now);
        if (utc != nullptr) {
            data.year = static_cast<uint16_t>(utc->tm_year + 1900);
            data.month = static_cast<uint8_t>(utc->tm_mon + 1);
            data.day = static_cast<uint8_t>(utc->tm_mday);
            data.hour = static_cast<uint8_t>(utc->tm_hour);
            data.minute = static_cast<uint8_t>(utc->tm_min);
            data.second = static_cast<uint8_t>(utc->tm_sec);
        }
    }

    // --- WiFi ---
    if (mWifi) {
        data.wifiAPMode = mWifi->isAPMode();
        data.wifiConnected = mWifi->isConnected();
        data.wifiIP = mWifi->getLocalIP();
        data.wifiRSSI = mWifi->getRSSI();

        // Always collect AP credentials (needed for showAPScreen toggle in STA mode)
        data.wifiSSID = mWifi->getAPSSID();
        data.wifiAPPassword = mWifi->getAPPassword();

        // Override with connected STA SSID when actually in STA mode without toggle
        if (data.wifiConnected && !data.wifiAPMode && !mShowAPScreen) {
            data.wifiSSID = mWifi->getSSID();
        }
    }

    // --- NMEA ---
    if (mNmea) {
        data.nmeaRunning = mNmea->isRunning();
        data.nmeaClientCount = mNmea->getClientCount();
        data.nmeaMaxClients = mNmea->getMaxClients();
        data.nmeaMdnsEnabled = mNmea->isMdnsEnabled();
        data.nmeaHostname = mNmea->getHostname();
    }

    // --- MQTT ---
    if (mMqtt) {
        data.mqttConnected = mMqtt->isConnected();
    }

    // --- Doxing-free sanitization (volatile, not persisted) ---
    if (mDoxFreeEnabled) {
        sanitize(data);
    }

    // --- AP screen override (volatile, from web UI or serial CLI) ---
    data.showAPScreen = mShowAPScreen;

    return data;
}

// ---------------------------------------------------------------------------
// Clock validity
// ---------------------------------------------------------------------------

void StatusCollector::setNtpSynced(bool synced) {
    if (synced) {
        mNtpSynced = true;
    }
}

// ---------------------------------------------------------------------------
// Doxing-free mode (volatile)
// ---------------------------------------------------------------------------

void StatusCollector::setDoxFreeEnabled(bool enabled) {
    mDoxFreeEnabled = enabled;
}

bool StatusCollector::getDoxFreeEnabled() const {
    return mDoxFreeEnabled;
}

// ---------------------------------------------------------------------------
// AP screen override (volatile)
// ---------------------------------------------------------------------------

void StatusCollector::setShowAPScreen(bool enabled) {
    mShowAPScreen = enabled;
}

bool StatusCollector::getShowAPScreen() const {
    return mShowAPScreen;
}

// ---------------------------------------------------------------------------
// sanitize() — overwrite sensitive fields with fake data
// ---------------------------------------------------------------------------

void StatusCollector::sanitize(StatusData &data) {
    // GPS — keep the live/cached distinction intact while hiding real coordinates
    data.latitude = 52.133438;
    data.longitude = 6.006702;
    data.altitude = 42.0F;
    if (data.gpsValid) {
        data.fixType = GPSData::GpsFixType::D3;
        data.satellites = 12;
        data.hdop = 0.8F;
    } else {
        data.hasStoredFix = true;
        data.fixAgeSec = 7200;
    }

    // Time
    data.year = 2026;
    data.month = 5;
    data.day = 23;
    data.hour = 13;
    data.minute = 37;
    data.second = 37;

    // WiFi
    data.wifiSSID = "MyWiFi";
    data.wifiIP = "192.168.1.100";
    data.wifiRSSI = -42;
    data.wifiAPPassword = "doxfree";

    // NMEA
    data.nmeaClientCount = 4;
    data.nmeaMaxClients = 10;
    data.nmeaHostname = "gnsspot";
}
