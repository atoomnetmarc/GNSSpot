/**
 * @brief GPS data hub implementation
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "GpsDataHub.h"
#include "esp_log.h"

static const char *tag = "GPSDataHub";

void GPSDataHub::begin() {
    mutex = xSemaphoreCreateMutex();
}

void GPSDataHub::publish(const GPSData &data) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    latestData = data;
    xSemaphoreGive(mutex);

    for (auto subscriber : subscribers) {
        xTaskNotify(subscriber, 0, eSetValueWithOverwrite);
    }
}

void GPSDataHub::subscribe(TaskHandle_t task) {
    subscribers.push_back(task);
}

GPSData GPSDataHub::getLatestData() {
    GPSData data;
    xSemaphoreTake(mutex, portMAX_DELAY);
    data = latestData;
    xSemaphoreGive(mutex);
    return data;
}
