/**
 * @file WebServer.cpp
 * @brief Configuration Web UI + REST API + Firmware Update + TFT Screenshot — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "WebServer.h"
#include "AppConfig.h"
#include "BiosBoot.h"
#include "MqttPublisher.h"
#include "StatusCollector.h"
#include "TftDisplay.h"
#include "Version.h"
#include "WebContent.h"
#include "WiFiManager.h"
#include <Update.h>
#include <esp_log.h>
#include <esp_timer.h>

static const char *TAG = "WebServer";

// TFT screenshot constants — ILI9341 is 320×240, read 16 rows per strip
static constexpr uint16_t SCREENSHOT_W = 320;
static constexpr uint16_t SCREENSHOT_H = 240;
static constexpr uint16_t STRIP_H = 16;
static constexpr uint16_t STRIP_SIZE = SCREENSHOT_W * STRIP_H * 2; // RGB565 = 2 bytes/px

void WebServer::begin(AppConfig &config, WiFiManager &wifi, MqttPublisher *mqttPub,
                       TftDisplay *display, StatusCollector *statusCollector,
                       BiosBoot *biosBoot, uint16_t port) {
    mConfig = &config;
    mWiFi = &wifi;
    mMqttPub = mqttPub;
    mDisplay = display;
    mStatusCollector = statusCollector;
    mBiosBoot = biosBoot;

    mServer = new AsyncWebServer(port);

    setupRoutes();

    mServer->begin();
    ESP_LOGI(TAG, "Server started on port %u", port);
}

void WebServer::setupRoutes() {
    // Web UI
    mServer->on("/", HTTP_GET, [this](AsyncWebServerRequest *request) {
        handleRoot(request);
    });

    mServer->on("/style.css", HTTP_GET, [this](AsyncWebServerRequest *request) {
        serveGzipContent(request, WEBUI_CSS, WEBUI_CSS_LEN, "text/css");
    });

    mServer->on("/app.js", HTTP_GET, [this](AsyncWebServerRequest *request) {
        serveGzipContent(request, WEBUI_JS, WEBUI_JS_LEN, "application/javascript");
    });

    // API endpoints
    mServer->on("/api/config", HTTP_GET, [this](AsyncWebServerRequest *request) {
        handleApiConfig(request);
    });

    // TFT screenshot — raw RGB565 binary stream for client-side PNG conversion
    mServer->on("/api/screenshot", HTTP_GET, [this](AsyncWebServerRequest *request) {
        handleApiScreenshot(request);
    });

    // Doxing-free mode toggle (volatile, not persisted)
    mServer->on("/api/doxfree", HTTP_GET, [this](AsyncWebServerRequest *request) {
        String json = "{\"enabled\":";
        json += (mStatusCollector && mStatusCollector->getDoxFreeEnabled()) ? "true" : "false";
        json += "}";
        request->send(200, "application/json", json);
    });

    mServer->on("/api/doxfree", HTTP_POST, [this](AsyncWebServerRequest *request) {
        // Request handler: send deferred response from body handler
        String resp = "{\"enabled\":";
        resp += mDoxFreeEnabled ? "true" : "false";
        resp += "}";
        request->send(200, "application/json", resp); }, nullptr, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t /*index*/, size_t /*total*/) {
        // Body handler: parse and apply, store result for request handler
        String body;
        body.reserve(len);
        for (size_t i = 0; i < len; i++) {
            body += static_cast<char>(data[i]);
        }
        bool enabled = body.indexOf("true") > 0;
        if (mStatusCollector) {
            mStatusCollector->setDoxFreeEnabled(enabled);
        }
        mDoxFreeEnabled = enabled; });

    // AP screen override (volatile, not persisted)
    mServer->on("/api/ap-screen", HTTP_GET, [this](AsyncWebServerRequest *request) {
        String json = "{\"enabled\":";
        json += (mStatusCollector && mStatusCollector->getShowAPScreen()) ? "true" : "false";
        json += "}";
        request->send(200, "application/json", json);
    });

    mServer->on("/api/ap-screen", HTTP_POST, [this](AsyncWebServerRequest *request) {
        String resp = "{\"enabled\":";
        resp += mShowAPScreen ? "true" : "false";
        resp += "}";
        request->send(200, "application/json", resp); }, nullptr, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t /*index*/, size_t /*total*/) {
        String body;
        body.reserve(len);
        for (size_t i = 0; i < len; i++) {
            body += static_cast<char>(data[i]);
        }
        bool enabled = body.indexOf("true") > 0;
        if (mStatusCollector) {
            mStatusCollector->setShowAPScreen(enabled);
        }
        mShowAPScreen = enabled; });

    mServer->on("/api/config", HTTP_POST, [this](AsyncWebServerRequest *request) {
        // Request handler: send deferred response after body handler ran
        if (mConfigSaveSuccess) {
            String newConfig = mConfig->toJson();
            request->send(200, "application/json", newConfig);
        } else {
            request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        } }, nullptr, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t /*index*/, size_t /*total*/) {
        // Body handler: parse and apply config, store result for request handler
        (void)request; // request->send() must NOT be called here
        String body;
        body.reserve(len);
        for (size_t i = 0; i < len; i++) {
            body += static_cast<char>(data[i]);
        }
        mConfigSaveSuccess = mConfig->fromJson(body);
        if (mConfigSaveSuccess) {
            ESP_LOGI(TAG, "Config saved via API");
            // WiFi/MQTT changes are persisted to NVS and take effect after reboot.
            // Do NOT call WiFi.connect() or MQTT operations here — the body
            // handler runs in the async TCP task context and touching lwIP state
            // while the HTTP response is still being flushed causes crashes.
        } });

    mServer->on("/api/status", HTTP_GET, [this](AsyncWebServerRequest *request) {
        handleApiStatus(request);
    });

    mServer->on("/api/reboot", HTTP_POST, [this](AsyncWebServerRequest *request) {
        handleApiReboot(request);
    });

    // BIOS boot animation trigger
    mServer->on("/api/biosboot", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (mBiosBoot && mDisplay) {
            mBiosBoot->begin(*mDisplay);
            request->send(200, "application/json", "{\"ok\":true}");
        } else {
            request->send(503, "application/json", "{\"ok\":false}");
        }
    });

    mServer->on("/api/reset", HTTP_POST, [this](AsyncWebServerRequest *request) {
        handleApiReset(request);
    });

    // Firmware update (POST raw binary — body handler streams chunks to Update)
    mServer->on("/api/ota", HTTP_POST, [this](AsyncWebServerRequest *request) {
            // Request handler: called after all body chunks are processed
            if (Update.hasError()) {
                ESP_LOGE(TAG, "Firmware update failed: %s", Update.errorString());
                request->send(500, "text/plain", "Firmware update failed");
            } else {
                ESP_LOGI(TAG, "Firmware update complete: %u bytes, rebooting in 2s...", static_cast<unsigned>(Update.progress()));
                request->send(200, "text/plain", "Firmware upload success, rebooting...");
                // Schedule restart via timer — lets async TCP stack flush the response first
                esp_timer_create_args_t timerArgs = {};
                timerArgs.callback = [](void *) { esp_restart(); };
                timerArgs.dispatch_method = ESP_TIMER_TASK;
                timerArgs.name = "fw_reboot";
                esp_timer_handle_t rebootTimer;
                esp_timer_create(&timerArgs, &rebootTimer);
                esp_timer_start_once(rebootTimer, 2000000); // 2s in µs
            } }, nullptr, [this](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) { handleFirmwareBody(request, data, len, index, total); });

    // 404
    mServer->onNotFound([this](AsyncWebServerRequest *request) {
        handleNotFound(request);
    });
}

