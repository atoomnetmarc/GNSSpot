/**
 * @file TftDisplay.h
 * @brief Low-level TFT display hardware adapter for ILI9341 via TFT_eSPI
 *
 * Owns TFT_eSPI instance, SPI bus, and double-buffer sprite.
 * All drawing is done directly on the sprite by callers via getSprite().
 * Call pushSprite() to flush the sprite to the display.
 *
 * Provides cooperative SPI bus locking via tryLock()/unlock() to prevent
 * concurrent access between the TftStatus render task and screenshot reads.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <TFT_eSPI.h>

#include <atomic>

/**
 * @brief Low-level hardware adapter for ILI9341 TFT display
 *
 * Wraps TFT_eSPI initialization, backlight PWM control via ESP32 ledc,
 * and double-buffered rendering via TFT_eSprite. Owns the TFT_eSPI and
 * sprite instances internally. Callers draw on the sprite, then call
 * pushSprite() to present.
 *
 * SPI bus is shared between TftStatus render task (FreeRTOS, periodic)
 * and screenshot reads (async HTTP callback, sporadic). Use tryLock()
 * before any SPI operation and unlock() afterwards. If tryLock() returns
 * false, the caller should skip this cycle and retry later.
 */
class TftDisplay {
public:
    TftDisplay();

    /**
     * @brief Initialize display hardware and create sprite buffer
     * @return true if initialization successful, false otherwise
     */
    bool begin();

    /**
     * @brief Set backlight brightness
     * @param brightness 0 (off) to 255 (full), 8-bit PWM via ledc
     */
    void setBacklight(uint8_t brightness);

    /**
     * @brief Get the TFT_eSPI instance (for direct hardware access if needed)
     * @return TFT_eSPI& Reference to the TFT instance
     */
    TFT_eSPI &getTFT();

    /**
     * @brief Create (or recreate) the sprite buffer for double-buffered rendering
     * @param w Width in pixels
     * @param h Height in pixels
     * @return true if allocation succeeded, false if out of memory
     */
    bool createSprite(int16_t w, int16_t h);

    /**
     * @brief Get the sprite used for double-buffered rendering
     * @return TFT_eSprite& Reference to the sprite
     */
    TFT_eSprite &getSprite();

    /**
     * @brief Push the sprite buffer to the display at the given position
     * @param x Left coordinate on display (default 0)
     * @param y Top coordinate on display (default 0)
     */
    void pushSprite(int32_t x = 0, int32_t y = 0);

    /**
     * @brief Try to acquire exclusive SPI bus access (non-blocking)
     * @return true if lock acquired, false if busy (caller should skip/retry)
     */
    bool tryLock();

    /**
     * @brief Acquire exclusive SPI bus access, blocking with brief polling
     * @param timeoutMs Maximum wait in milliseconds (0 = indefinite)
     * @return true if lock acquired, false on timeout
     */
    bool lock(uint32_t timeoutMs = 5000);

    /**
     * @brief Release exclusive SPI bus access
     */
    void unlock();

    // Non-copyable, non-movable
    TftDisplay(const TftDisplay &) = delete;
    TftDisplay &operator=(const TftDisplay &) = delete;
    TftDisplay(TftDisplay &&) = delete;
    TftDisplay &operator=(TftDisplay &&) = delete;

private:
    TFT_eSPI Tft;
    TFT_eSprite Sprite;
    bool Initialized;
    std::atomic<bool> mBusy{false};

    static constexpr uint32_t BACKLIGHT_FREQ = 5000;
    static constexpr uint8_t BACKLIGHT_RESOLUTION = 8;
    static constexpr int BACKLIGHT_PIN = 33;
};
