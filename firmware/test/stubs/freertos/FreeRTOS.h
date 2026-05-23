/**
 * @file FreeRTOS.h
 * @brief Minimal FreeRTOS type stubs for host-based testing
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstdint>

// Opaque handle types
using SemaphoreHandle_t = void *;
using TaskHandle_t = void *;
using RingbufHandle_t = void *;

using BaseType_t = int32_t;
using TickType_t = uint32_t;

// Constants
constexpr BaseType_t pdTRUE = 1;
constexpr BaseType_t pdPASS = pdTRUE;
constexpr BaseType_t pdFALSE = 0;
constexpr TickType_t portMAX_DELAY = UINT32_MAX;