void WebServer::handleRoot(AsyncWebServerRequest *request) {
    serveGzipContent(request, WEBUI_HTML, WEBUI_HTML_LEN, "text/html");
}

void WebServer::handleNotFound(AsyncWebServerRequest *request) {
    ESP_LOGW(TAG, "404 not found: %s", request->url().c_str());
    request->send(404, "text/plain", "Not found");
}

void WebServer::handleApiConfig(AsyncWebServerRequest *request) {
    String json = mConfig->toJson();
    request->send(200, "application/json", json);
}

void WebServer::handleApiStatus(AsyncWebServerRequest *request) {
    // Build status JSON manually (small, no ArduinoJson needed)
    String json = "{";
    json += "\"version\":\"" + String(Version::FullLabel) + "\",";
    json += "\"wifi_state\":" + String(static_cast<int>(mWiFi->getState())) + ",";
    json += "\"wifi_ssid\":\"" + mWiFi->getSSID() + "\",";
    json += "\"ip\":\"" + mWiFi->getLocalIP() + "\",";
    json += "\"rssi\":" + String(mWiFi->getRSSI()) + ",";
    json += "\"ap_mode\":" + String(mWiFi->isAPMode() ? "true" : "false") + ",";
    json += "\"ap_ssid\":\"" + mWiFi->getAPSSID() + "\",";
    json += "\"uptime_ms\":" + String(millis());
    json += "}";
    request->send(200, "application/json", json);
}

void WebServer::handleApiReboot(AsyncWebServerRequest *request) {
    ESP_LOGI(TAG, "Reboot requested");
    request->send(200, "text/plain", "Rebooting...");
    delay(500);
    ESP.restart();
}

