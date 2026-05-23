/**
 * @file task.h
 * @brief Minimal FreeRTOS task notification stubs for host-based testing
 *
 * Tracks xTaskNotify calls so tests can assert subscriber notification.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "FreeRTOS.h"

/// Sentinel value meaning "no action" for eNotifyAction
constexpr int eSetValueWithOverwrite = 0;

/// Global counters for test assertions
extern int g_xTaskNotifyCallCount;
extern TaskHandle_t g_xTaskNotifyLastTask;

inline BaseType_t xTaskNotify(TaskHandle_t task, uint32_t, int) {
    ++g_xTaskNotifyCallCount;
    g_xTaskNotifyLastTask = task;
    return pdPASS;
}
