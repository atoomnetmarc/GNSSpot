/**
 * @brief GPS data hub for event-driven latest-value distribution
 *
 * Uses FreeRTOS task notifications to notify subscribers when new GPS data arrives.
 * Only the latest GPSData is stored; older values are overwritten.
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "GpsData.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <vector>

class GPSDataHub {
public:
    void begin();
    void publish(const GPSData &data);
    void subscribe(TaskHandle_t task);
    GPSData getLatestData();

private:
    GPSData latestData;
    SemaphoreHandle_t mutex;
    std::vector<TaskHandle_t> subscribers;
};