void WebServer::handleApiReset(AsyncWebServerRequest *request) {
    ESP_LOGI(TAG, "Factory reset requested");
    mConfig->resetAll();
    request->send(200, "text/plain", "Reset complete — rebooting...");
    delay(500);
    ESP.restart();
}

void WebServer::handleFirmwareBody(AsyncWebServerRequest * /*request*/,
                                   uint8_t *data, size_t len, size_t index, size_t total) {
    if (index == 0) {
        // First chunk — begin update
        ESP_LOGI(TAG, "Firmware update started: %u bytes", total);
        if (!Update.begin(total, U_FLASH)) {
            ESP_LOGE(TAG, "Update.begin() failed: %s", Update.errorString());
            return;
        }
    }

    // Write chunk
    if (len > 0) {
        size_t written = Update.write(data, len);
        if (written != len) {
            ESP_LOGE(TAG, "Update.write() failed: wrote %u/%u at offset %u", written, len, index);
            return;
        }
    }

    // Last chunk — commit OTA data so bootloader switches to new partition
    if (index + len >= total) {
        if (!Update.end()) {
            ESP_LOGE(TAG, "Update.end() failed: %s", Update.errorString());
        } else {
            ESP_LOGI(TAG, "OTA committed successfully");
        }
    }
}

void WebServer::handleApiScreenshot(AsyncWebServerRequest *request) {
    if (!mDisplay) {
        request->send(503, "text/plain", "Screenshot not available — display not configured");
        return;
    }

    // Acquire SPI bus lock — blocking, up to 3s wait for TftStatus to finish
    if (!mDisplay->lock(3000)) {
        ESP_LOGW(TAG, "Screenshot: SPI bus lock timeout");
        request->send(503, "text/plain", "SPI bus busy — try again");
        return;
    }

    TFT_eSPI &tft = mDisplay->getTFT();

    // Allocate strip buffer: 320 × 16 pixels × 2 bytes (RGB565) = 10,240 bytes
    // Use shared_ptr — std::function requires copy-constructible callable
    auto stripBuf = std::make_shared<std::vector<uint16_t>>(SCREENSHOT_W * STRIP_H);
    if (!stripBuf || stripBuf->empty()) {
        ESP_LOGE(TAG, "Screenshot: failed to allocate strip buffer (%u bytes)",
                 STRIP_SIZE);
        mDisplay->unlock();
        request->send(500, "text/plain", "Memory allocation failed");
        return;
    }

    // Build chunked response — raw RGB565 binary, 320×240 pixels
    // State machine handles partial writes: maxLen may be smaller than strip
    AsyncWebServerResponse *response = request->beginChunkedResponse(
        "application/octet-stream",
        [this, tftPtr = &tft, buf = stripBuf,
         stripIndex = 0, byteOff = size_t{0}](uint8_t *chunk, size_t maxLen,
                                              size_t filled) mutable -> size_t {
            (void)filled;

            if (stripIndex >= SCREENSHOT_H / STRIP_H) {
                mDisplay->unlock(); // All data sent, release SPI bus
                return 0;
            }

            // Read next strip if at start of one
            if (byteOff == 0) {
                uint16_t y = stripIndex * STRIP_H;
                tftPtr->readRect(0, y, SCREENSHOT_W, STRIP_H, buf->data());
            }

            // Copy up to maxLen bytes from current strip offset
            // byteOff is byte offset; cast to uint8_t* for correct pointer
            // arithmetic (buf->data() is uint16_t*)
            size_t remain = STRIP_SIZE - byteOff;
            size_t bytesToCopy = (maxLen < remain) ? maxLen : remain;
            memcpy(chunk,
                   reinterpret_cast<const uint8_t *>(buf->data()) + byteOff,
                   bytesToCopy);
            byteOff += bytesToCopy;

            // Advance to next strip when current one is exhausted
            if (byteOff >= STRIP_SIZE) {
                byteOff = 0;
                stripIndex++;
            }

            return bytesToCopy;
        });

    response->addHeader("X-Screenshot-Width", String(SCREENSHOT_W));
    response->addHeader("X-Screenshot-Height", String(SCREENSHOT_H));
    response->addHeader("X-Screenshot-Format", "RGB565");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);

    ESP_LOGI(TAG, "Screenshot stream started (%ux%u, %u strips × %u bytes)",
             SCREENSHOT_W, SCREENSHOT_H, SCREENSHOT_H / STRIP_H, STRIP_SIZE);
}

void WebServer::serveGzipContent(AsyncWebServerRequest *request,
                                 const uint8_t *content, size_t length,
                                 const char *contentType) {
    AsyncWebServerResponse *response = request->beginResponse(200, contentType, content, length);
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);
}
