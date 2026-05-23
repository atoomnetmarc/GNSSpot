/**
 * @file TftStatus.h
 * @brief TFT status screen renderer — Norton Commander style CP437 layout
 *
 * Renders a 40×15 character grid using a CP437 8x16 monospace font.
 * Two-panel layout: GPS left, status right; network panel below; time footer.
 * Only TFT_WHITE text on TFT_BLUE background — no gray, green, red, orange.
 * Status is communicated through text values only.
 *
 * M2: live data from StatusCollector via FreeRTOS task.
 * M3: row-level sprites for flicker-free data updates (320×16 px ≈ 10 KB).
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "StatusData.h"

#include <TftDisplay.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

class StatusCollector; // forward decl

/**
 * @brief Renders the GNSSpot status screen on a TftDisplay
 *
 * Uses row-level sprites for flicker-free data updates within a 40×15
 * character grid with double-line box-drawing borders and single-line
 * inner dividers. All rendering uses TFT_WHITE on TFT_BLUE.
 *
 * M2: When constructed with a StatusCollector, a FreeRTOS task periodically
 * polls StatusCollector::collect() and renders the StatusData snapshot.
 * M3: Each changed row is drawn entirely into a 320×16 px sprite and
 * pushed atomically to the display, eliminating erase-then-draw flicker.
 */
class TftStatus {
public:
    /**
     * @brief Constructor with StatusCollector for live data (M2)
     *
     * @param display   TFT display adapter
     * @param collector Status data source — polls GPSDataHub, WiFiManager, NmeaServer, MqttPublisher
     */
    TftStatus(TftDisplay &display, StatusCollector &collector);

    /**
     * @brief Start the periodic refresh task (M2)
     *
     * Renders the static layout (borders + labels), creates a FreeRTOS
     * task that polls StatusCollector every 1s. No-op if already started.
     */
    void begin();

    /**
     * @brief Render static layout: borders, panel dividers, labels
     */
    void renderLayout();

    /**
     * @brief Render live data values into the pre-drawn layout
     *
     * Pure function of StatusData — fetches data via StatusCollector
     * outside this call. Falls back to "---" for unavailable values.
     * All text is TFT_WHITE — no color-based status indication.
     */
    void renderData(const StatusData &data);

    // Non-copyable, non-movable
    TftStatus(const TftStatus &) = delete;
    TftStatus &operator=(const TftStatus &) = delete;
    TftStatus(TftStatus &&) = delete;
    TftStatus &operator=(TftStatus &&) = delete;

private:
    TftDisplay &Display;
    StatusCollector *Collector = nullptr;

    // FreeRTOS task handle
    TaskHandle_t RefreshTask = nullptr;

    static void statusScreenTask(void *param);
    void refreshLoop();

    // --- Grid dimensions ---
    static constexpr int16_t FONT_W = 8;
    static constexpr int16_t FONT_H = 16;
    static constexpr int16_t COLS = 40;
    static constexpr int16_t ROWS = 15;

    // --- Layout row constants ---
    static constexpr int16_t ROW_HEADER = 0;
    static constexpr int16_t ROW_COORDS = 3;
    static constexpr int16_t ROW_STATUS = 3;
    static constexpr int16_t ROW_SPACER = 6;
    static constexpr int16_t ROW_DIVIDER_UPPER = 2;
    static constexpr int16_t ROW_DIVIDER_LOWER = 7;
    static constexpr int16_t ROW_NET_BASE = 8;
    static constexpr int16_t ROW_FOOTER_DIV = 13;
    static constexpr int16_t ROW_FOOTER = 14;

    // --- Column constants ---
    static constexpr int16_t COL_SPLIT = 19; // Center divider column

    // --- CP437 box-drawing characters ---
    static constexpr char DL_TOP_LEFT = '\xC9';  // ╔
    static constexpr char DL_TOP_RIGHT = '\xBB'; // ╗
    static constexpr char DL_BOT_LEFT = '\xC8';  // ╚
    static constexpr char DL_BOT_RIGHT = '\xBC'; // ╝
    static constexpr char DL_HORIZ = '\xCD';     // ═
    static constexpr char DL_VERT = '\xBA';      // ║
    static constexpr char DL_T_DOWN = '\xD1';    // ╤  (double top/sides, single down)
    static constexpr char DL_T_UP = '\xCF';      // ╧  (double sides/bottom, single up)
    static constexpr char DL_T_RIGHT = '\xCC';   // ╠  (double left, single right)
    static constexpr char DL_T_LEFT = '\xB9';    // ╣  (double right, single left)
    static constexpr char SL_HORIZ = '\xC4';     // ─
    static constexpr char SL_VERT = '\xB3';      // │

    // --- Rendering helpers ---
    void putChar(int16_t col, int16_t row, char c);
    void putString(int16_t col, int16_t row, const char *str);
    void putStringRight(int16_t col, int16_t row, int16_t width, const char *str);
    void clearCells(int16_t col, int16_t row, int16_t w, int16_t h);
    void drawHorizontalLine(int16_t row, int16_t colStart, int16_t colEnd, char c);

    // --- Sprite helpers (row-level sprites, y=0 implied) ---
    void putStringSprite(TFT_eSprite &spr, int16_t col, const char *str);
    void putCharSprite(TFT_eSprite &spr, int16_t col, char c);
};
