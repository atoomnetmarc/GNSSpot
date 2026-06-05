/**
 * @file AppConfig.h
 * @brief NVS-backed application configuration — write-through persistence
 *
 * Every setXxx() writes immediately to NVS via Preferences::putXxx().
 * loadAll() initializes defaults for any key not yet in NVS.
 * No saveAll() needed — settings are always in sync with NVS.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <Preferences.h>

/**
 * @brief NVS-backed application configuration with write-through persistence
 */
class AppConfig {
public:
    // --- Lifecycle ---
    void begin(const char *nameSpace = "gnsspot");
    void loadAll();
    void resetAll();

    // --- WiFi ---
    String getWiFiSsid() const;
    void setWiFiSsid(const String &ssid);
    String getWiFiPassword() const;
    void setWiFiPassword(const String &password);

    // --- MQTT ---
    String getMqttBroker() const;
    void setMqttBroker(const String &host);
    int getMqttPort() const;
    void setMqttPort(int port);
    String getMqttUser() const;
    void setMqttUser(const String &user);
    String getMqttPassword() const;
    void setMqttPassword(const String &password);
    String getMqttTopicBase() const;
    void setMqttTopicBase(const String &base);

    // --- NMEA Stream ---
    bool getNmeaTcpEnabled() const;
    void setNmeaTcpEnabled(bool enabled);
    bool getNmeaMdnsEnabled() const;
    void setNmeaMdnsEnabled(bool enabled);
    bool getNmeaMqttEnabled() const;
    void setNmeaMqttEnabled(bool enabled);

    // --- Fallback Position (for generated no-fix GGA/RMC) ---
    double getFallbackLatitude() const;
    void setFallbackLatitude(double lat);
    double getFallbackLongitude() const;
    void setFallbackLongitude(double lon);
    double getFallbackAltitude() const;
    void setFallbackAltitude(double alt);

    // --- System / AP ---
    String getApPassword() const;
    void setApPassword(const String &password);

    // --- JSON export voor WebUI ---
    String toJson() const;
    bool fromJson(const String &json);

    // --- Password generation ---
    bool isFirstBoot() const;
    void generatePassword();

private:
    mutable Preferences mPrefs; // mutable — Preferences has internal state even on reads

    // --- Defaults ---
    static constexpr const char *DEFAULT_WIFI_SSID = "";
    static constexpr const char *DEFAULT_WIFI_PASSWORD = "";
    static constexpr const char *DEFAULT_MQTT_BROKER = "";
    static constexpr int DEFAULT_MQTT_PORT = 1883;
    static constexpr const char *DEFAULT_MQTT_USER = "";
    static constexpr const char *DEFAULT_MQTT_PASSWORD = "";
    static constexpr const char *DEFAULT_MQTT_TOPIC_BASE = "gnsspot";
    static constexpr bool DEFAULT_NMEA_TCP = true;
    static constexpr bool DEFAULT_NMEA_MDNS = true;
    static constexpr bool DEFAULT_NMEA_MQTT = true;
    static constexpr double DEFAULT_FALLBACK_LAT = 0.0;
    static constexpr double DEFAULT_FALLBACK_LON = 0.0;
    static constexpr double DEFAULT_FALLBACK_ALT = 0.0;
    static constexpr const char *DEFAULT_AP_PASSWORD = "";

    // --- NVS Keys (max 15 chars for ESP32 Preferences) ---
    static constexpr const char *KEY_WIFI_SSID = "wifi_ssid";
    static constexpr const char *KEY_WIFI_PASS = "wifi_pass";
    static constexpr const char *KEY_MQTT_HOST = "mqtt_host";
    static constexpr const char *KEY_MQTT_PORT = "mqtt_port";
    static constexpr const char *KEY_MQTT_USER = "mqtt_user";
    static constexpr const char *KEY_MQTT_PASS = "mqtt_pass";
    static constexpr const char *KEY_MQTT_BASE = "mqtt_base";
    static constexpr const char *KEY_NMEA_TCP = "nmea_tcp";
    static constexpr const char *KEY_NMEA_MDNS = "nmea_mdns";
    static constexpr const char *KEY_NMEA_MQTT = "nmea_mqtt";
    static constexpr const char *KEY_FB_LAT = "fb_lat";
    static constexpr const char *KEY_FB_LON = "fb_lon";
    static constexpr const char *KEY_FB_ALT = "fb_alt";
    static constexpr const char *KEY_AP_PASS = "ap_pass";
    static constexpr const char *KEY_FIRST_BOOT = "first_boot";
};
