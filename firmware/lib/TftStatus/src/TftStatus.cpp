/**
 * @file TftStatus.cpp
 * @brief Implementation of TftStatus — Award BIOS style CP437 status screen
 *
 * Polls StatusCollector every 1s via FreeRTOS task.
 * Renders a 40×15 character grid using a CP437 8x16 monospace font.
 * White labels, yellow values on TFT_BLUE background — classic Award BIOS look.
 * Title bar (project + version + UTC time) above double-line frame.
 *
 * M5: renderData() is a pure function of StatusData — receives a snapshot
 * collected by StatusCollector. Data fetching and rendering are separated.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "TftStatus.h"

#include "LastFixPolicy.h"
#include "StatusCollector.h"
#include "Version.h"
#include "font_cp437_8x16.h"

#include <esp_log.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "TftStatus";

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

TftStatus::TftStatus(TftDisplay &display, StatusCollector &collector)
    : Display(display), Collector(&collector) {
}

// ---------------------------------------------------------------------------
// FreeRTOS task
// ---------------------------------------------------------------------------

void TftStatus::begin() {
    if (RefreshTask) {
        return; // already started
    }

    renderLayout();
    StatusData data = Collector->collect();
    renderData(data); // initial data render

    BaseType_t ret = xTaskCreate(
        statusScreenTask,
        "tft",
        4096,
        this,
        1,
        &RefreshTask);

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create refresh task");
        RefreshTask = nullptr;
    } else {
        ESP_LOGI(TAG, "Refresh task started");
    }
}

void TftStatus::statusScreenTask(void *param) {
    auto *self = static_cast<TftStatus *>(param);
    self->refreshLoop();
}

void TftStatus::refreshLoop() {
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        if (!Display.tryLock()) {
            continue; // SPI bus busy (e.g. screenshot in progress), skip frame
        }

        StatusData data = Collector->collect();
        renderData(data);

        Display.unlock();
    }
}

// ---------------------------------------------------------------------------
// Public rendering
// ---------------------------------------------------------------------------

void TftStatus::renderLayout() {
    TFT_eSPI &tft = Display.getTFT();

    tft.fillScreen(TFT_BLUE);
    tft.setFreeFont(&font_cp437_8x16);

    // --- Row 0: title bar (outside frame) ---
    {
        char titleBuf[32];
        snprintf(titleBuf, sizeof(titleBuf), "%s %s", Version::Name, Version::Number);
        putString(2, ROW_TITLE, titleBuf, TFT_WHITE);
    }

    // --- Row 1: top border with T-down at panel split ---
    putChar(0, ROW_TOP_BORDER, DL_TOP_LEFT);
    drawHorizontalLine(ROW_TOP_BORDER, 1, COL_SPLIT - 1, DL_HORIZ);
    putChar(COL_SPLIT, ROW_TOP_BORDER, DL_T_DOWN);
    drawHorizontalLine(ROW_TOP_BORDER, COL_SPLIT + 1, COLS - 2, DL_HORIZ);
    putChar(COLS - 1, ROW_TOP_BORDER, DL_TOP_RIGHT);

    // --- Rows 2-5: left panel (cols 1-18), right panel (cols 20-38) ---
    for (int16_t row = ROW_GPS_BASE; row <= ROW_GPS_SPACER; row++) {
        putChar(0, row, DL_VERT);
        putChar(COL_SPLIT, row, SL_VERT);
        putChar(COLS - 1, row, DL_VERT);
    }

    // Left panel static labels
    putString(1, ROW_GPS_BASE, " Lat:");
    putString(1, ROW_GPS_BASE + 1, " Lon:");
    putString(1, ROW_GPS_BASE + 2, " Alt:");

    // --- Row 6: divider between GPS and network ---
    putChar(0, ROW_DIVIDER, DL_T_RIGHT);
    drawHorizontalLine(ROW_DIVIDER, 1, COL_SPLIT - 1, DL_HORIZ);
    putChar(COL_SPLIT, ROW_DIVIDER, DL_T_UP);
    drawHorizontalLine(ROW_DIVIDER, COL_SPLIT + 1, COLS - 2, DL_HORIZ);
    putChar(COLS - 1, ROW_DIVIDER, DL_T_LEFT);

    // --- Rows 7-13: network panel + bottom spacer ---
    for (int16_t row = ROW_NET_BASE; row <= ROW_BOTTOM_SPACER; row++) {
        putChar(0, row, DL_VERT);
        putChar(COLS - 1, row, DL_VERT);
    }

    // --- Row 14: bottom border ---
    putChar(0, ROW_BOTTOM_BORDER, DL_BOT_LEFT);
    drawHorizontalLine(ROW_BOTTOM_BORDER, 1, COLS - 2, DL_HORIZ);
    putChar(COLS - 1, ROW_BOTTOM_BORDER, DL_BOT_RIGHT);
}

void TftStatus::renderData(const StatusData &data) {
    // ── Create reusable row sprite (320×16 px ≈ 10 KB) ──
    if (!Display.createSprite(COLS * FONT_W, FONT_H)) {
        ESP_LOGW(TAG, "Row sprite alloc failed, skipping data refresh");
        return;
    }
    TFT_eSprite &spr = Display.getSprite();
    spr.setFreeFont(&font_cp437_8x16);

    static constexpr uint16_t C_LABEL = TFT_WHITE;
    static constexpr uint16_t C_VALUE = TFT_YELLOW;

    char buf[40];

    // ── Row 0: Title bar (outside frame) — label white, time white ──
    {
        spr.fillSprite(TFT_BLUE);
        char titleBuf[32];
        snprintf(titleBuf, sizeof(titleBuf), "%s %s", Version::Name, Version::Number);
        putStringSprite(spr, 2, titleBuf, C_LABEL);

        char timeBuf[16];
        if (data.clockSynced && data.year > 0) {
            snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u:%02u UTC",
                     data.hour, data.minute, data.second);
        } else {
            snprintf(timeBuf, sizeof(timeBuf), "--:--:-- UTC");
        }
        int16_t timeCol = COLS - static_cast<int16_t>(strlen(timeBuf)) - 2;
        putStringSprite(spr, timeCol, timeBuf, C_LABEL);
        Display.pushSprite(0, ROW_TITLE * FONT_H);
    }

    // ── Row 2: Lat (left) + Fix (right) ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT);

        // Left: label
        putStringSprite(spr, 1, " Lat:", C_LABEL);
        if ((data.gpsValid || data.hasStoredFix) && data.latitude > -999000.0) {
            snprintf(buf, sizeof(buf), "%.6f", data.latitude);
        } else {
            snprintf(buf, sizeof(buf), "---.------");
        }
        putStringSprite(spr, 7, buf, C_VALUE);

        putCharSprite(spr, COL_SPLIT, SL_VERT);

        // Right: label
        putStringSprite(spr, COL_SPLIT + 2, "Fix :", C_LABEL);
        const char *fixStr = "---";
        if (data.gpsValid) {
            switch (data.fixType) {
                case GPSData::GpsFixType::D3:
                    fixStr = "3D";
                    break;
                case GPSData::GpsFixType::D2:
                    fixStr = "2D";
                    break;
                default:
                    fixStr = "NoFix";
                    break;
            }
        }
        putStringSprite(spr, COL_SPLIT + 8, fixStr, C_VALUE);

        putCharSprite(spr, COLS - 1, DL_VERT);
        Display.pushSprite(0, ROW_GPS_BASE * FONT_H);
    }

    // ── Row 3: Lon (left) + Sats (right) ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT);

        putStringSprite(spr, 1, " Lon:", C_LABEL);
        if ((data.gpsValid || data.hasStoredFix) && data.longitude > -999000.0) {
            snprintf(buf, sizeof(buf), "%.6f", data.longitude);
        } else {
            snprintf(buf, sizeof(buf), "---.------");
        }
        putStringSprite(spr, 7, buf, C_VALUE);

        putCharSprite(spr, COL_SPLIT, SL_VERT);

        putStringSprite(spr, COL_SPLIT + 2, "Sats:", C_LABEL);
        if (data.gpsValid) {
            snprintf(buf, sizeof(buf), "%u", data.satellites);
        } else {
            snprintf(buf, sizeof(buf), "---");
        }
        putStringSprite(spr, COL_SPLIT + 8, buf, C_VALUE);

        putCharSprite(spr, COLS - 1, DL_VERT);
        Display.pushSprite(0, (ROW_GPS_BASE + 1) * FONT_H);
    }

    // ── Row 4: Alt (left) + HDOP (right) ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT);

        putStringSprite(spr, 1, " Alt:", C_LABEL);
        if ((data.gpsValid || data.hasStoredFix) && data.altitude > -999000.0) {
            snprintf(buf, sizeof(buf), "%.1f m", data.altitude);
        } else {
            snprintf(buf, sizeof(buf), "--- m");
        }
        putStringSprite(spr, 7, buf, C_VALUE);

        putCharSprite(spr, COL_SPLIT, SL_VERT);

        putStringSprite(spr, COL_SPLIT + 2, "HDOP:", C_LABEL);
        if (data.gpsValid && data.hdop > 0.0F) {
            snprintf(buf, sizeof(buf), "%.1f", data.hdop);
        } else {
            snprintf(buf, sizeof(buf), "---");
        }
        putStringSprite(spr, COL_SPLIT + 8, buf, C_VALUE);

        putCharSprite(spr, COLS - 1, DL_VERT);
        Display.pushSprite(0, (ROW_GPS_BASE + 2) * FONT_H);
    }

    // ── Row 5: age of the remembered fix ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT);

        char ageBuf[12];
        if (data.hasStoredFix) {
            LastFixPolicy::formatAge(data.fixAgeSec, ageBuf, sizeof(ageBuf));
        } else {
            snprintf(ageBuf, sizeof(ageBuf), "--");
        }
        putStringSprite(spr, 1, " Age:", C_LABEL);
        putStringSprite(spr, 7, ageBuf, C_VALUE);
        if (data.hasStoredFix && !data.gpsValid) {
            putStringSprite(spr, COL_SPLIT + 2, "cached", C_VALUE);
        }

        putCharSprite(spr, COL_SPLIT, SL_VERT);
        putCharSprite(spr, COLS - 1, DL_VERT);
        Display.pushSprite(0, ROW_GPS_SPACER * FONT_H);
    }

    // ── Rows 7-13: bottom panel (AP takeover or STA network info) ──
    if (data.wifiAPMode || data.showAPScreen) {
        // ── AP takeover: Award BIOS label : value layout ──
        static constexpr int16_t AP_LBL_COL = 2;
        static constexpr int16_t AP_SEP_COL = 14;
        static constexpr int16_t AP_VAL_COL = 17;
        static constexpr int16_t AP_VAL_MAX = COLS - 2 - AP_VAL_COL;

        // Row 7: AP SSID
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, AP_LBL_COL, "AP SSID     ", C_LABEL);
            putStringSprite(spr, AP_SEP_COL, " : ", C_LABEL);
            String ssid = data.wifiSSID;
            if (ssid.length() > static_cast<unsigned>(AP_VAL_MAX)) {
                ssid = ssid.substring(0, AP_VAL_MAX);
            }
            snprintf(buf, sizeof(buf), "%.*s", static_cast<int>(AP_VAL_MAX), ssid.c_str());
            putStringSprite(spr, AP_VAL_COL, buf, C_VALUE);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, ROW_NET_BASE * FONT_H);
        }

        // Row 8: Password
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, AP_LBL_COL, "Password    ", C_LABEL);
            putStringSprite(spr, AP_SEP_COL, " : ", C_LABEL);
            putStringSprite(spr, AP_VAL_COL, data.wifiAPPassword.c_str(), C_VALUE);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 1) * FONT_H);
        }

        // Row 9: Config URL
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, AP_LBL_COL, "Config URL  ", C_LABEL);
            putStringSprite(spr, AP_SEP_COL, " : ", C_LABEL);
            putStringSprite(spr, AP_VAL_COL, "http://192.168.4.1/", C_VALUE);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 2) * FONT_H);
        }

        // Row 10: spacer
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 3) * FONT_H);
        }

        // Row 11: instruction line 1
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, 10, "Connect to this WiFi", C_LABEL);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 4) * FONT_H);
        }

        // Row 12: instruction line 2
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, 11, "then open the URL", C_LABEL);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, ROW_NET_END * FONT_H);
        }

        // Row 13: spacer
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, ROW_BOTTOM_SPACER * FONT_H);
        }
    } else {
        // ── STA mode: network info (Award BIOS label : value layout) ──
        static constexpr int16_t LBL_COL = 2;
        static constexpr int16_t SEP_COL = 14;
        static constexpr int16_t VAL_COL = 17;
        static constexpr int16_t VAL_MAX = COLS - 2 - VAL_COL; // 21 chars for values

        // Row 7: WiFi SSID
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, LBL_COL, "WiFi SSID   ", C_LABEL);
            putStringSprite(spr, SEP_COL, " : ", C_LABEL);
            String ssid = data.wifiSSID;
            if (ssid.length() > static_cast<unsigned>(VAL_MAX)) {
                ssid = ssid.substring(0, VAL_MAX);
            }
            if (!ssid.isEmpty()) {
                snprintf(buf, sizeof(buf), "%.*s", static_cast<int>(VAL_MAX), ssid.c_str());
            } else {
                snprintf(buf, sizeof(buf), "---");
            }
            putStringSprite(spr, VAL_COL, buf, C_VALUE);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, ROW_NET_BASE * FONT_H);
        }

        // Row 8: RSSI
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, LBL_COL, "RSSI        ", C_LABEL);
            putStringSprite(spr, SEP_COL, " : ", C_LABEL);
            snprintf(buf, sizeof(buf), "%d dBm", data.wifiRSSI);
            putStringSprite(spr, VAL_COL, buf, C_VALUE);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 1) * FONT_H);
        }

        // Row 9: IP Address
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, LBL_COL, "IP Address  ", C_LABEL);
            putStringSprite(spr, SEP_COL, " : ", C_LABEL);
            if (data.wifiConnected) {
                putStringSprite(spr, VAL_COL, data.wifiIP.c_str(), C_VALUE);
            } else {
                putStringSprite(spr, VAL_COL, "---", C_VALUE);
            }
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 2) * FONT_H);
        }

        // Row 10: NMEA TCP
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, LBL_COL, "NMEA TCP    ", C_LABEL);
            putStringSprite(spr, SEP_COL, " : ", C_LABEL);
            if (!data.nmeaRunning) {
                putStringSprite(spr, VAL_COL, ":10110  off", C_VALUE);
            } else {
                snprintf(buf, sizeof(buf), ":10110  clients %d/%d",
                         data.nmeaClientCount, data.nmeaMaxClients);
                putStringSprite(spr, VAL_COL, buf, C_VALUE);
            }
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 3) * FONT_H);
        }

        // Row 11: mDNS Host
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, LBL_COL, "mDNS Host   ", C_LABEL);
            putStringSprite(spr, SEP_COL, " : ", C_LABEL);
            if (data.nmeaRunning && data.nmeaMdnsEnabled) {
                snprintf(buf, sizeof(buf), "%s.local", data.nmeaHostname.c_str());
            } else {
                snprintf(buf, sizeof(buf), "---");
            }
            putStringSprite(spr, VAL_COL, buf, C_VALUE);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 4) * FONT_H);
        }

        // Row 12: mDNS Service
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putStringSprite(spr, LBL_COL, "mDNS Svc    ", C_LABEL);
            putStringSprite(spr, SEP_COL, " : ", C_LABEL);
            if (data.nmeaRunning && data.nmeaMdnsEnabled) {
                putStringSprite(spr, VAL_COL, "_nmea-0183._tcp", C_VALUE);
            } else {
                putStringSprite(spr, VAL_COL, "---", C_VALUE);
            }
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, (ROW_NET_BASE + 5) * FONT_H);
        }

        // Row 13: spacer
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);
            putCharSprite(spr, COLS - 1, DL_VERT);
            Display.pushSprite(0, ROW_BOTTOM_SPACER * FONT_H);
        }
    }
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

void TftStatus::putChar(int16_t col, int16_t row, char c, uint16_t color) {
    TFT_eSPI &tft = Display.getTFT();
    tft.drawChar(col * FONT_W, row * FONT_H, static_cast<unsigned char>(c),
                 color, TFT_BLUE, 1);
}

void TftStatus::putString(int16_t col, int16_t row, const char *str, uint16_t color) {
    TFT_eSPI &tft = Display.getTFT();
    int16_t x = col * FONT_W;
    int16_t y = row * FONT_H;
    while (*str) {
        tft.drawChar(x, y, static_cast<unsigned char>(*str++),
                     color, TFT_BLUE, 1);
        x += FONT_W;
    }
}

void TftStatus::clearCells(int16_t col, int16_t row, int16_t w, int16_t h) {
    TFT_eSPI &tft = Display.getTFT();
    tft.fillRect(col * FONT_W, row * FONT_H, w * FONT_W, h * FONT_H, TFT_BLUE);
}

void TftStatus::drawHorizontalLine(int16_t row, int16_t colStart, int16_t colEnd, char c, uint16_t color) {
    TFT_eSPI &tft = Display.getTFT();
    int16_t y = row * FONT_H;
    for (int16_t col = colStart; col <= colEnd; col++) {
        tft.drawChar(col * FONT_W, y, static_cast<unsigned char>(c),
                     color, TFT_BLUE, 1);
    }
}

void TftStatus::putStringSprite(TFT_eSprite &spr, int16_t col, const char *str, uint16_t color) {
    int16_t x = col * FONT_W;
    while (*str) {
        spr.drawChar(x, 0, static_cast<unsigned char>(*str++),
                     color, TFT_BLUE, 1);
        x += FONT_W;
    }
}

void TftStatus::putCharSprite(TFT_eSprite &spr, int16_t col, char c, uint16_t color) {
    spr.drawChar(col * FONT_W, 0, static_cast<unsigned char>(c),
                 color, TFT_BLUE, 1);
}
