/**
 * @file semphr.h
 * @brief Minimal FreeRTOS semaphore stubs for host-based testing
 *
 * Mutex operations are no-ops — sufficient for single-threaded host tests.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "FreeRTOS.h"

inline SemaphoreHandle_t xSemaphoreCreateMutex() {
    // Return non-null sentinel; tests check begin() was called
    return reinterpret_cast<SemaphoreHandle_t>(1);
}

inline BaseType_t xSemaphoreTake(SemaphoreHandle_t, TickType_t) {
    return pdTRUE;
}

inline BaseType_t xSemaphoreGive(SemaphoreHandle_t) {
    return pdTRUE;
}
