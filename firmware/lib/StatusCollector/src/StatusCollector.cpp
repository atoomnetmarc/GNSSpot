/**
 * @file StatusCollector.cpp
 * @brief Implementation of StatusCollector — polls all data sources
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "StatusCollector.h"

#include <GpsDataHub.h>
#include <MqttPublisher.h>
#include <NmeaServer.h>
#include <WiFiManager.h>

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

StatusCollector::StatusCollector(GPSDataHub &gps, WiFiManager &wifi, NmeaServer &nmea,
                                 MqttPublisher &mqtt)
    : mGps(&gps), mWifi(&wifi), mNmea(&nmea), mMqtt(&mqtt) {
}

// ---------------------------------------------------------------------------
// collect() — polls all data sources, returns snapshot
// ---------------------------------------------------------------------------

StatusData StatusCollector::collect() {
    StatusData data;

    // --- GPS ---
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

    // --- AP screen override (volatile, from WebUI) ---
    data.showAPScreen = mShowAPScreen;

    return data;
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
    // GPS
    data.gpsValid = true;
    data.latitude = 52.133438;
    data.longitude = 6.006702;
    data.altitude = 42.0F;
    data.fixType = GPSData::GpsFixType::D3;
    data.satellites = 12;
    data.hdop = 0.8F;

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
