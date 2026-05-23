/**
 * @file NmeaRingBuffer.h
 * @brief Thread-safe NMEA ringbuffer adapter over FreeRTOS ringbuf
 *
 * Encapsulates ringbuffer creation, send, receive, and drop counting.
 * The only module that directly touches raw FreeRTOS ringbuffer calls.
 *
 * Thread safety: FreeRTOS ringbuffer is inherently thread-safe.
 * Drop counter is single-producer (gpsTask only), no extra synchronization.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/ringbuf.h>

/**
 * @brief Adapter over the FreeRTOS ringbuffer API for NMEA sentence passing
 *
 * Wraps xRingbufferCreate / xRingbufferSend / xRingbufferReceive /
 * vRingbufferReturnItem, plus an internal drop counter readable
 * via getAndClearDropCount().
 */
class NmeaRingBuffer {
public:
    ~NmeaRingBuffer();

    /// Create the ringbuffer (must be called before send/receive)
    void begin(size_t size = 8192);

    /// Send a NMEA sentence; returns false if buffer full (item dropped)
    bool send(const char *sentence, size_t len);

    /// Receive a sentence; returns nullptr on timeout. Caller must call returnItem() after use
    char *receive(size_t &size, TickType_t timeout);

    /// Return a previously received item to the ringbuffer
    void returnItem(char *item);

    /// Get and atomically clear the internal drop counter
    uint32_t getAndClearDropCount();

    /// True if the underlying ringbuffer handle is valid
    bool isCreated() const;

private:
    RingbufHandle_t mHandle = nullptr;
    uint32_t mDropCount = 0;
};
