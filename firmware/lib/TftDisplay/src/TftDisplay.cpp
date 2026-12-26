/**
 * @file TftDisplay.cpp
 * @brief Implementation of TftDisplay hardware adapter
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "TftDisplay.h"

#include <Arduino.h>
#include <esp_log.h>

static const char *tag = "TftDisplay";

TftDisplay::TftDisplay()
    : Tft(), Sprite(&Tft), Initialized(false) {
}

bool TftDisplay::begin() {
    ESP_LOGI(tag, "Initializing TFT display (ILI9341)...");

    Tft.init();
    Tft.setRotation(1);

    // Configure backlight PWM
    ledcAttach(BACKLIGHT_PIN, BACKLIGHT_FREQ, BACKLIGHT_RESOLUTION);
    setBacklight(128);

    Tft.fillScreen(TFT_BLUE);

    // Full-screen 16-bit sprite = 320×240×2 = 153KB - won't fit in ~78KB free DRAM.
    // Callers create a smaller sprite on demand via createContentSprite() for partial updates.
    // Static content is drawn directly on the TFT, because it does not flicker.

    Initialized = true;

    ESP_LOGI(tag, "TFT display initialized — %dx%d, rotation %d",
             Tft.width(), Tft.height(), Tft.getRotation());

    return true;
}

void TftDisplay::setBacklight(uint8_t brightness) {
    ledcWrite(BACKLIGHT_PIN, brightness);
}

bool TftDisplay::createSprite(int16_t w, int16_t h) {
    if (!Initialized) {
        ESP_LOGW(tag, "createSprite called before begin()");
        return false;
    }

    // Delete existing sprite if any
    Sprite.deleteSprite();

    void *ptr = Sprite.createSprite(w, h);
    if (!ptr) {
        ESP_LOGE(tag, "Sprite allocation failed: %dx%d (%d bytes)", w, h, w * h * 2);
        return false;
    }

    return true;
}

TFT_eSPI &TftDisplay::getTFT() {
    return Tft;
}

TFT_eSprite &TftDisplay::getSprite() {
    return Sprite;
}

void TftDisplay::pushSprite(int32_t x, int32_t y) {
    if (!Initialized) {
        return;
    }
    Sprite.pushSprite(x, y);
}

bool TftDisplay::tryLock() {
    bool expected = false;
    return mBusy.compare_exchange_strong(expected, true, std::memory_order_acq_rel,
                                         std::memory_order_acquire);
}

bool TftDisplay::lock(uint32_t timeoutMs) {
    uint32_t start = millis();
    while (!tryLock()) {
        if (timeoutMs > 0 && (millis() - start) >= timeoutMs) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(5)); // Yield to other tasks while waiting
    }
    return true;
}

void TftDisplay::unlock() {
    mBusy.store(false, std::memory_order_release);
}
