/**
 * @file AppConfig.cpp
 * @brief ConfigStore-backed application configuration - implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "AppConfig.h"

#include "Version.h"

#include <Preferences.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <cstring>
#include <iterator>

static const char *TAG = "AppConfig";

AppConfig::AppConfig() : mStorage("gnsspot"), mStore(mStorage) {
}

void AppConfig::begin(const char *nameSpace) {
    (void)nameSpace;
    if (!mStorage.begin()) {
        ESP_LOGE(TAG, "Failed to open ConfigStore storage");
        return;
    }
    if (!mStore.begin(&mExtension)) {
        ESP_LOGE(TAG, "Failed to load ConfigStore");
        return;
    }
    ESP_LOGI(TAG, "ConfigStore ready");
}

void AppConfig::migrateLegacy() {
    Preferences legacy;
    if (!legacy.begin("gnsspot", false)) {
        return;
    }

    if (legacy.isKey(LEGACY_WIFI_SSID)) {
        const String ssid = legacy.getString(LEGACY_WIFI_SSID, "");
        const String password = legacy.getString(LEGACY_WIFI_PASS, "");
        config::WifiNetwork network = {};
        std::strncpy(network.ssid, ssid.c_str(), sizeof(network.ssid) - 1);
        std::strncpy(network.pass, password.c_str(), sizeof(network.pass) - 1);
        mStore.setWifiNetworks(&network, 1);
        legacy.remove(LEGACY_WIFI_SSID);
        legacy.remove(LEGACY_WIFI_PASS);
    }

    if (legacy.isKey(LEGACY_MQTT_HOST)) {
        std::strncpy(mExtension.mqttBroker, legacy.getString(LEGACY_MQTT_HOST, "").c_str(),
                     sizeof(mExtension.mqttBroker) - 1);
    }
    if (legacy.isKey(LEGACY_MQTT_PORT)) {
        mExtension.mqttPort = legacy.getInt(LEGACY_MQTT_PORT, DEFAULT_MQTT_PORT);
    }
    if (legacy.isKey(LEGACY_MQTT_USER)) {
        std::strncpy(mExtension.mqttUser, legacy.getString(LEGACY_MQTT_USER, "").c_str(),
                     sizeof(mExtension.mqttUser) - 1);
    }
    if (legacy.isKey(LEGACY_MQTT_PASS)) {
        std::strncpy(mExtension.mqttPass, legacy.getString(LEGACY_MQTT_PASS, "").c_str(),
                     sizeof(mExtension.mqttPass) - 1);
    }
    if (legacy.isKey(LEGACY_MQTT_BASE)) {
        std::strncpy(mExtension.mqttBase, legacy.getString(LEGACY_MQTT_BASE, "").c_str(),
                     sizeof(mExtension.mqttBase) - 1);
    }
    if (legacy.isKey(LEGACY_NMEA_TCP)) {
        mExtension.nmeaTcp = legacy.getBool(LEGACY_NMEA_TCP, true);
    }
    if (legacy.isKey(LEGACY_NMEA_MDNS)) {
        mExtension.nmeaMdns = legacy.getBool(LEGACY_NMEA_MDNS, true);
    }
    if (legacy.isKey(LEGACY_NMEA_MQTT)) {
        mExtension.nmeaMqtt = legacy.getBool(LEGACY_NMEA_MQTT, true);
    }
    if (legacy.isKey(LEGACY_AP_PASS)) {
        std::strncpy(mExtension.apPass, legacy.getString(LEGACY_AP_PASS, "").c_str(),
                     sizeof(mExtension.apPass) - 1);
    }
    if (legacy.isKey(LEGACY_FIRST_BOOT)) {
        mExtension.firstBoot = legacy.getString(LEGACY_FIRST_BOOT, "0") == "1";
    }

    const char *legacyKeys[] = {
        LEGACY_MQTT_HOST, LEGACY_MQTT_PORT, LEGACY_MQTT_USER, LEGACY_MQTT_PASS,
        LEGACY_MQTT_BASE, LEGACY_NMEA_TCP, LEGACY_NMEA_MDNS, LEGACY_NMEA_MQTT,
        LEGACY_AP_PASS, LEGACY_FIRST_BOOT};
    for (const char *key : legacyKeys) {
        if (legacy.isKey(key)) {
            legacy.remove(key);
        }
    }

    legacy.end();
    mExtension.save(mStorage);
}

void AppConfig::applyDefaults() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    String hostname = Version::Name;
    hostname.toLowerCase();
    char suffix[8];
    snprintf(suffix, sizeof(suffix), "-%02X%02X%02X", mac[3], mac[4], mac[5]);
    mStore.setDefaultHostname((hostname + suffix).c_str());

    const config::TimeConfig &time = mStore.timeConfig();
    if (time.timezone[0] == '\0' && time.ntpServer[0][0] == '\0') {
        config::TimeConfig defaults = {};
        std::strncpy(defaults.timezone, DEFAULT_TIMEZONE, sizeof(defaults.timezone) - 1);
        for (size_t i = 0; i < std::size(DEFAULT_NTP_SERVERS); i++) {
            std::strncpy(defaults.ntpServer[i], DEFAULT_NTP_SERVERS[i], sizeof(defaults.ntpServer[i]) - 1);
        }
        mStore.setTimeConfig(defaults);
    }

    if (mExtension.mqttBase[0] == '\0') {
        std::strncpy(mExtension.mqttBase, DEFAULT_MQTT_TOPIC_BASE, sizeof(mExtension.mqttBase) - 1);
    }
    if (mExtension.mqttPort == 0) {
        mExtension.mqttPort = DEFAULT_MQTT_PORT;
    }
    if (mExtension.apPass[0] == '\0') {
        generatePassword();
    }
}

void AppConfig::loadAll() {
    ESP_LOGI(TAG, "Loading config with defaults...");
    migrateLegacy();
    applyDefaults();
    mExtension.save(mStorage);
    ESP_LOGI(TAG, "Config loaded");
}

void AppConfig::resetAll() {
    ESP_LOGI(TAG, "Resetting all config to defaults");
    mStore.factoryReset();
    loadAll();
}

config::ConfigStore &AppConfig::store() {
    return mStore;
}

// --- MQTT ---

String AppConfig::getMqttBroker() const {
    return String(mExtension.mqttBroker);
}

void AppConfig::setMqttBroker(const String &host) {
    std::strncpy(mExtension.mqttBroker, host.c_str(), sizeof(mExtension.mqttBroker) - 1);
    mExtension.save(mStorage);
}

int AppConfig::getMqttPort() const {
    return mExtension.mqttPort;
}

void AppConfig::setMqttPort(int port) {
    mExtension.mqttPort = port;
    mExtension.save(mStorage);
}

String AppConfig::getMqttUser() const {
    return String(mExtension.mqttUser);
}

void AppConfig::setMqttUser(const String &user) {
    std::strncpy(mExtension.mqttUser, user.c_str(), sizeof(mExtension.mqttUser) - 1);
    mExtension.save(mStorage);
}

String AppConfig::getMqttPassword() const {
    return String(mExtension.mqttPass);
}

void AppConfig::setMqttPassword(const String &password) {
    std::strncpy(mExtension.mqttPass, password.c_str(), sizeof(mExtension.mqttPass) - 1);
    mExtension.save(mStorage);
}

String AppConfig::getMqttTopicBase() const {
    return String(mExtension.mqttBase);
}

void AppConfig::setMqttTopicBase(const String &base) {
    std::strncpy(mExtension.mqttBase, base.c_str(), sizeof(mExtension.mqttBase) - 1);
    mExtension.save(mStorage);
}

// --- NMEA Stream ---

bool AppConfig::getNmeaTcpEnabled() const {
    return mExtension.nmeaTcp;
}

void AppConfig::setNmeaTcpEnabled(bool enabled) {
    mExtension.nmeaTcp = enabled;
    mExtension.save(mStorage);
}

bool AppConfig::getNmeaMdnsEnabled() const {
    return mExtension.nmeaMdns;
}

void AppConfig::setNmeaMdnsEnabled(bool enabled) {
    mExtension.nmeaMdns = enabled;
    mExtension.save(mStorage);
}

bool AppConfig::getNmeaMqttEnabled() const {
    return mExtension.nmeaMqtt;
}

void AppConfig::setNmeaMqttEnabled(bool enabled) {
    mExtension.nmeaMqtt = enabled;
    mExtension.save(mStorage);
}

// --- System / AP ---

const char *AppConfig::getApPassword() const {
    return mExtension.apPass;
}

void AppConfig::setApPassword(const String &password) {
    std::strncpy(mExtension.apPass, password.c_str(), sizeof(mExtension.apPass) - 1);
    mExtension.save(mStorage);
}

// --- Password generation ---

bool AppConfig::isFirstBoot() const {
    return mExtension.firstBoot;
}

void AppConfig::generatePassword() {
    auto randomChar = [](char min, char max) -> char {
        const uint32_t r = esp_random();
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

    std::strncpy(mExtension.apPass, pw.c_str(), sizeof(mExtension.apPass) - 1);
    mExtension.firstBoot = true;
    mExtension.save(mStorage);
    ESP_LOGI(TAG, "Generated new AP password");
}

// --- Extension ---

const char *AppConfig::Extension::name() const {
    return "gnsspot";
}

bool AppConfig::Extension::load(config::Storage &storage) {
    char buffer[256] = {};

    if (storage.getString("mqtt_broker", buffer, sizeof(buffer))) {
        std::strncpy(mqttBroker, buffer, sizeof(mqttBroker) - 1);
    }
    if (storage.getString("mqtt_user", buffer, sizeof(buffer))) {
        std::strncpy(mqttUser, buffer, sizeof(mqttUser) - 1);
    }
    if (storage.getString("mqtt_pass", buffer, sizeof(buffer))) {
        std::strncpy(mqttPass, buffer, sizeof(mqttPass) - 1);
    }
    if (storage.getString("mqtt_base", buffer, sizeof(buffer))) {
        std::strncpy(mqttBase, buffer, sizeof(mqttBase) - 1);
    }
    if (storage.getString("ap_pass", buffer, sizeof(buffer))) {
        std::strncpy(apPass, buffer, sizeof(apPass) - 1);
    }

    mqttPort = storage.getInt("mqtt_port", mqttPort);
    nmeaTcp = storage.getBool("nmea_tcp", nmeaTcp);
    nmeaMdns = storage.getBool("nmea_mdns", nmeaMdns);
    nmeaMqtt = storage.getBool("nmea_mqtt", nmeaMqtt);
    firstBoot = storage.getBool("first_boot", firstBoot);
    return true;
}

bool AppConfig::Extension::save(config::Storage &storage) const {
    bool ok = true;
    ok = storage.putString("mqtt_broker", mqttBroker) && ok;
    ok = storage.putString("mqtt_user", mqttUser) && ok;
    ok = storage.putString("mqtt_pass", mqttPass) && ok;
    ok = storage.putString("mqtt_base", mqttBase) && ok;
    ok = storage.putString("ap_pass", apPass) && ok;
    ok = storage.putInt("mqtt_port", mqttPort) && ok;
    ok = storage.putBool("nmea_tcp", nmeaTcp) && ok;
    ok = storage.putBool("nmea_mdns", nmeaMdns) && ok;
    ok = storage.putBool("nmea_mqtt", nmeaMqtt) && ok;
    ok = storage.putBool("first_boot", firstBoot) && ok;
    return ok;
}

void AppConfig::Extension::clear() {
    mqttBroker[0] = '\0';
    mqttUser[0] = '\0';
    mqttPass[0] = '\0';
    std::strncpy(mqttBase, DEFAULT_MQTT_TOPIC_BASE, sizeof(mqttBase) - 1);
    apPass[0] = '\0';
    mqttPort = DEFAULT_MQTT_PORT;
    nmeaTcp = true;
    nmeaMdns = true;
    nmeaMqtt = true;
    firstBoot = false;
}
