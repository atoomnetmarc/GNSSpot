/**
 * @file NmeaDispatcher.cpp
 * @brief NMEA sentence ringbuffer fan-out dispatcher — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaDispatcher.h"
#include "NmeaRingBuffer.h"
#include <esp_log.h>

static const char *TAG = "NmeaDispatcher";

void NmeaDispatcher::begin(NmeaRingBuffer &nmeaRingbuffer) {
    mRingbuffer = &nmeaRingbuffer;
    ESP_LOGI(TAG, "Ringbuffer set (%p)", mRingbuffer);
}

void NmeaDispatcher::subscribe(NmeaCallback callback) {
    mCallbacks.push_back(std::move(callback));
    ESP_LOGI(TAG, "Subscriber added (total: %u)", static_cast<unsigned>(mCallbacks.size()));
}

void NmeaDispatcher::start() {
    if (mRunning) {
        return;
    }
    if (!mRingbuffer) {
        ESP_LOGE(TAG, "No ringbuffer — call begin() first");
        return;
    }
    if (mCallbacks.empty()) {
        ESP_LOGW(TAG, "No subscribers registered — starting anyway");
    }

    mRunning = true;
    BaseType_t ret = xTaskCreate(
        dispatcherTask,
        "nmeaDisp",
        3072,
        this,
        2,
        &mTaskHandle);

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Task creation failed");
        mRunning = false;
        mTaskHandle = nullptr;
    } else {
        ESP_LOGI(TAG, "Dispatcher task started");
    }
}

void NmeaDispatcher::stop() {
    if (!mRunning) {
        return;
    }
    mRunning = false;

    if (mTaskHandle) {
        // Give the task a moment to notice mRunning == false
        vTaskDelay(pdMS_TO_TICKS(50));
        vTaskDelete(mTaskHandle);
        mTaskHandle = nullptr;
    }
    ESP_LOGI(TAG, "Dispatcher stopped");
}

size_t NmeaDispatcher::subscriberCount() const {
    return mCallbacks.size();
}

void NmeaDispatcher::dispatcherTask(void *pvParameters) {
    auto *self = static_cast<NmeaDispatcher *>(pvParameters);
    self->taskLoop();
    vTaskDelete(nullptr);
}

void NmeaDispatcher::taskLoop() {
    ESP_LOGI(TAG, "Task loop entered");
    while (mRunning) {
        size_t itemSize = 0;
        char *sentence = mRingbuffer->receive(itemSize, pdMS_TO_TICKS(100));

        if (sentence != nullptr) {
            // Fan-out to all subscribers synchronously
            for (auto &cb : mCallbacks) {
                cb(sentence);
            }
            mRingbuffer->returnItem(sentence);
        }
    }
    ESP_LOGI(TAG, "Task loop exited");
}
