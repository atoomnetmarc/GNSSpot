/**
 * @file TftStatus.cpp
 * @brief Implementation of TftStatus — Norton Commander CP437 status screen
 *
 * Polls StatusCollector every 1s via FreeRTOS task.
 * Renders a 40×15 character grid using a CP437 8x16 monospace font.
 * All text is TFT_WHITE on TFT_BLUE — no color-based status indication.
 *
 * M5: renderData() is a pure function of StatusData — receives a snapshot
 * collected by StatusCollector. Data fetching and rendering are separated.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "TftStatus.h"

#include "StatusCollector.h"
#include "Version.h"
#include "font_cp437_8x16.h"

#include <esp_log.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "TftStatus";

// ---------------------------------------------------------------------------
// CP437 box-drawing character constants
// ---------------------------------------------------------------------------

const char TftStatus::DL_TOP_LEFT = '\xC9';  // ╔
const char TftStatus::DL_TOP_RIGHT = '\xBB'; // ╗
const char TftStatus::DL_BOT_LEFT = '\xC8';  // ╚
const char TftStatus::DL_BOT_RIGHT = '\xBC'; // ╝
const char TftStatus::DL_HORIZ = '\xCD';     // ═
const char TftStatus::DL_VERT = '\xBA';      // ║
const char TftStatus::DL_T_DOWN = '\xCB';    // ╦
const char TftStatus::DL_T_UP = '\xCA';      // ╩
const char TftStatus::DL_T_RIGHT = '\xCC';   // ╠
const char TftStatus::DL_T_LEFT = '\xB9';    // ╣
const char TftStatus::SL_HORIZ = '\xC4';     // ─
const char TftStatus::SL_VERT = '\xB3';      // │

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

    // --- Row 0: top border ---
    putString(0, ROW_HEADER, "\xC9"); // ╔
    drawHorizontalLine(ROW_HEADER, 1, COLS - 2, DL_HORIZ);
    putString(COLS - 1, ROW_HEADER, "\xBB"); // ╗

    // --- Row 1: header title ---
    putString(0, ROW_HEADER + 1, "\xBA"); // ║
    putString(2, ROW_HEADER + 1, Version::FullLabel);
    putString(COLS - 1, ROW_HEADER + 1, "\xBA"); // ║

    // --- Row 2: upper divider (double-sides, single T-down at split) ---
    putString(0, ROW_DIVIDER_UPPER, "\xCC"); // ╠
    drawHorizontalLine(ROW_DIVIDER_UPPER, 1, COL_SPLIT - 1, DL_HORIZ);
    putString(COL_SPLIT, ROW_DIVIDER_UPPER, "\xCB"); // ╦
    drawHorizontalLine(ROW_DIVIDER_UPPER, COL_SPLIT + 1, COLS - 2, DL_HORIZ);
    putString(COLS - 1, ROW_DIVIDER_UPPER, "\xB9"); // ╣

    // --- Rows 3-6: left panel (cols 1-18), right panel (cols 20-38) ---
    for (int16_t row = ROW_COORDS; row <= ROW_SPACER; row++) {
        putString(0, row, "\xBA");         // ║ left edge
        putString(COL_SPLIT, row, "\xB3"); // │ center divider
        putString(COLS - 1, row, "\xBA");  // ║ right edge
    }

    // Left panel static labels
    putString(1, ROW_COORDS, " Lat:");
    putString(1, ROW_COORDS + 1, " Lon:");
    putString(1, ROW_COORDS + 2, " Alt:");

    // --- Row 7: lower divider (double-sides, single T-up at split) ---
    putString(0, ROW_DIVIDER_LOWER, "\xCC"); // ╠
    drawHorizontalLine(ROW_DIVIDER_LOWER, 1, COL_SPLIT - 1, DL_HORIZ);
    putString(COL_SPLIT, ROW_DIVIDER_LOWER, "\xCA"); // ╩
    drawHorizontalLine(ROW_DIVIDER_LOWER, COL_SPLIT + 1, COLS - 2, DL_HORIZ);
    putString(COLS - 1, ROW_DIVIDER_LOWER, "\xB9"); // ╣

    // --- Rows 8-13: bottom panel (single column, cols 1-38) ---
    for (int16_t row = ROW_NET_BASE; row <= ROW_FOOTER_DIV; row++) {
        putString(0, row, "\xBA");        // ║
        putString(COLS - 1, row, "\xBA"); // ║
    }

    // --- Row 14: bottom border (frame closure) ---
    putString(0, ROW_FOOTER, "\xC8"); // ╚
    drawHorizontalLine(ROW_FOOTER, 1, COLS - 2, DL_HORIZ);
    putString(COLS - 1, ROW_FOOTER, "\xBC"); // ╝
}

void TftStatus::renderData(const StatusData &data) {
    // ── Create reusable row sprite (320×16 px ≈ 10 KB) ──
    if (!Display.createSprite(COLS * FONT_W, FONT_H)) {
        ESP_LOGW(TAG, "Row sprite alloc failed, skipping data refresh");
        return;
    }
    TFT_eSprite &spr = Display.getSprite();
    spr.setFreeFont(&font_cp437_8x16);

    char buf[40];

    // ── Row 1: Header — time right-aligned ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT); // ║
        putStringSprite(spr, 2, Version::FullLabel);

        char timeBuf[16];
        if (data.gpsValid && data.year > 0) {
            snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u:%02u UTC",
                     data.hour, data.minute, data.second);
        } else {
            snprintf(timeBuf, sizeof(timeBuf), "--:--:-- UTC");
        }
        int16_t timeCol = (COLS - 1) - static_cast<int16_t>(strlen(timeBuf));
        putStringSprite(spr, timeCol, timeBuf);
        putCharSprite(spr, COLS - 1, DL_VERT); // ║
        Display.pushSprite(0, (ROW_HEADER + 1) * FONT_H);
    }

    // ── Row 3: Lat (left) + Fix (right) ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT); // ║
        putStringSprite(spr, 1, " Lat:");

        if (data.gpsValid && data.latitude > -999000.0) {
            snprintf(buf, sizeof(buf), "%.6f", data.latitude);
        } else {
            snprintf(buf, sizeof(buf), "---.------");
        }
        putStringSprite(spr, 7, buf);

        putCharSprite(spr, COL_SPLIT, SL_VERT); // │

        putStringSprite(spr, COL_SPLIT + 2, "Fix:");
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
        putStringSprite(spr, COL_SPLIT + 7, fixStr);

        putCharSprite(spr, COLS - 1, DL_VERT); // ║
        Display.pushSprite(0, ROW_COORDS * FONT_H);
    }

    // ── Row 4: Lon (left) + Sats (right) ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT); // ║
        putStringSprite(spr, 1, " Lon:");

        if (data.gpsValid && data.longitude > -999000.0) {
            snprintf(buf, sizeof(buf), "%.6f", data.longitude);
        } else {
            snprintf(buf, sizeof(buf), "---.------");
        }
        putStringSprite(spr, 7, buf);

        putCharSprite(spr, COL_SPLIT, SL_VERT); // │

        putStringSprite(spr, COL_SPLIT + 2, "Sats:");
        if (data.gpsValid) {
            snprintf(buf, sizeof(buf), "%u", data.satellites);
        } else {
            snprintf(buf, sizeof(buf), "---");
        }
        putStringSprite(spr, COL_SPLIT + 8, buf);

        putCharSprite(spr, COLS - 1, DL_VERT); // ║
        Display.pushSprite(0, (ROW_COORDS + 1) * FONT_H);
    }

    // ── Row 5: Alt (left) + HDOP (right) ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT); // ║
        putStringSprite(spr, 1, " Alt:");

        if (data.gpsValid && data.altitude > -999000.0) {
            snprintf(buf, sizeof(buf), "%.1f m", data.altitude);
        } else {
            snprintf(buf, sizeof(buf), "--- m");
        }
        putStringSprite(spr, 7, buf);

        putCharSprite(spr, COL_SPLIT, SL_VERT); // │

        putStringSprite(spr, COL_SPLIT + 2, "HDOP:");
        if (data.gpsValid && data.hdop > 0.0F) {
            snprintf(buf, sizeof(buf), "%.1f", data.hdop);
        } else {
            snprintf(buf, sizeof(buf), "---");
        }
        putStringSprite(spr, COL_SPLIT + 8, buf);

        putCharSprite(spr, COLS - 1, DL_VERT); // ║
        Display.pushSprite(0, (ROW_COORDS + 2) * FONT_H);
    }

    // ── Row 6: empty ──
    {
        spr.fillSprite(TFT_BLUE);
        putCharSprite(spr, 0, DL_VERT);         // ║
        putCharSprite(spr, COL_SPLIT, SL_VERT); // │
        putCharSprite(spr, COLS - 1, DL_VERT);  // ║
        Display.pushSprite(0, (ROW_COORDS + 3) * FONT_H);
    }

    // ── Rows 8-13: bottom panel (AP takeover or STA network info) ──
    if (data.wifiAPMode) {
        // ── AP takeover: config prompt ──

        // Row 8: spacer
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT);        // ║
            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, ROW_NET_BASE * FONT_H);
        }

        // Row 9: "     Please configure me!"
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║
            putStringSprite(spr, 5, "Please configure me!");
            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 1) * FONT_H);
        }

        // Row 10: "  Connect to [SSID]"
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║
            String ssid = data.wifiSSID;
            if (ssid.length() > 26) {
                ssid = ssid.substring(0, 26);
            }
            snprintf(buf, sizeof(buf), "  Connect to %s", ssid.c_str());
            putStringSprite(spr, 0, buf);
            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 2) * FONT_H);
        }

        // Row 11: "  with password [password]"
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║
            snprintf(buf, sizeof(buf), "  with password %s", data.wifiAPPassword.c_str());
            putStringSprite(spr, 0, buf);
            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 3) * FONT_H);
        }

        // Row 12: "  Go to http://192.168.4.1/"
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║
            putStringSprite(spr, 2, "Go to http://192.168.4.1/");
            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 4) * FONT_H);
        }

        // Row 13: "  And enter WiFi credentials"
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║
            putStringSprite(spr, 2, "And enter WiFi credentials");
            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, ROW_FOOTER_DIV * FONT_H);
        }
    } else {
        // ── STA mode: network info ──

        // Row 8: WiFi SSID + RSSI
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║

            String ssid = data.wifiSSID;
            if (ssid.length() > 20) {
                ssid = ssid.substring(0, 20);
            }
            char rssiStr[8];
            snprintf(rssiStr, sizeof(rssiStr), "%d", data.wifiRSSI);
            if (!ssid.isEmpty()) {
                snprintf(buf, sizeof(buf), "WiFi: %.20s  RSSI:%s dBm", ssid.c_str(), rssiStr);
            } else {
                snprintf(buf, sizeof(buf), "WiFi: ---  RSSI:--- dBm");
            }
            putStringSprite(spr, 2, buf);

            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, ROW_NET_BASE * FONT_H);
        }

        // Row 9: IP4 + Mode
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║

            String ip4 = "---";
            if (data.wifiConnected) {
                ip4 = data.wifiIP;
            }
            snprintf(buf, sizeof(buf), "IP4:  %s  Mode: STA", ip4.c_str());
            putStringSprite(spr, 2, buf);

            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 1) * FONT_H);
        }

        // Row 10: NMEA TCP info
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║

            if (!data.nmeaRunning) {
                snprintf(buf, sizeof(buf), "NMEA: TCP :10110 off");
            } else {
                snprintf(buf, sizeof(buf), "NMEA: TCP :10110  clients %d/%d",
                         data.nmeaClientCount, data.nmeaMaxClients);
            }
            putStringSprite(spr, 2, buf);

            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 2) * FONT_H);
        }

        // Row 11: mDNS hostname
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║

            if (data.nmeaRunning && data.nmeaMdnsEnabled) {
                snprintf(buf, sizeof(buf), "mDNS: %s.local", data.nmeaHostname.c_str());
            } else {
                snprintf(buf, sizeof(buf), "mDNS: ---");
            }
            putStringSprite(spr, 2, buf);

            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 3) * FONT_H);
        }

        // Row 12: mDNS servise name
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║

            if (data.nmeaRunning && data.nmeaMdnsEnabled) {
                snprintf(buf, sizeof(buf), "mDNS: %s", "_nmea-0183._tcp");
            } else {
                snprintf(buf, sizeof(buf), "mDNS: ---");
            }
            putStringSprite(spr, 2, buf);

            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 4) * FONT_H);
        }

        // Row 13: MQTT status + topics hint
        {
            spr.fillSprite(TFT_BLUE);
            putCharSprite(spr, 0, DL_VERT); // ║

            const char *mqttStatus = data.mqttConnected ? "connected" : "disconnected";
            snprintf(buf, sizeof(buf), "MQTT: %s", mqttStatus);
            putStringSprite(spr, 2, buf);

            snprintf(buf, sizeof(buf), "topics: gnss+raw", mqttStatus);
            putStringSprite(spr, 22, buf);

            putCharSprite(spr, COLS - 1, DL_VERT); // ║
            Display.pushSprite(0, (ROW_NET_BASE + 5) * FONT_H);
        }
    }
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

void TftStatus::putString(int16_t col, int16_t row, const char *str) {
    TFT_eSPI &tft = Display.getTFT();
    int16_t x = col * FONT_W;
    int16_t y = row * FONT_H;
    while (*str) {
        tft.drawChar(x, y, static_cast<unsigned char>(*str++),
                     TFT_WHITE, TFT_BLUE, 1);
        x += FONT_W;
    }
}

void TftStatus::putStringRight(int16_t col, int16_t row, int16_t width, const char *str) {
    size_t len = strlen(str);
    int16_t offset = (static_cast<size_t>(len) < static_cast<size_t>(width))
                         ? (width - static_cast<int16_t>(len))
                         : 0;
    putString(col + offset, row, str);
}

void TftStatus::clearCells(int16_t col, int16_t row, int16_t w, int16_t h) {
    TFT_eSPI &tft = Display.getTFT();
    tft.fillRect(col * FONT_W, row * FONT_H, w * FONT_W, h * FONT_H, TFT_BLUE);
}

void TftStatus::drawHorizontalLine(int16_t row, int16_t colStart, int16_t colEnd, char c) {
    TFT_eSPI &tft = Display.getTFT();
    int16_t y = row * FONT_H;
    for (int16_t col = colStart; col <= colEnd; col++) {
        tft.drawChar(col * FONT_W, y, static_cast<unsigned char>(c),
                     TFT_WHITE, TFT_BLUE, 1);
    }
}

void TftStatus::putStringSprite(TFT_eSprite &spr, int16_t col, const char *str) {
    int16_t x = col * FONT_W;
    while (*str) {
        spr.drawChar(x, 0, static_cast<unsigned char>(*str++),
                     TFT_WHITE, TFT_BLUE, 1);
        x += FONT_W;
    }
}

void TftStatus::putCharSprite(TFT_eSprite &spr, int16_t col, char c) {
    spr.drawChar(col * FONT_W, 0, static_cast<unsigned char>(c),
                 TFT_WHITE, TFT_BLUE, 1);
}
