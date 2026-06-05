/**
 * @file AppConfig.cpp
 * @brief NVS-backed application configuration — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "AppConfig.h"
#include <ArduinoJson.h>
#include <esp_log.h>
#include <esp_random.h>

static const char *TAG = "AppConfig";

void AppConfig::begin(const char *nameSpace) {
    mPrefs.begin(nameSpace, false);
    ESP_LOGI(TAG, "Opened NVS namespace '%s'", nameSpace);
}

void AppConfig::loadAll() {
    ESP_LOGI(TAG, "Loading config with defaults...");

    // WiFi
    if (!mPrefs.isKey(KEY_WIFI_SSID)) {
        mPrefs.putString(KEY_WIFI_SSID, DEFAULT_WIFI_SSID);
    }
    if (!mPrefs.isKey(KEY_WIFI_PASS)) {
        mPrefs.putString(KEY_WIFI_PASS, DEFAULT_WIFI_PASSWORD);
    }

    // MQTT
    if (!mPrefs.isKey(KEY_MQTT_HOST)) {
        mPrefs.putString(KEY_MQTT_HOST, DEFAULT_MQTT_BROKER);
    }
    if (!mPrefs.isKey(KEY_MQTT_PORT)) {
        mPrefs.putInt(KEY_MQTT_PORT, DEFAULT_MQTT_PORT);
    }
    if (!mPrefs.isKey(KEY_MQTT_USER)) {
        mPrefs.putString(KEY_MQTT_USER, DEFAULT_MQTT_USER);
    }
    if (!mPrefs.isKey(KEY_MQTT_PASS)) {
        mPrefs.putString(KEY_MQTT_PASS, DEFAULT_MQTT_PASSWORD);
    }
    if (!mPrefs.isKey(KEY_MQTT_BASE)) {
        mPrefs.putString(KEY_MQTT_BASE, DEFAULT_MQTT_TOPIC_BASE);
    }

    // Fallback position (for generated no-fix GGA/RMC)
    if (!mPrefs.isKey(KEY_FB_LAT)) {
        mPrefs.putString(KEY_FB_LAT, "");
    }
    if (!mPrefs.isKey(KEY_FB_LON)) {
        mPrefs.putString(KEY_FB_LON, "");
    }
    if (!mPrefs.isKey(KEY_FB_ALT)) {
        mPrefs.putString(KEY_FB_ALT, "0");
    }

    // NMEA
    if (!mPrefs.isKey(KEY_NMEA_TCP)) {
        mPrefs.putBool(KEY_NMEA_TCP, DEFAULT_NMEA_TCP);
    }
    if (!mPrefs.isKey(KEY_NMEA_MDNS)) {
        mPrefs.putBool(KEY_NMEA_MDNS, DEFAULT_NMEA_MDNS);
    }
    if (!mPrefs.isKey(KEY_NMEA_MQTT)) {
        mPrefs.putBool(KEY_NMEA_MQTT, DEFAULT_NMEA_MQTT);
    }

    // AP / System
    if (!mPrefs.isKey(KEY_AP_PASS)) {
        // Auto-generate AP password on first boot
        generatePassword();
        mPrefs.putString(KEY_FIRST_BOOT, "1");
        ESP_LOGI(TAG, "First boot — generated AP password");
    }
    if (!mPrefs.isKey(KEY_FIRST_BOOT)) {
        mPrefs.putString(KEY_FIRST_BOOT, "0");
    }

    ESP_LOGI(TAG, "Config loaded");
}

void AppConfig::resetAll() {
    ESP_LOGI(TAG, "Resetting all config to defaults");
    mPrefs.clear();
    loadAll();
}

// --- WiFi ---

String AppConfig::getWiFiSsid() const {
    return mPrefs.getString(KEY_WIFI_SSID, DEFAULT_WIFI_SSID);
}

void AppConfig::setWiFiSsid(const String &ssid) {
    mPrefs.putString(KEY_WIFI_SSID, ssid);
}

String AppConfig::getWiFiPassword() const {
    return mPrefs.getString(KEY_WIFI_PASS, DEFAULT_WIFI_PASSWORD);
}

void AppConfig::setWiFiPassword(const String &password) {
    mPrefs.putString(KEY_WIFI_PASS, password);
}

// --- MQTT ---

String AppConfig::getMqttBroker() const {
    return mPrefs.getString(KEY_MQTT_HOST, DEFAULT_MQTT_BROKER);
}

void AppConfig::setMqttBroker(const String &host) {
    mPrefs.putString(KEY_MQTT_HOST, host);
}

int AppConfig::getMqttPort() const {
    return mPrefs.getInt(KEY_MQTT_PORT, DEFAULT_MQTT_PORT);
}

void AppConfig::setMqttPort(int port) {
    mPrefs.putInt(KEY_MQTT_PORT, port);
}

String AppConfig::getMqttUser() const {
    return mPrefs.getString(KEY_MQTT_USER, DEFAULT_MQTT_USER);
}

void AppConfig::setMqttUser(const String &user) {
    mPrefs.putString(KEY_MQTT_USER, user);
}

String AppConfig::getMqttPassword() const {
    return mPrefs.getString(KEY_MQTT_PASS, DEFAULT_MQTT_PASSWORD);
}

void AppConfig::setMqttPassword(const String &password) {
    mPrefs.putString(KEY_MQTT_PASS, password);
}

String AppConfig::getMqttTopicBase() const {
    return mPrefs.getString(KEY_MQTT_BASE, DEFAULT_MQTT_TOPIC_BASE);
}

void AppConfig::setMqttTopicBase(const String &base) {
    mPrefs.putString(KEY_MQTT_BASE, base);
}

// --- NMEA Stream ---

bool AppConfig::getNmeaTcpEnabled() const {
    return mPrefs.getBool(KEY_NMEA_TCP, DEFAULT_NMEA_TCP);
}

void AppConfig::setNmeaTcpEnabled(bool enabled) {
    mPrefs.putBool(KEY_NMEA_TCP, enabled);
}

bool AppConfig::getNmeaMdnsEnabled() const {
    return mPrefs.getBool(KEY_NMEA_MDNS, DEFAULT_NMEA_MDNS);
}

void AppConfig::setNmeaMdnsEnabled(bool enabled) {
    mPrefs.putBool(KEY_NMEA_MDNS, enabled);
}

bool AppConfig::getNmeaMqttEnabled() const {
    return mPrefs.getBool(KEY_NMEA_MQTT, DEFAULT_NMEA_MQTT);
}

void AppConfig::setNmeaMqttEnabled(bool enabled) {
    mPrefs.putBool(KEY_NMEA_MQTT, enabled);
}

// --- Fallback Position ---

double AppConfig::getFallbackLatitude() const {
    String val = mPrefs.getString(KEY_FB_LAT, "");
    return val.isEmpty() ? DEFAULT_FALLBACK_LAT : val.toDouble();
}

void AppConfig::setFallbackLatitude(double lat) {
    mPrefs.putString(KEY_FB_LAT, String(lat, 6));
}

double AppConfig::getFallbackLongitude() const {
    String val = mPrefs.getString(KEY_FB_LON, "");
    return val.isEmpty() ? DEFAULT_FALLBACK_LON : val.toDouble();
}

void AppConfig::setFallbackLongitude(double lon) {
    mPrefs.putString(KEY_FB_LON, String(lon, 6));
}

double AppConfig::getFallbackAltitude() const {
    String val = mPrefs.getString(KEY_FB_ALT, "0");
    return val.isEmpty() ? DEFAULT_FALLBACK_ALT : val.toDouble();
}

void AppConfig::setFallbackAltitude(double alt) {
    mPrefs.putString(KEY_FB_ALT, String(alt, 1));
}

// --- System / AP ---

String AppConfig::getApPassword() const {
    return mPrefs.getString(KEY_AP_PASS, DEFAULT_AP_PASSWORD);
}

void AppConfig::setApPassword(const String &password) {
    mPrefs.putString(KEY_AP_PASS, password);
}

// --- Password generation ---

bool AppConfig::isFirstBoot() const {
    return mPrefs.getString(KEY_FIRST_BOOT, "0") == "1";
}

void AppConfig::generatePassword() {
    // Pattern: one uppercase + five lowercase + four digits = "Xxxxxx0000"
    auto randomChar = [](char min, char max) -> char {
        uint32_t r = esp_random();
        return static_cast<char>(min + (r % (max - min + 1)));
    };

    String pw;
    pw.reserve(10);
    pw += randomChar('A', 'Z');
    for (int i = 1; i < 6; i++) {
        pw += randomChar('a', 'z');
    }
    for (int i = 0; i < 4; i++) {
        pw += randomChar('0', '9');
    }

    mPrefs.putString(KEY_AP_PASS, pw);
    ESP_LOGI(TAG, "Generated new AP password");
}

// --- JSON export/import ---

String AppConfig::toJson() const {
    JsonDocument doc;

    doc["wifi_ssid"] = getWiFiSsid();
    doc["wifi_password"] = "";
    doc["mqtt_host"] = getMqttBroker();
    doc["mqtt_port"] = getMqttPort();
    doc["mqtt_user"] = getMqttUser();
    doc["mqtt_password"] = "";
    doc["mqtt_base"] = getMqttTopicBase();
    doc["nmea_tcp"] = getNmeaTcpEnabled();
    doc["nmea_mdns"] = getNmeaMdnsEnabled();
    doc["nmea_mqtt"] = getNmeaMqttEnabled();
    doc["fallback_lat"] = getFallbackLatitude();
    doc["fallback_lon"] = getFallbackLongitude();
    doc["fallback_alt"] = getFallbackAltitude();
    doc["ap_password"] = "";

    String result;
    serializeJson(doc, result);
    return result;
}

bool AppConfig::fromJson(const String &json) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        ESP_LOGE(TAG, "JSON parse error: %s", err.c_str());
        return false;
    }

    if (doc["wifi_ssid"].is<const char *>()) {
        setWiFiSsid(doc["wifi_ssid"].as<String>());
    }
    if (doc["wifi_password"].is<const char *>() && doc["wifi_password"].as<String>().length() > 0) {
        setWiFiPassword(doc["wifi_password"].as<String>());
    }
    if (doc["mqtt_host"].is<const char *>()) {
        setMqttBroker(doc["mqtt_host"].as<String>());
    }
    if (!doc["mqtt_port"].isNull()) {
        setMqttPort(doc["mqtt_port"].as<int>());
    }
    if (doc["mqtt_user"].is<const char *>()) {
        setMqttUser(doc["mqtt_user"].as<String>());
    }
    if (doc["mqtt_password"].is<const char *>() && doc["mqtt_password"].as<String>().length() > 0) {
        setMqttPassword(doc["mqtt_password"].as<String>());
    }
    if (doc["mqtt_base"].is<const char *>()) {
        setMqttTopicBase(doc["mqtt_base"].as<String>());
    }
    if (doc["nmea_tcp"].is<bool>()) {
        setNmeaTcpEnabled(doc["nmea_tcp"].as<bool>());
    }
    if (doc["nmea_mdns"].is<bool>()) {
        setNmeaMdnsEnabled(doc["nmea_mdns"].as<bool>());
    }
    if (doc["nmea_mqtt"].is<bool>()) {
        setNmeaMqttEnabled(doc["nmea_mqtt"].as<bool>());
    }
    if (!doc["fallback_lat"].isNull()) {
        setFallbackLatitude(doc["fallback_lat"].as<double>());
    }
    if (!doc["fallback_lon"].isNull()) {
        setFallbackLongitude(doc["fallback_lon"].as<double>());
    }
    if (!doc["fallback_alt"].isNull()) {
        setFallbackAltitude(doc["fallback_alt"].as<double>());
    }
    if (doc["ap_password"].is<const char *>() && doc["ap_password"].as<String>().length() > 0) {
        setApPassword(doc["ap_password"].as<String>());
    }

    ESP_LOGI(TAG, "Config updated from JSON");
    return true;
}
