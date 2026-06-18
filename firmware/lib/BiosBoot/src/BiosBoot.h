/**
 * @file BiosBoot.h
 * @brief Retro Award/Phoenix BIOS-style boot animation for GNSSpot
 *
 * Renders a classic 1990s BIOS POST screen on the TFT display during
 * application startup. Runs in a dedicated FreeRTOS task so the rest
 * of setup() (WiFi, GPS, MQTT) initializes in parallel.
 *
 * After the animation completes (~8.5s), the mDone flag is set.
 * Caller (main loop) should then start TftStatus normally.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <TftDisplay.h>

#include <atomic>
#include <functional>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

/**
 * @brief BIOS-style boot animation rendered on a TftDisplay
 *
 * Draws directly on the TFT using the CP437 8×16 font, blue background,
 * white labels, yellow values. Displays real ESP32 chip info, counts up
 * memory in classic "Base Memory: XXX K" style, and shows init status lines.
 *
 * Use begin() to start the FreeRTOS animation task. Call isDone() to
 * check if the animation has completed. After completion, TftStatus can
 * safely take over the display.
 */
class BiosBoot {
public:
    BiosBoot();

    /**
     * @brief Start the boot animation FreeRTOS task
     *
     * The task draws the BIOS POST sequence on the given display.
     * Non-blocking — the task runs in the background.
     *
     * @param display TFT display adapter (must already be initialized)
     * @return true if task created successfully
     */
    bool begin(TftDisplay &display);

    /**
     * @brief Check whether the boot animation has finished
     *
     * @return true when the animation sequence is complete
     */
    bool isDone() const;

    /**
     * @brief Set callback fired when animation finishes (before SPI unlock)
     *
     * Typical use: redraw TftStatus static layout before the refresh
     * task takes over the display again.
     */
    void onDone(std::function<void()> callback) { mOnDone = callback; }

    // Non-copyable, non-movable
    BiosBoot(const BiosBoot &) = delete;
    BiosBoot &operator=(const BiosBoot &) = delete;
    BiosBoot(BiosBoot &&) = delete;
    BiosBoot &operator=(BiosBoot &&) = delete;

private:
    TftDisplay *Display = nullptr;
    TaskHandle_t AnimTask = nullptr;
    std::atomic<bool> Done{false};
    std::function<void()> mOnDone;

    static void animTaskFunc(void *param);
    void animLoop();

    // --- Drawing helpers ---
    static constexpr int16_t FONT_W = 8;
    static constexpr int16_t FONT_H = 16;

    void putStr(int16_t col, int16_t row, const char *str, uint16_t color = TFT_WHITE);
    void putCh(int16_t col, int16_t row, char c, uint16_t color = TFT_WHITE);
    void fillRow(int16_t row, uint16_t color = TFT_BLUE);

    // --- Animation phases ---
    void phaseTitle();
    void phaseCpuInfo(const char *model, uint32_t freq,
                      uint8_t cores, uint16_t revision);
    void phaseMemBase(uint32_t targetK);
    void phaseMemExtended(uint32_t targetK);
    void phaseMemTotal(uint32_t totalK);
    void phaseInitLines();
    void phasePrompt();
};
