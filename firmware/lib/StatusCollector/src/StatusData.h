/**
 * @file StatusData.h
 * @brief Plain data struct with 21 raw-value fields for TFT status screen rendering
 *
 * All formatting (DOP ratings, NMEA client strings, time notation) remains
 * a render concern in TftStatus. StatusData carries only raw values.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <GpsData.h>

struct StatusData {
    // GPS (from GPSDataHub::getLatestData())
    bool gpsValid = false;
    double latitude = -999999.0;
    double longitude = -999999.0;
    float altitude = -999999.0f;
    GPSData::GpsFixType fixType = GPSData::GpsFixType::NONE;
    uint8_t satellites = 0;
    float hdop = -1.0f;
    float vdop = -1.0f;
    float pdop = -1.0f;

    // Remembered fix (shown only when there is no live fix)
    bool hasStoredFix = false;
    uint32_t fixAgeSec = 0;

    // System clock is usable (NTP sync or a live fix seen this boot)
    bool clockSynced = false;

    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;

    // WiFi (from WiFiManager)
    bool wifiAPMode = false;
    bool wifiConnected = false;
    String wifiSSID; // active SSID (AP SSID if AP mode, STA SSID if connected)
    String wifiIP;
    int wifiRSSI = 0;
    String wifiAPPassword; // only populated in AP mode

    // NMEA (from NmeaServer)
    bool nmeaRunning = false;
    int nmeaClientCount = 0;
    int nmeaMaxClients = 0;
    bool nmeaMdnsEnabled = false;
    String nmeaHostname;

    // MQTT (from MqttPublisher)
    bool mqttConnected = false;

    // UI override (from WebServer via StatusCollector)
    bool showAPScreen = false;
};
