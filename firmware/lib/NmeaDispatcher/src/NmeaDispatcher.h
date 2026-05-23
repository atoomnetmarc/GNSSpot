/**
 * @file NmeaDispatcher.h
 * @brief NMEA sentence ringbuffer fan-out dispatcher
 *
 * Single consumer of the GPSParser NMEA ringbuffer. Reads sentences and
 * fans them out to all registered subscriber callbacks synchronously.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <functional>
#include <vector>

class NmeaRingBuffer;

/**
 * @brief Ringbuffer-to-subscriber fan-out dispatcher for NMEA sentences
 *
 * FreeRTOS ringbuffers allow only one consumer. NmeaDispatcher is that
 * consumer — it fans out every sentence to all registered std::function
 * callbacks. Callbacks run synchronously in the dispatcher task context
 * and must be fast/non-blocking.
 */
class NmeaDispatcher {
public:
    using NmeaCallback = std::function<void(const char *sentence)>;

    /// Store ringbuffer reference; must be called before start()
    void begin(NmeaRingBuffer &nmeaRingbuffer);

    /// Register a subscriber callback (thread-safe only before start())
    void subscribe(NmeaCallback callback);

    /// Start the dispatcher FreeRTOS task (resumes ringbuffer consumption)
    void start();

    /// Stop the dispatcher task (suspends ringbuffer consumption)
    void stop();

    /// Number of registered subscribers
    size_t subscriberCount() const;

private:
    NmeaRingBuffer *mRingbuffer = nullptr;
    std::vector<NmeaCallback> mCallbacks;
    TaskHandle_t mTaskHandle = nullptr;
    bool mRunning = false;

    static void dispatcherTask(void *pvParameters);
    void taskLoop();
};
