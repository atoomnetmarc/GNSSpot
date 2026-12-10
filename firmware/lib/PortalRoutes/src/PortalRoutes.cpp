/**
 * @file PortalRoutes.cpp
 * @brief GNSSpot routes and status fields for DevicePortal — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "PortalRoutes.h"

#include "AppConfig.h"
#include "BiosBoot.h"
#include "GpsDataHub.h"
#include "ILastFixStore.h"
#include "LastFixPolicy.h"
#include "StatusCollector.h"
#include "TftDisplay.h"

#include <PortalJson.h>
#include <esp_log.h>

#include <cstdio>
#include <ctime>
#include <memory>
#include <vector>

static const char *TAG = "PortalRoutes";

// TFT screenshot constants — ILI9341 is 320×240, read 16 rows per strip
static constexpr uint16_t SCREENSHOT_W = 320;
static constexpr uint16_t SCREENSHOT_H = 240;
static constexpr uint16_t STRIP_H = 16;
static constexpr uint16_t STRIP_SIZE = SCREENSHOT_W * STRIP_H * 2; // RGB565 = 2 bytes/px

// AP password limits: WPA2 minimum and the AppConfig buffer size
static constexpr size_t AP_PASS_MIN_LEN = 8;
static constexpr size_t AP_PASS_MAX_LEN = 16;

static const char *JSON_OK = "{\"ok\":true}";
static const char *JSON_LOCKED = "{\"ok\":false,\"error\":\"locked\"}";

/// Return true when the form parameter is "true"
static bool paramTrue(AsyncWebServerRequest *request, const char *name) {
    return request->getParam(name, true)->value() == "true";
}

void PortalRoutes::begin(portal::DevicePortal &portal, AppConfig &config, TftDisplay &display,
                         StatusCollector &statusCollector, BiosBoot &biosBoot, GPSDataHub &gps,
                         ILastFixStore &lastFix) {
    mPortal = &portal;
    mConfig = &config;
    mDisplay = &display;
    mStatusCollector = &statusCollector;
    mBiosBoot = &biosBoot;
    mGps = &gps;
    mLastFix = &lastFix;

    portal.setStatusProvider([this](char *out, size_t outSize) { buildStatus(out, outSize); });
    portal.setExtraRouteRegistrar([this](AsyncWebServer &server) { registerRoutes(server); });
}

/// Write value as a JSON number, or null when it is not valid
static const char *jsonNumber(char *buf, size_t size, bool valid, double value, int decimals) {
    if (!valid) {
        return "null";
    }
    snprintf(buf, size, "%.*f", decimals, value);
    return buf;
}

void PortalRoutes::buildStatus(char *out, size_t outSize) const {
    const GPSData gps = mGps->getLatestData();
    const LastFix stored = mLastFix->get();
    const bool fix = gps.Valid && gps.FixType != GPSData::GpsFixType::NONE;
    const bool position = fix || stored.valid;
    const double alt = fix ? gps.Altitude : stored.altitude;

    char time[24] = "";
    if (gps.Valid && gps.Year > 0) {
        snprintf(time, sizeof(time), "%04u-%02u-%02u %02u:%02u:%02u", gps.Year, gps.Month, gps.Day,
                 gps.Hour, gps.Minute, gps.Second);
    }
    char age[12] = "";
    if (stored.valid) {
        LastFixPolicy::formatAge(LastFixPolicy::ageSeconds(stored, ::time(nullptr)), age, sizeof(age));
    }

    char altBuf[16], speedBuf[16], courseBuf[16], hdopBuf[16], vdopBuf[16], pdopBuf[16];
    snprintf(out, outSize,
             "\"doxFree\":%s,\"apScreen\":%s,\"fix\":%s,\"position\":%s,\"lat\":%.6f,\"lon\":%.6f,"
             "\"fixType\":\"%s\",\"sats\":%u,\"alt\":%s,\"speed\":%s,\"course\":%s,\"cardinal\":\"%s\","
             "\"hdop\":%s,\"hdopRating\":\"%s\",\"vdop\":%s,\"vdopRating\":\"%s\",\"pdop\":%s,"
             "\"pdopRating\":\"%s\",\"gpsTime\":\"%s\",\"fixAge\":\"%s\"",
             mStatusCollector->getDoxFreeEnabled() ? "true" : "false",
             mStatusCollector->getShowAPScreen() ? "true" : "false", fix ? "true" : "false",
             position ? "true" : "false", fix ? gps.Latitude : stored.latitude,
             fix ? gps.Longitude : stored.longitude, gps.Valid ? GPSData::getFixTypeName(gps.FixType) : "",
             gps.Satellites, jsonNumber(altBuf, sizeof(altBuf), position && alt > -999000.0, alt, 1),
             jsonNumber(speedBuf, sizeof(speedBuf), fix, gps.SpeedKmh, 1),
             jsonNumber(courseBuf, sizeof(courseBuf), fix, gps.CourseDeg, 1), fix ? gps.CourseCardinal : "",
             jsonNumber(hdopBuf, sizeof(hdopBuf), fix && gps.Hdop > 0.0F, gps.Hdop, 1),
             fix ? GPSData::getDopRating(gps.Hdop) : "",
             jsonNumber(vdopBuf, sizeof(vdopBuf), fix && gps.Vdop > 0.0F, gps.Vdop, 1),
             fix ? GPSData::getDopRating(gps.Vdop) : "",
             jsonNumber(pdopBuf, sizeof(pdopBuf), fix && gps.Pdop > 0.0F, gps.Pdop, 1),
             fix ? GPSData::getDopRating(gps.Pdop) : "", time, age);
}

bool PortalRoutes::unlocked(AsyncWebServerRequest *request) const {
    if (mPortal->isUnlocked(request)) {
        return true;
    }
    request->send(401, "application/json", JSON_LOCKED);
    return false;
}

void PortalRoutes::registerRoutes(AsyncWebServer &server) {
    server.on("/api/settings", HTTP_GET, [this](AsyncWebServerRequest *request) {
        handleGetSettings(request);
    });

    server.on("/api/settings", HTTP_POST, [this](AsyncWebServerRequest *request) {
        handlePostSettings(request);
    });

    // TFT screenshot — raw RGB565 binary stream for client-side PNG conversion
    server.on("/api/screenshot", HTTP_GET, [this](AsyncWebServerRequest *request) {
        handleScreenshot(request);
    });

    // Doxing-free mode toggle (volatile, not persisted)
    server.on("/api/doxfree", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!unlocked(request)) {
            return;
        }
        if (!request->hasParam("enabled", true)) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"missing enabled\"}");
            return;
        }
        mStatusCollector->setDoxFreeEnabled(paramTrue(request, "enabled"));
        request->send(200, "application/json", JSON_OK);
    });

    // AP screen override (volatile, not persisted)
    server.on("/api/ap-screen", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!unlocked(request)) {
            return;
        }
        if (!request->hasParam("enabled", true)) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"missing enabled\"}");
            return;
        }
        mStatusCollector->setShowAPScreen(paramTrue(request, "enabled"));
        request->send(200, "application/json", JSON_OK);
    });

    // BIOS boot animation trigger
    server.on("/api/biosboot", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!unlocked(request)) {
            return;
        }
        mBiosBoot->begin(*mDisplay);
        request->send(200, "application/json", JSON_OK);
    });

    // Restart once the response is sent
    server.on("/api/reboot", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!unlocked(request)) {
            return;
        }
        ESP_LOGI(TAG, "Reboot requested");
        request->onDisconnect([] { ESP.restart(); });
        request->send(200, "application/json", JSON_OK);
    });

    server.on("/api/reset", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!unlocked(request)) {
            return;
        }
        ESP_LOGI(TAG, "Factory reset requested");
        mConfig->resetAll();
        request->onDisconnect([] { ESP.restart(); });
        request->send(200, "application/json", JSON_OK);
    });
}

void PortalRoutes::handleGetSettings(AsyncWebServerRequest *request) const {
    char host[2 * 129 + 2];
    char user[2 * 65 + 2];
    char base[2 * 65 + 2];
    portal::escapeJson(mConfig->getMqttBroker().c_str(), host, sizeof(host));
    portal::escapeJson(mConfig->getMqttUser().c_str(), user, sizeof(user));
    portal::escapeJson(mConfig->getMqttTopicBase().c_str(), base, sizeof(base));

    char json[768];
    snprintf(json, sizeof(json),
             "{\"mqttHost\":%s,\"mqttPort\":%d,\"mqttUser\":%s,\"hasMqttPass\":%s,\"mqttBase\":%s,"
             "\"nmeaTcp\":%s,\"nmeaMdns\":%s,\"nmeaMqtt\":%s}",
             host, mConfig->getMqttPort(), user, mConfig->getMqttPassword().isEmpty() ? "false" : "true",
             base, mConfig->getNmeaTcpEnabled() ? "true" : "false",
             mConfig->getNmeaMdnsEnabled() ? "true" : "false",
             mConfig->getNmeaMqttEnabled() ? "true" : "false");
    request->send(200, "application/json", json);
}

void PortalRoutes::handlePostSettings(AsyncWebServerRequest *request) {
    if (!unlocked(request)) {
        return;
    }

    if (request->hasParam("mqttPort", true)) {
        const long port = request->getParam("mqttPort", true)->value().toInt();
        if (port < 1 || port > 65535) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"invalid port\"}");
            return;
        }
        mConfig->setMqttPort(static_cast<int>(port));
    }
    if (request->hasParam("apPass", true)) {
        const String &pass = request->getParam("apPass", true)->value();
        if (pass.length() < AP_PASS_MIN_LEN || pass.length() > AP_PASS_MAX_LEN) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"AP password needs 8-16 characters\"}");
            return;
        }
        mConfig->setApPassword(pass);
    }
    if (request->hasParam("mqttHost", true)) {
        mConfig->setMqttBroker(request->getParam("mqttHost", true)->value());
    }
    if (request->hasParam("mqttUser", true)) {
        mConfig->setMqttUser(request->getParam("mqttUser", true)->value());
    }
    if (request->hasParam("mqttPass", true)) {
        mConfig->setMqttPassword(request->getParam("mqttPass", true)->value());
    }
    if (request->hasParam("mqttBase", true)) {
        mConfig->setMqttTopicBase(request->getParam("mqttBase", true)->value());
    }
    if (request->hasParam("nmeaTcp", true)) {
        mConfig->setNmeaTcpEnabled(paramTrue(request, "nmeaTcp"));
    }
    if (request->hasParam("nmeaMdns", true)) {
        mConfig->setNmeaMdnsEnabled(paramTrue(request, "nmeaMdns"));
    }
    if (request->hasParam("nmeaMqtt", true)) {
        mConfig->setNmeaMqttEnabled(paramTrue(request, "nmeaMqtt"));
    }

    // MQTT/NMEA changes take effect after reboot
    ESP_LOGI(TAG, "Settings saved via API");
    request->send(200, "application/json", JSON_OK);
}

void PortalRoutes::handleScreenshot(AsyncWebServerRequest *request) {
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
        ESP_LOGE(TAG, "Screenshot: failed to allocate strip buffer (%u bytes)", STRIP_SIZE);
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
