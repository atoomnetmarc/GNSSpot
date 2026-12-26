/**
 * @file MqttPublisher.h
 * @brief GNSSpot MQTT publisher — PubSubClient adapter
 *
 * Publishes GNSS data to an MQTT broker:
 *   - {prefix}/gnss      - parsed data as JSON (QoS 0)
 *   - {prefix}/gnss/last - last position as JSON (retained)
 *   - {prefix}/status    — retained "online"/"offline" (LWT)
 *   - {prefix}/device/…  — 6 retained discovery topics (published on connect; boot until it includes the boot time)
 *   - {prefix}/wifi/rssi — periodic RSSI (30s)
 *   - {prefix}/server/nmea — periodic NMEA stats (10s)
 *   - {prefix}/system/health — periodic health (60s)
 *
 * Raw NMEA MQTT publishing is handled by NmeaMqttBridge — see lib/NmeaMqttBridge/.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ILastFixStore.h"
#include "IMqttPublisher.h"
#include "Version.h"
#include <Arduino.h>
#include <GpsData.h>
#include <GpsDataHub.h>
#include <PubSubClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

class NmeaServer; // forward decl

/**
 * @brief Device metadata passed to MqttPublisher::begin() for discovery topics
 */
struct DeviceInfo {
    String hostname;
    const char *fwVersion = Version::Number;
    const char *fwBuildDate = Version::BuildDate;
    bool nmeaTcpEnabled = true;
    bool nmeaMdnsEnabled = true;
    bool nmeaMqttEnabled = true;
    NmeaServer *nmeaServer = nullptr;
    ILastFixStore *lastFixStore = nullptr;
};

/**
 * @brief MQTT publisher adapter — FreeRTOS task + GPSDataHub subscription + PubSubClient wrapper
 *
 * Dependency injection: main.cpp owns the PubSubClient.
 * MqttPublisher is the sole adapter of IMqttPublisher — all MQTT publishing goes through
 * the IMqttPublisher::publish() seam. Raw NMEA forwarding lives in NmeaMqttBridge.
 */
class MqttPublisher : public IMqttPublisher {
public:
    /// Store references, create FreeRTOS task, subscribe to GPSDataHub.
    /// Call once in setup(). The PubSubClient does not have to be connected yet.
    /// @param deviceInfo Optional device metadata for discovery topics (defaults to Version::Name/Number)
    void begin(PubSubClient &mqttClient, const String &topicBase, GPSDataHub &gpsHub,
               const DeviceInfo &deviceInfo = {});

    /// Connect to MQTT broker — stores credentials for auto-reconnect.
    /// Generates client ID, sets LWT, calls onMqttConnected() on success.
    /// Returns true on successful MQTT CONNECT.
    bool connect(const String &broker, uint16_t port, const String &user = "", const String &pass = "");

    /// Publish retained "online" status + discovery topics; call after a successful MQTT connect
    void onMqttConnected();

    // --- IMqttPublisher interface ---
    bool publish(const char *topic, const char *payload, bool retained = false) override;
    String getTopicBase() const override;

    // --- Topic-specific publishing ---
    void publishParsed(const GPSData &data);
    void publishStatus(const char *status); // "online" | "offline"

    // --- Configuration ---
    void setTopicBase(const String &topicBase);

    // --- Thread-safe client access (for main loop integration) ---
    bool loopClient();

    // --- Status queries ---
    bool isConnected() const;

    /// Publish (or re-publish) the retained device/network topic.
    /// Called from publishDeviceInfo() on each MQTT connect, and when the global IPv6 address changes.
    void publishNetworkInfo();

private:
    PubSubClient *mMqttClient = nullptr;
    String mTopicBase;
    GPSDataHub *mGpsHub = nullptr;
    TaskHandle_t mTaskHandle = nullptr;
    SemaphoreHandle_t mMutex = nullptr;

    // Device info
    DeviceInfo mDeviceInfo;

    // Reconnect state
    String mBroker;
    uint16_t mPort = 1883;
    String mBrokerUser;
    String mBrokerPass;
    String mClientId;
    String mLwtTopic;
    unsigned long mLastReconnectAttempt = 0;
    static constexpr unsigned long RECONNECT_INTERVAL_MS = 10000;

    // Holds the largest packet: device/network with the longest topic base, hostname and SSID
    static constexpr uint16_t MQTT_BUFFER_SIZE = 512;

    // Periodic publish timers
    unsigned long mLastRssiPublish = 0;
    unsigned long mLastNmeaPublish = 0;
    unsigned long mLastHealthPublish = 0;
    IPAddress mPublishedIpv6;
    bool mBootInfoPublished = false; // Published with the boot time

    // FreeRTOS task - waits for GPSDataHub notifications
    static void publisherTask(void *pvParameters);
    void taskLoop();

    // Raw MQTT connect without side effects — used by connect() and reconnect
    bool attemptConnect();

    // Discovery topics (retained - published on each connect) and periodic telemetry
    void publishDeviceInfo();
    void publishBootInfo();
    void publishWifiRssi();
    void publishNmeaStats();
    void publishSystemHealth();

    // Last-known position (retained — refreshed on every valid GNSS update)
    void publishLastFix(const GPSData &data);
    void publishStoredLastFix();
    void publishLastFixPosition(double latitude, double longitude, double altitude, const char *time);

    // JSON serialization
    String serializeGpsData(const GPSData &data) const;
    String serializeLastFix(double latitude, double longitude, double altitude, const char *time) const;

    // Topic builder
    String buildTopic(const char *suffix) const;
    String getStatusTopic() const;

    // Hostname fallback
    String buildHostname() const;
};
