/**
 * @file BiosBoot.cpp
 * @brief Implementation of BiosBoot — retro BIOS POST animation
 *
 * Rendered directly on the TFT via getTFT(). The memory counters use a
 * row sprite. This task is the sole display owner during boot. The CP437 8×16 font is shared
 * with TftStatus for a seamless visual transition.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "BiosBoot.h"

#include <TFT_eSPI.h>
#include <esp_chip_info.h>
#include <esp_log.h>
#include <stdio.h>
#include <string.h>

#include "Version.h"
#include "font_cp437_8x16.h"

static const char *TAG = "BiosBoot";

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

BiosBoot::BiosBoot() = default;

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

bool BiosBoot::begin(TftDisplay &display) {
    // If task still running (mid-animation re-trigger), kill it
    if (AnimTask) {
        ESP_LOGI(TAG, "Killing previous animation task");
        vTaskDelete(AnimTask);
        AnimTask = nullptr;
    }

    Display = &display;
    Done.store(false, std::memory_order_release);

    BaseType_t ret = xTaskCreate(
        animTaskFunc,
        "bios",
        3072,
        this,
        1,
        &AnimTask);

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create animation task");
        AnimTask = nullptr;
        return false;
    }

    ESP_LOGI(TAG, "Boot animation task started");
    return true;
}

bool BiosBoot::isDone() const {
    return Done.load(std::memory_order_acquire);
}

// ---------------------------------------------------------------------------
// FreeRTOS task
// ---------------------------------------------------------------------------

void BiosBoot::animTaskFunc(void *param) {
    auto *self = static_cast<BiosBoot *>(param);
    self->animLoop();
    self->AnimTask = nullptr; // mark stale BEFORE self-delete
    vTaskDelete(nullptr);
}

void BiosBoot::animLoop() {
    // ── Grab real chip info ──────────────────────────────────────────
    esp_chip_info_t chipInfo;
    esp_chip_info(&chipInfo);

    uint32_t cpuFreq = ESP.getCpuFreqMHz();
    uint8_t cores = chipInfo.cores;

    // Determine CPU model string
    const char *modelStr = "ESP32";
    switch (chipInfo.model) {
        case CHIP_ESP32:
            modelStr = "ESP32";
            break;
        case CHIP_ESP32S2:
            modelStr = "ESP32-S2";
            break;
        case CHIP_ESP32S3:
            modelStr = "ESP32-S3";
            break;
        case CHIP_ESP32C3:
            modelStr = "ESP32-C3";
            break;
        case CHIP_ESP32C2:
            modelStr = "ESP32-C2";
            break;
        case CHIP_ESP32C6:
            modelStr = "ESP32-C6";
            break;
        case CHIP_ESP32H2:
            modelStr = "ESP32-H2";
            break;
        case CHIP_ESP32P4:
            modelStr = "ESP32-P4";
            break;
        default:
            modelStr = "ESP32";
            break;
    }

    uint32_t psramBytes = ESP.getPsramSize();
    // Classic "Base Memory" = DRAM (report 320K, the standard ESP32 DRAM)
    uint32_t baseMemK = 320;
    uint32_t extMemK = psramBytes / 1024;

    // ── Set font ─────────────────────────────────────────────────────
    TFT_eSPI &tft = Display->getTFT();
    tft.setFreeFont(&font_cp437_8x16);

    // ── Take SPI lock — blocks TftStatus refresh + screenshots ───────
    Display->lock(30000);

    // ── Phase 0: Clear screen + title (t=0ms) ────────────────────────
    phaseTitle();
    vTaskDelay(pdMS_TO_TICKS(150));

    // ── Phase 1: CPU info (t=150ms) ──────────────────────────────────
    phaseCpuInfo(modelStr, cpuFreq, cores, chipInfo.revision);
    vTaskDelay(pdMS_TO_TICKS(400));

    // ── Phase 2: Base Memory counting (t=550ms) ──────────────────────
    phaseMemBase(baseMemK);
    vTaskDelay(pdMS_TO_TICKS(250));

    // ── Phase 3: Extended Memory counting ────────────────────────────
    phaseMemExtended(extMemK);
    vTaskDelay(pdMS_TO_TICKS(250));

    // ── Phase 4: Total Memory ────────────────────────────────────────
    phaseMemTotal(baseMemK + extMemK);
    vTaskDelay(pdMS_TO_TICKS(600));

    // ── Phase 5: Init lines ──────────────────────────────────────────
    phaseInitLines();
    vTaskDelay(pdMS_TO_TICKS(800));

    // ── Phase 6: Prompt ──────────────────────────────────────────────
    phasePrompt();
    vTaskDelay(pdMS_TO_TICKS(4000)); // 4s pause to admire the BIOS screen

    // ── Clean screen for TftStatus takeover ─────────────────────────
    Display->getTFT().fillScreen(TFT_BLUE);

    // ── Redraw static layout while we hold the lock ─────────────────
    if (mOnDone) {
        mOnDone();
    }

    // ── Release lock — TftStatus can now refresh data ───────────────
    Display->unlock();

    // ── Done ─────────────────────────────────────────────────────────
    Done.store(true, std::memory_order_release);
    ESP_LOGI(TAG, "Boot animation complete");
}

// ---------------------------------------------------------------------------
// Phase implementations
// ---------------------------------------------------------------------------

void BiosBoot::phaseTitle() {
    TFT_eSPI &tft = Display->getTFT();
    tft.fillScreen(TFT_BLUE);

    // Row 0 — name + version centered-ish
    char titleBuf[41];
    snprintf(titleBuf, sizeof(titleBuf), "%s BIOS v%s", Version::Name, Version::Number);
    int16_t col1 = (40 - static_cast<int16_t>(strlen(titleBuf))) / 2;
    putStr(col1, 0, titleBuf, TFT_WHITE);

    // Row 1 — separator line
    char sep[41];
    memset(sep, '\xCD', 40); // ═ (double horizontal)
    sep[40] = '\0';
    putStr(0, 1, sep, TFT_WHITE);

    // Row 2 — copyright
    putStr(14, 2, "(C) 2026 GNSSpot", TFT_WHITE);

    // Row 3 — energy star logo parody
    putStr(10, 3, "Energy Star Compliant", TFT_YELLOW);

}

void BiosBoot::phaseCpuInfo(const char *model, uint32_t freq,
                            uint8_t cores, uint16_t revision) {
    char buf[41];

    // Row 5: clear before drawing
    fillRow(5);

    // Row 5: CPU Type
    snprintf(buf, sizeof(buf), "CPU Type    : %s  (rev %u)", model, revision);
    putStr(2, 5, buf, TFT_YELLOW);

    // Row 6: CPU Clock
    snprintf(buf, sizeof(buf), "CPU Clock   : %lu MHz", static_cast<unsigned long>(freq));
    putStr(2, 6, buf, TFT_YELLOW);

    // Row 7: Cores
    snprintf(buf, sizeof(buf), "Cores       : %u", cores);
    putStr(2, 7, buf, TFT_YELLOW);
}

void BiosBoot::phaseMemBase(uint32_t targetK) {
    static constexpr int16_t ROW = 9;
    static constexpr int16_t LBL_COL = 1;
    static constexpr int16_t VAL_COL = 17;

    static constexpr int16_t SPR_W = 40 * FONT_W; // 320 px
    static constexpr int16_t SPR_H = FONT_H;      // 16 px

    // Create row sprite for flicker-free updates
    if (!Display->createSprite(SPR_W, SPR_H)) {
        return;
    }
    TFT_eSprite &spr = Display->getSprite();
    spr.setFreeFont(&font_cp437_8x16);

    uint32_t step = (targetK > 128) ? targetK / 40 : 1;
    if (step < 1) {
        step = 1;
    }

    uint32_t current = 0;
    char buf[12];
    while (current < targetK) {
        current += step;
        if (current > targetK) {
            current = targetK;
        }

        spr.fillSprite(TFT_BLUE);
        spr.setTextColor(TFT_WHITE, TFT_BLUE);
        spr.drawString("Base Memory    :", LBL_COL * FONT_W, 0);
        snprintf(buf, sizeof(buf), "%5luK", static_cast<unsigned long>(current));
        spr.setTextColor(TFT_YELLOW, TFT_BLUE);
        spr.drawString(buf, VAL_COL * FONT_W, 0);
        spr.setTextColor(TFT_WHITE, TFT_BLUE);
        Display->pushSprite(0, ROW * FONT_H);

        if (current < targetK) {
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

void BiosBoot::phaseMemExtended(uint32_t targetK) {
    static constexpr int16_t ROW = 10;
    static constexpr int16_t LBL_COL = 1;
    static constexpr int16_t VAL_COL = 17;

    static constexpr int16_t SPR_W = 40 * FONT_W;
    static constexpr int16_t SPR_H = FONT_H;

    if (!Display->createSprite(SPR_W, SPR_H)) {
        return;
    }
    TFT_eSprite &spr = Display->getSprite();
    spr.setFreeFont(&font_cp437_8x16);

    char buf[12];
    if (targetK == 0) {
        spr.fillSprite(TFT_BLUE);
        spr.setTextColor(TFT_WHITE, TFT_BLUE);
        spr.drawString("Extended Memory:", LBL_COL * FONT_W, 0);
        snprintf(buf, sizeof(buf), "%5luK", 0UL);
        spr.setTextColor(TFT_YELLOW, TFT_BLUE);
        spr.drawString(buf, VAL_COL * FONT_W, 0);
        spr.setTextColor(TFT_WHITE, TFT_BLUE);
        Display->pushSprite(0, ROW * FONT_H);
        return;
    }

    uint32_t step = targetK / 40;
    if (step < 1) {
        step = 1;
    }

    uint32_t current = 0;
    while (current < targetK) {
        current += step;
        if (current > targetK) {
            current = targetK;
        }

        spr.fillSprite(TFT_BLUE);
        spr.setTextColor(TFT_WHITE, TFT_BLUE);
        spr.drawString("Extended Memory:", LBL_COL * FONT_W, 0);
        snprintf(buf, sizeof(buf), "%5luK", static_cast<unsigned long>(current));
        spr.setTextColor(TFT_YELLOW, TFT_BLUE);
        spr.drawString(buf, VAL_COL * FONT_W, 0);
        spr.setTextColor(TFT_WHITE, TFT_BLUE);
        Display->pushSprite(0, ROW * FONT_H);

        if (current < targetK) {
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

void BiosBoot::phaseMemTotal(uint32_t totalK) {
    static constexpr int16_t ROW = 11;
    static constexpr int16_t LBL_COL = 1;
    static constexpr int16_t VAL_COL = 17;

    putStr(LBL_COL, ROW, "Total Memory   :", TFT_WHITE);

    char buf[12];
    snprintf(buf, sizeof(buf), "%5luK", static_cast<unsigned long>(totalK));
    putStr(VAL_COL, ROW, buf, TFT_YELLOW);
}

void BiosBoot::phaseInitLines() {
    static constexpr int16_t ROW_GPS = 13;
    static constexpr int16_t ROW_DSP = 14;
    static constexpr int16_t COL = 2;

    // GPS UART
    putStr(COL, ROW_GPS, "Initializing GPS UART............", TFT_WHITE);
    vTaskDelay(pdMS_TO_TICKS(550));
    putStr(COL + 31, ROW_GPS, " OK", TFT_GREEN);

    // Display
    putStr(COL, ROW_DSP, "Initializing Display.............", TFT_WHITE);
    vTaskDelay(pdMS_TO_TICKS(550));
    putStr(COL + 31, ROW_DSP, " OK", TFT_GREEN);
}

void BiosBoot::phasePrompt() {
    // Clear rows 13 and 14
    fillRow(13);
    fillRow(14);

    putStr(7, 14, "Press DEL to enter SETUP", TFT_WHITE);
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------

void BiosBoot::putStr(int16_t col, int16_t row, const char *str, uint16_t color) {
    TFT_eSPI &tft = Display->getTFT();
    int16_t x = col * FONT_W;
    int16_t y = row * FONT_H;
    while (*str) {
        tft.drawChar(x, y, static_cast<unsigned char>(*str++),
                     color, TFT_BLUE, 1);
        x += FONT_W;
    }
}

void BiosBoot::putCh(int16_t col, int16_t row, char c, uint16_t color) {
    TFT_eSPI &tft = Display->getTFT();
    tft.drawChar(col * FONT_W, row * FONT_H, static_cast<unsigned char>(c),
                 color, TFT_BLUE, 1);
}

void BiosBoot::fillRow(int16_t row, uint16_t color) {
    TFT_eSPI &tft = Display->getTFT();
    tft.fillRect(0, row * FONT_H, 40 * FONT_W, FONT_H, color);
}
