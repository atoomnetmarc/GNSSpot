/**
 * @file AppConfig.h
 * @brief ConfigStore-backed application configuration
 *
 * Every setXxx() writes immediately to ConfigStore. loadAll() applies defaults
 * for keys that are not persisted and migrates legacy NVS keys once. The
 * ConfigStore core holds hostname, WiFi networks, time settings and the portal
 * password; the extension holds the GNSSpot keys.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <ConfigStore.h>
#include <esp32/PreferencesStorage.h>

/**
 * @brief Application configuration backed by the ConfigStore library
 */
class AppConfig {
public:
    AppConfig();

    // --- Lifecycle ---
    void begin(const char *nameSpace = "gnsspot");
    void loadAll();
    void resetAll();

    // --- ConfigStore core: hostname, WiFi networks, time, portal password ---
    config::ConfigStore &store();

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

    // --- System / AP ---
    const char *getApPassword() const;
    void setApPassword(const String &password);

    // --- Password generation ---
    bool isFirstBoot() const;
    void generatePassword();

private:
    class Extension : public config::Extension {
    public:
        const char *name() const override;
        bool load(config::Storage &storage) override;
        bool save(config::Storage &storage) const override;
        void clear() override;

        char mqttBroker[129] = {};
        char mqttUser[65] = {};
        char mqttPass[65] = {};
        char mqttBase[65] = "gnsspot";
        char apPass[17] = {};
        int mqttPort = 1883;
        bool nmeaTcp = true;
        bool nmeaMdns = true;
        bool nmeaMqtt = true;
        bool firstBoot = false;
    };

    void migrateLegacy();
    void applyDefaults();

    config::esp32::PreferencesStorage mStorage;
    config::ConfigStore mStore;
    Extension mExtension;

    // --- Legacy NVS keys, used once for migration ---
    static constexpr const char *LEGACY_WIFI_SSID = "wifi_ssid";
    static constexpr const char *LEGACY_WIFI_PASS = "wifi_pass";
    static constexpr const char *LEGACY_MQTT_HOST = "mqtt_host";
    static constexpr const char *LEGACY_MQTT_PORT = "mqtt_port";
    static constexpr const char *LEGACY_MQTT_USER = "mqtt_user";
    static constexpr const char *LEGACY_MQTT_PASS = "mqtt_pass";
    static constexpr const char *LEGACY_MQTT_BASE = "mqtt_base";
    static constexpr const char *LEGACY_NMEA_TCP = "nmea_tcp";
    static constexpr const char *LEGACY_NMEA_MDNS = "nmea_mdns";
    static constexpr const char *LEGACY_NMEA_MQTT = "nmea_mqtt";
    static constexpr const char *LEGACY_AP_PASS = "ap_pass";
    static constexpr const char *LEGACY_FIRST_BOOT = "first_boot";

    // --- Defaults ---
    static constexpr const char *DEFAULT_MQTT_TOPIC_BASE = "gnsspot";
    static constexpr int DEFAULT_MQTT_PORT = 1883;
    static constexpr const char *DEFAULT_TIMEZONE = "UTC0";
    static constexpr const char *DEFAULT_NTP_SERVERS[] = {"pool.ntp.org", "time.nist.gov"};
};
