/**
 * @file WebServer.h
 * @brief Configuration Web UI + REST API — serves HTML, handles config, firmware update, TFT screenshot
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <functional>

class AppConfig;
class BiosBoot;
class WiFiManager;
class MqttPublisher;
class StatusCollector;
class TftDisplay;

/**
 * @brief Async web server for configuration UI and API
 *
 * Serves gzipped HTML/CSS/JS from PROGMEM (WebContent.h) and exposes
 * a REST API for settings management + firmware update upload.
 * Optionally provides /api/screenshot endpoint when TftDisplay is injected.
 */
class WebServer {
public:
    WebServer() = default;
    void begin(AppConfig &config, WiFiManager &wifi, MqttPublisher *mqttPub = nullptr,
               TftDisplay *display = nullptr, StatusCollector *statusCollector = nullptr,
               BiosBoot *biosBoot = nullptr, uint16_t port = 80);

    // Non-copyable
    WebServer(const WebServer &) = delete;
    WebServer &operator=(const WebServer &) = delete;

private:
    AsyncWebServer *mServer = nullptr;
    AppConfig *mConfig = nullptr;
    WiFiManager *mWiFi = nullptr;
    MqttPublisher *mMqttPub = nullptr;
    TftDisplay *mDisplay = nullptr;
    StatusCollector *mStatusCollector = nullptr;
    BiosBoot *mBiosBoot = nullptr;

    // Deferred response state for POST body handlers
    bool mConfigSaveSuccess = false;
    bool mDoxFreeEnabled = false;
    bool mShowAPScreen = false;

    void setupRoutes();
    void handleApiConfig(AsyncWebServerRequest *request);
    void handleApiConfigSave(AsyncWebServerRequest *request, uint8_t *data, size_t len);
    void handleApiStatus(AsyncWebServerRequest *request);
    void handleApiReboot(AsyncWebServerRequest *request);
    void handleApiReset(AsyncWebServerRequest *request);
    void handleApiScreenshot(AsyncWebServerRequest *request);
    void handleApiDoxFree(AsyncWebServerRequest *request, uint8_t *data, size_t len);
    void handleApiAPScreen(AsyncWebServerRequest *request, uint8_t *data, size_t len);
    void handleRoot(AsyncWebServerRequest *request);
    void handleNotFound(AsyncWebServerRequest *request);
    void handleFirmwareBody(AsyncWebServerRequest *request,
                            uint8_t *data, size_t len, size_t index, size_t total);

    void serveGzipContent(AsyncWebServerRequest *request,
                          const uint8_t *content, size_t length,
                          const char *contentType);
};
