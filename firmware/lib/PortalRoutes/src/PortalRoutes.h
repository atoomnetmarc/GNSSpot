/**
 * @file PortalRoutes.h
 * @brief GNSSpot routes and status fields for DevicePortal
 *
 * DevicePortal serves the UI shell, WiFi, hostname, time, login and OTA.
 * PortalRoutes adds the GNSS data with the live or remembered position to the
 * status, the GNSSpot settings (MQTT, NMEA, AP password), the TFT screenshot,
 * the volatile dox-free and AP screen toggles, the BIOS boot
 * animation, reboot and factory reset. Write routes require an unlocked
 * portal session. The settings read route omits the MQTT password.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <DevicePortal.h>

class AppConfig;
class BiosBoot;
class GPSDataHub;
class ILastFixStore;
class StatusCollector;
class TftDisplay;

class PortalRoutes {
public:
    /// Register the status provider and the app routes; call before DevicePortal::begin()
    void begin(portal::DevicePortal &portal, AppConfig &config, TftDisplay &display,
               StatusCollector &statusCollector, BiosBoot &biosBoot, GPSDataHub &gps,
               ILastFixStore &lastFix);

private:
    portal::DevicePortal *mPortal = nullptr;
    AppConfig *mConfig = nullptr;
    TftDisplay *mDisplay = nullptr;
    StatusCollector *mStatusCollector = nullptr;
    BiosBoot *mBiosBoot = nullptr;
    GPSDataHub *mGps = nullptr;
    ILastFixStore *mLastFix = nullptr;

    void registerRoutes(AsyncWebServer &server);
    void buildStatus(char *out, size_t outSize) const;
    bool unlocked(AsyncWebServerRequest *request) const;
    void handleGetSettings(AsyncWebServerRequest *request) const;
    void handlePostSettings(AsyncWebServerRequest *request);
    void handleScreenshot(AsyncWebServerRequest *request);
};
