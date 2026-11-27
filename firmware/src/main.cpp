/**
 * @file main.cpp
 * @brief Application entry point — DI-wiring for all modules
 *
 * Initializes the custom config stack (AppConfig, WiFiManager, WebServer),
 * GPS subsystem, and connects all modules via dependency injection.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include <Arduino.h>
#include <WiFi.h>
#include <esp_log.h>
#include <esp_sntp.h>
#include <time.h>

#include "Version.h"

// Custom Config Stack
#include "AppConfig.h"
#include "WebServer.h"
#include "WiFiManager.h"

// Eigen modules
#include "BiosBoot.h"
#include "GpsDataHub.h"
#include "GpsParser.h"
#include "LastFixStore.h"
#include "MqttPublisher.h"
#include "NmeaDispatcher.h"
#include "NmeaMqttBridge.h"
#include "NmeaRingBuffer.h"
#include "NmeaServer.h"
#include "StatusCollector.h"
#include "TftDisplay.h"
#include "TftStatus.h"

static const char *TAG = "main";

// NTP sync — once per 24h, keeps the system clock available when GPS has no fix
static constexpr unsigned long NTP_SYNC_INTERVAL_MS = 24UL * 3600UL * 1000UL;
static unsigned long lastNtpSyncMs = 0;
static bool ntpSynced = false;
static bool ntpEverSynced = false;

static void syncNtpIfNeeded() {
    unsigned long now = millis();

    // Wait for SNTP to complete
    if (!ntpSynced) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            ntpSynced = true;
            ntpEverSynced = true;
            lastNtpSyncMs = now;
            time_t t = time(nullptr);
            struct tm *utc = gmtime(&t);
            ESP_LOGI(TAG, "NTP synced — system time: %04d-%02d-%02dT%02d:%02d:%02dZ",
                     utc->tm_year + 1900, utc->tm_mon + 1, utc->tm_mday,
                     utc->tm_hour, utc->tm_min, utc->tm_sec);
        }
        return;
    }

    // Periodic NTP re-sync every 24h
    if (now - lastNtpSyncMs >= NTP_SYNC_INTERVAL_MS) {
        ESP_LOGI(TAG, "Scheduling NTP re-sync...");
        sntp_restart();
        ntpSynced = false;
        lastNtpSyncMs = now;
    }
}

// --- Custom Config Stack ---
static AppConfig appConfig;
static WiFiManager wifiManager;
static WebServer webServer;

// --- GPS ---
static GPSDataHub gpsHub;
static NmeaRingBuffer nmeaRingbuffer;
// --- TFT ---
static TftDisplay display;
static BiosBoot biosBoot;

// --- NMEA ---
static NmeaDispatcher nmeaDispatcher;
static NmeaServer nmeaServer;

// --- MQTT ---
static WiFiClient mqttWiFiClient;
static PubSubClient mqttClient(mqttWiFiClient);
static MqttPublisher mqttPub;
static NmeaMqttBridge nmeaMqttBridge(mqttPub);

// --- Remembered fix cache ---
static LastFixStore lastFixStore;

// --- StatusCollector (M5 — gathers data from five sources for TftStatus) ---
static StatusCollector statusCollector(gpsHub, wifiManager, nmeaServer, mqttPub);

// --- TftStatus (M2 — live data, owns FreeRTOS refresh task) ---
static TftStatus statusScreen(display, statusCollector);

// --- Setup ---
void setup() {
    Serial.begin(115200);
    esp_log_level_set("*", ESP_LOG_VERBOSE);
    ESP_LOGI(TAG, "%s starting...", Version::Name);

    // 1. Config laden (genereert OTA/AP password bij eerste boot)
    appConfig.begin();
    appConfig.loadAll();

    lastFixStore.begin();
    statusCollector.begin(lastFixStore);

    // 2. Display
    if (!display.begin()) {
        ESP_LOGE(TAG, "Display init failed");
    }
    display.setBacklight(128);

    // 2b. BIOS boot animation — non-blocking, runs while everything else inits
    biosBoot.begin(display);
    biosBoot.onDone([&]() {
        statusScreen.renderLayout();
    });

    // 3. WiFi — begin() initialiseert poll-based state machine
    wifiManager.begin(appConfig, Version::Name);

    // Start WiFi — connect of AP
    const String ssid = appConfig.getWiFiSsid();
    if (!ssid.isEmpty()) {
        wifiManager.connect(ssid, appConfig.getWiFiPassword());
    } else {
        ESP_LOGI(TAG, "No stored SSID — starting AP mode");
        wifiManager.startAP();
    }

    // 4. GPS
    gpsHub.begin();
    nmeaRingbuffer.begin();
    assert(nmeaRingbuffer.isCreated());

    static GPSParser::GpsTaskParams gpsParams(&gpsHub, &nmeaRingbuffer);
    BaseType_t gpsRet = xTaskCreate(GPSParser::gpsTask, "gps", 4096, &gpsParams, 1, nullptr);
    if (gpsRet != pdPASS) {
        ESP_LOGE(TAG, "GPS task creation failed");
    } else {
        ESP_LOGI(TAG, "GPS task started");
    }

    // 5. NmeaDispatcher — registreer subscribers
    nmeaDispatcher.begin(nmeaRingbuffer);
    nmeaDispatcher.subscribe([&](const char *sentence) {
        nmeaServer.onNmeaSentence(sentence);
    });
    nmeaDispatcher.subscribe([&](const char *sentence) {
        nmeaMqttBridge.onNmeaSentence(sentence);
    });

    // 6. NmeaServer — initializes mutex + unique mDNS hostname (needed for MQTT DeviceInfo)
    nmeaServer.begin(Version::Name);

    // 7. MqttPublisher — begin() creeert FreeRTOS task + GPSDataHub subscription
    {
        DeviceInfo deviceInfo;
        deviceInfo.hostname = nmeaServer.getHostname();
        deviceInfo.fwVersion = Version::Number;
        deviceInfo.fwBuildDate = Version::BuildDate;
        deviceInfo.nmeaTcpEnabled = appConfig.getNmeaTcpEnabled();
        deviceInfo.nmeaMdnsEnabled = appConfig.getNmeaMdnsEnabled();
        deviceInfo.nmeaMqttEnabled = appConfig.getNmeaMqttEnabled();
        deviceInfo.nmeaServer = &nmeaServer;
        deviceInfo.lastFixStore = &lastFixStore;
        mqttPub.begin(mqttClient, appConfig.getMqttTopicBase(), gpsHub, deviceInfo);
    }

    // 8. WiFi callbacks — start/stop NMEA dispatcher + server, MQTT connect
    wifiManager.onConnected([&]() {
        // Start NTP sync for the system clock
        configTzTime("UTC", "pool.ntp.org", "time.nist.gov");
        ESP_LOGI(TAG, "NTP sync started");

        // NMEA TCP server + mDNS
        nmeaServer.setTcpEnabled(appConfig.getNmeaTcpEnabled());
        nmeaServer.setMdnsEnabled(appConfig.getNmeaMdnsEnabled());
        nmeaDispatcher.start();
        nmeaServer.start();

        // MQTT broker connect — MqttPublisher stores credentials for auto-reconnect
        const String broker = appConfig.getMqttBroker();
        if (!broker.isEmpty()) {
            if (mqttPub.connect(broker, appConfig.getMqttPort(),
                                appConfig.getMqttUser(), appConfig.getMqttPassword())) {
                nmeaMqttBridge.setEnabled(appConfig.getNmeaMqttEnabled());
            }
        }
    });
    wifiManager.onDisconnected([&]() {
        nmeaServer.stop();
        nmeaDispatcher.stop();
        // MQTT: MqttPublisher taskLoop() handles auto-reconnect when WiFi returns
    });

    // 8. WebServer + OTA + TFT screenshot + dox-free toggle (async, fire-and-forget)
    webServer.begin(appConfig, wifiManager, &mqttPub, &display, &statusCollector, &biosBoot);

    // 9. TftStatus (M2) deferred — starts after BIOS boot animation finishes
    //    See loop() for deferred begin()
    ESP_LOGI(TAG, "Setup complete (TftStatus deferred)");
}

void loop() {
    wifiManager.update(); // WiFi state machine + callbacks
    syncNtpIfNeeded();
    statusCollector.setNtpSynced(ntpEverSynced);

    // Deferred TftStatus start — once BIOS boot animation completes
    static bool statusStarted = false;
    if (!statusStarted && biosBoot.isDone()) {
        statusScreen.begin();
        statusStarted = true;
    }

    // PubSubClient::loop() is now handled by MqttPublisher task (thread-safe)
}
