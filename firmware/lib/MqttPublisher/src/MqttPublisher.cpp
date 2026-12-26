/**
 * @file MqttPublisher.cpp
 * @brief GNSSpot MQTT publisher — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "MqttPublisher.h"
#include "NmeaServer.h"
#include "Version.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <time.h>

static const char *TAG = "MqttPublisher";

static constexpr time_t TIME_VALID_AFTER = 1577836800; // 2020-01-01 00:00:00 UTC

static bool isClockSet() {
    return time(nullptr) >= TIME_VALID_AFTER;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void MqttPublisher::begin(PubSubClient &mqttClient, const String &topicBase, GPSDataHub &gpsHub,
                          const DeviceInfo &deviceInfo) {
    mMqttClient = &mqttClient;
    mMqttClient->setBufferSize(MQTT_BUFFER_SIZE);
    mTopicBase = topicBase;
    mGpsHub = &gpsHub;
    mDeviceInfo = deviceInfo;
    mMutex = xSemaphoreCreateMutex();

    // Hostname fallback: derive from Version::Name + MAC suffix if not provided
    if (mDeviceInfo.hostname.isEmpty()) {
        mDeviceInfo.hostname = buildHostname();
    }

    BaseType_t ret = xTaskCreate(
        publisherTask,
        "mqttPub",
        4096,
        this,
        2,
        &mTaskHandle);

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Task creation failed");
        mTaskHandle = nullptr;
        return;
    }

    mGpsHub->subscribe(mTaskHandle);
    ESP_LOGI(TAG, "Started — topic base: '%s', host: %s", mTopicBase.c_str(), mDeviceInfo.hostname.c_str());
}

// ---------------------------------------------------------------------------
// Connect / Reconnect
// ---------------------------------------------------------------------------

void MqttPublisher::onMqttConnected() {
    publishStatus("online");
    publishDeviceInfo();
    publishStoredLastFix();
}

bool MqttPublisher::connect(const String &broker, uint16_t port, const String &user, const String &pass) {
    if (!mMqttClient) {
        return false;
    }

    mBroker = broker;
    mPort = port;
    mBrokerUser = user;
    mBrokerPass = pass;

    mClientId = String(Version::Name) + "-" + WiFi.macAddress();
    mLwtTopic = buildTopic("status");

    mMqttClient->setServer(mBroker.c_str(), mPort);

    if (attemptConnect()) {
        ESP_LOGI(TAG, "MQTT connected to %s:%d", mBroker.c_str(), mPort);
        mLastReconnectAttempt = 0;
        onMqttConnected();
        return true;
    }

    ESP_LOGW(TAG, "MQTT connect failed — rc=%d", mMqttClient->state());
    mLastReconnectAttempt = millis();
    return false;
}

// --- IMqttPublisher ---

String MqttPublisher::getTopicBase() const {
    return mTopicBase;
}

bool MqttPublisher::publish(const char *topic, const char *payload, bool retained) {
    if (!mMqttClient) {
        return false;
    }
    if (!mMqttClient->connected()) {
        return false; // QoS 0 — drop
    }

    xSemaphoreTake(mMutex, portMAX_DELAY);
    bool ok = mMqttClient->publish(topic, payload, retained);
    xSemaphoreGive(mMutex);

    return ok;
}

// --- Topic-specific publishing ---

void MqttPublisher::publishParsed(const GPSData &data) {
    String json = serializeGpsData(data);
    String topic = buildTopic("gnss");
    publish(topic.c_str(), json.c_str(), false);
}

void MqttPublisher::publishStatus(const char *status) {
    String topic = buildTopic("status");
    publish(topic.c_str(), status, true);
    ESP_LOGI(TAG, "Status: %s", status);
}

// --- Configuration ---

void MqttPublisher::setTopicBase(const String &topicBase) {
    xSemaphoreTake(mMutex, portMAX_DELAY);
    mTopicBase = topicBase;
    xSemaphoreGive(mMutex);
    ESP_LOGI(TAG, "Topic base changed to: '%s'", topicBase.c_str());
}

// --- Thread-safe client loop ---

bool MqttPublisher::loopClient() {
    if (!mMqttClient) {
        return false;
    }
    xSemaphoreTake(mMutex, portMAX_DELAY);
    bool ok = mMqttClient->loop();
    xSemaphoreGive(mMutex);
    return ok;
}

// --- Status queries ---

bool MqttPublisher::isConnected() const {
    return mMqttClient && mMqttClient->connected();
}

String MqttPublisher::getStatusTopic() const {
    return buildTopic("status");
}

// ---------------------------------------------------------------------------
// Discovery topics (retained, published on each MQTT connect)
// ---------------------------------------------------------------------------

static const char *resetReasonString(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:
            return "power_on";
        case ESP_RST_EXT:
            return "external_pin";
        case ESP_RST_SW:
            return "software";
        case ESP_RST_PANIC:
            return "panic";
        case ESP_RST_INT_WDT:
            return "int_wdt";
        case ESP_RST_TASK_WDT:
            return "task_wdt";
        case ESP_RST_WDT:
            return "other_wdt";
        case ESP_RST_DEEPSLEEP:
            return "deep_sleep";
        case ESP_RST_BROWNOUT:
            return "brownout";
        case ESP_RST_SDIO:
            return "sdio";
        default:
            return "unknown";
    }
}

void MqttPublisher::publishDeviceInfo() {
    // 1. {base}/device/hostname
    {
        String topic = buildTopic("device/hostname");
        publish(topic.c_str(), mDeviceInfo.hostname.c_str(), true);
    }

    // 2. {base}/device/network — re-published when the global IPv6 address changes
    publishNetworkInfo();

    // 3. {base}/device/version
    {
        JsonDocument doc;
        doc["fw"] = mDeviceInfo.fwVersion;
        doc["build"] = mDeviceInfo.fwBuildDate;
        doc["sdk"] = esp_get_idf_version();
        String json;
        serializeJson(doc, json);
        String topic = buildTopic("device/version");
        publish(topic.c_str(), json.c_str(), true);
    }

    // 4. {base}/device/capabilities
    {
        String topic = buildTopic("device/capabilities");
        publish(topic.c_str(), R"(["nmea-tcp","nmea-mqtt","gps-json-mqtt","mDNS","web-config","OTA"])", true);
    }

    // 5. {base}/device/config
    {
        JsonDocument doc;
        doc["tcp_enabled"] = mDeviceInfo.nmeaTcpEnabled;
        doc["mdns_enabled"] = mDeviceInfo.nmeaMdnsEnabled;
        doc["nmea_mqtt_enabled"] = mDeviceInfo.nmeaMqttEnabled;
        String json;
        serializeJson(doc, json);
        String topic = buildTopic("device/config");
        publish(topic.c_str(), json.c_str(), true);
    }

    // 6. {base}/device/boot - until it is published with the boot time
    if (!mBootInfoPublished) {
        publishBootInfo();
    }

    ESP_LOGI(TAG, "Discovery topics published (boot=%s)", mBootInfoPublished ? "yes" : "first");
}

void MqttPublisher::publishBootInfo() {
    const bool clockSet = isClockSet();
    JsonDocument doc;
    doc["reason"] = resetReasonString(esp_reset_reason());
    doc["fw"] = mDeviceInfo.fwVersion;
    if (clockSet) {
        const time_t bootTime = time(nullptr) - static_cast<time_t>(esp_timer_get_time() / 1000000);
        struct tm utc;
        char timeBuf[32];
        strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%dT%H:%M:%SZ", gmtime_r(&bootTime, &utc));
        doc["time"] = timeBuf;
    }
    String json;
    serializeJson(doc, json);
    String topic = buildTopic("device/boot");
    mBootInfoPublished = publish(topic.c_str(), json.c_str(), true) && clockSet;
}

void MqttPublisher::publishNetworkInfo() {
    String nmeaHost = mDeviceInfo.hostname + ".local";

    JsonDocument netDoc;
    netDoc["hostname"] = mDeviceInfo.hostname;
    netDoc["ipv4"] = WiFi.localIP().toString();
    mPublishedIpv6 = WiFi.globalIPv6();
    JsonArray ipv6 = netDoc["ipv6"].to<JsonArray>();
    ipv6.add(WiFi.linkLocalIPv6().toString());
    if (mPublishedIpv6 != IN6ADDR_ANY) {
        ipv6.add(mPublishedIpv6.toString());
    }
    netDoc["mode"] = (WiFi.getMode() == WIFI_MODE_AP) ? "AP" : "STA";
    netDoc["ssid"] = WiFi.SSID();
    netDoc["nmea_port"] = 10110;
    netDoc["nmea_mdns"] = "_nmea-0183._tcp";
    netDoc["nmea_host"] = nmeaHost;

    String netJson;
    serializeJson(netDoc, netJson);
    String topic = buildTopic("device/network");
    publish(topic.c_str(), netJson.c_str(), true);
    ESP_LOGI(TAG, "Network info published");
}

// ---------------------------------------------------------------------------
// Periodic telemetry
// ---------------------------------------------------------------------------

void MqttPublisher::publishWifiRssi() {
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", static_cast<int>(WiFi.RSSI()));
    String topic = buildTopic("wifi/rssi");
    publish(topic.c_str(), buf, false);
}

void MqttPublisher::publishNmeaStats() {
    if (!mDeviceInfo.nmeaServer) {
        return;
    }

    JsonDocument doc;
    doc["clients"] = mDeviceInfo.nmeaServer->getClientCount();
    doc["max"] = mDeviceInfo.nmeaServer->getMaxClients();
    doc["drops"] = static_cast<unsigned int>(mDeviceInfo.nmeaServer->getDropCount());
    String json;
    serializeJson(doc, json);
    String topic = buildTopic("server/nmea");
    publish(topic.c_str(), json.c_str(), false);
}

void MqttPublisher::publishSystemHealth() {
    JsonDocument doc;
    doc["heap_free"] = static_cast<unsigned int>(esp_get_free_heap_size());
    doc["uptime_s"] = static_cast<unsigned long>(millis() / 1000);
    String json;
    serializeJson(doc, json);
    String topic = buildTopic("system/health");
    publish(topic.c_str(), json.c_str(), false);
}

// ---------------------------------------------------------------------------
// FreeRTOS task
// ---------------------------------------------------------------------------

void MqttPublisher::publisherTask(void *pvParameters) {
    auto *self = static_cast<MqttPublisher *>(pvParameters);
    self->taskLoop();
    vTaskDelete(nullptr);
}

void MqttPublisher::taskLoop() {
    ESP_LOGI(TAG, "Publisher task started");
    unsigned long lastDisconnectLog = 0;
    while (true) {
        loopClient();
        if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100))) {
            if (mGpsHub) {
                GPSData data = mGpsHub->getLatestData();
                publishParsed(data);
                publishLastFix(data);
            }
        }

        // Periodic telemetry (non-blocking — only when connected)
        if (isConnected()) {
            unsigned long now = millis();
            if (now - mLastRssiPublish > 30000) {
                publishWifiRssi();
                mLastRssiPublish = now;
            }
            if (now - mLastNmeaPublish > 10000) {
                publishNmeaStats();
                mLastNmeaPublish = now;
            }
            if (now - mLastHealthPublish > 60000) {
                publishSystemHealth();
                mLastHealthPublish = now;
            }
            // SLAAC assigns the global address after the connect
            if (WiFi.globalIPv6() != mPublishedIpv6) {
                publishNetworkInfo();
            }
            // The first connect usually comes before the clock is set
            if (!mBootInfoPublished && isClockSet()) {
                publishBootInfo();
            }
        }

        // Auto-reconnect with backoff
        if (!isConnected() && !mBroker.isEmpty()) {
            unsigned long now = millis();
            if (now - mLastReconnectAttempt > RECONNECT_INTERVAL_MS) {
                ESP_LOGI(TAG, "Attempting MQTT reconnect to %s:%d...", mBroker.c_str(), mPort);
                if (attemptConnect()) {
                    ESP_LOGI(TAG, "MQTT reconnected to %s:%d", mBroker.c_str(), mPort);
                    onMqttConnected();
                }
                mLastReconnectAttempt = now;
            }
            // Throttled disconnect log — once per 30s while not connected
            if (now - lastDisconnectLog > 30000) {
                ESP_LOGW(TAG, "MQTT disconnected");
                lastDisconnectLog = now;
            }
        } else if (isConnected()) {
            lastDisconnectLog = 0;
        }
    }
}

bool MqttPublisher::attemptConnect() {
    if (!mMqttClient) {
        return false;
    }
    if (!mBrokerUser.isEmpty()) {
        return mMqttClient->connect(mClientId.c_str(), mBrokerUser.c_str(), mBrokerPass.c_str(),
                                    mLwtTopic.c_str(), 0, true, "offline");
    }
    return mMqttClient->connect(mClientId.c_str(),
                                mLwtTopic.c_str(), 0, true, "offline");
}

// ---------------------------------------------------------------------------
// JSON serialization
// ---------------------------------------------------------------------------

String MqttPublisher::serializeGpsData(const GPSData &data) const {
    JsonDocument doc;

    // Fix type
    const char *fixStr = "NONE";
    switch (data.FixType) {
        case GPSData::GpsFixType::D2:
            fixStr = "2D";
            break;
        case GPSData::GpsFixType::D3:
            fixStr = "3D";
            break;
        case GPSData::GpsFixType::NONE:
        default:
            break;
    }
    doc["fix"] = fixStr;

    // Coordinates (6 decimals via the default ArduinoJson double serialization)
    doc["lat"] = data.Latitude;
    doc["lon"] = data.Longitude;
    doc["alt"] = data.Altitude;
    doc["sats"] = data.Satellites;
    doc["hdop"] = data.Hdop;
    doc["pdop"] = data.Pdop;
    doc["vdop"] = data.Vdop;
    doc["speed"] = data.SpeedKmh;
    doc["course"] = data.CourseDeg;

    // ISO 8601 UTC timestamp
    char timeBuf[32];
    snprintf(timeBuf, sizeof(timeBuf), "%04u-%02u-%02uT%02u:%02u:%02uZ",
             data.Year, data.Month, data.Day,
             data.Hour, data.Minute, data.Second);
    doc["time"] = timeBuf;

    String result;
    serializeJson(doc, result);
    return result;
}

String MqttPublisher::serializeLastFix(double latitude, double longitude, double altitude, const char *time) const {
    JsonDocument doc;
    doc["lat"] = latitude;
    doc["lon"] = longitude;
    doc["alt"] = altitude;
    doc["time"] = time;

    String result;
    serializeJson(doc, result);
    return result;
}

// ---------------------------------------------------------------------------
// Last-known position (retained)
// ---------------------------------------------------------------------------

void MqttPublisher::publishLastFix(const GPSData &data) {
    if (!data.Valid || data.FixType == GPSData::GpsFixType::NONE) {
        return; // Invalid data must never overwrite the retained last-known position
    }

    char timeBuf[32];
    snprintf(timeBuf, sizeof(timeBuf), "%04u-%02u-%02uT%02u:%02u:%02uZ",
             data.Year, data.Month, data.Day, data.Hour, data.Minute, data.Second);
    publishLastFixPosition(data.Latitude, data.Longitude, data.Altitude, timeBuf);
}

void MqttPublisher::publishStoredLastFix() {
    if (mGpsHub) {
        const GPSData data = mGpsHub->getLatestData();
        if (data.Valid && data.FixType != GPSData::GpsFixType::NONE) {
            publishLastFix(data);
            return;
        }
    }

    if (!mDeviceInfo.lastFixStore) {
        return;
    }

    const LastFix stored = mDeviceInfo.lastFixStore->get();
    if (!stored.valid) {
        return;
    }

    const time_t timestamp = stored.timestamp;
    const struct tm *utc = gmtime(&timestamp);
    if (utc == nullptr) {
        return;
    }

    char timeBuf[32];
    if (strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%dT%H:%M:%SZ", utc) == 0) {
        return;
    }
    publishLastFixPosition(stored.latitude, stored.longitude, stored.altitude, timeBuf);
}

void MqttPublisher::publishLastFixPosition(double latitude, double longitude, double altitude, const char *time) {
    const String json = serializeLastFix(latitude, longitude, altitude, time);
    const String topic = buildTopic("gnss/last");
    publish(topic.c_str(), json.c_str(), true);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

String MqttPublisher::buildTopic(const char *suffix) const {
    String topic = mTopicBase;
    topic += "/";
    topic += suffix;
    return topic;
}

String MqttPublisher::buildHostname() const {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char suffix[7];
    snprintf(suffix, sizeof(suffix), "%02X%02X%02X", mac[3], mac[4], mac[5]);
    String lower = String(Version::Name);
    lower.toLowerCase();
    return lower + "-" + String(suffix);
}
