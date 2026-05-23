/**
 * @file NmeaRingBuffer.cpp
 * @brief Thread-safe NMEA ringbuffer adapter — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaRingBuffer.h"

NmeaRingBuffer::~NmeaRingBuffer() {
    if (mHandle != nullptr) {
        vRingbufferDelete(mHandle);
        mHandle = nullptr;
    }
}

void NmeaRingBuffer::begin(size_t size) {
    if (mHandle != nullptr) {
        return; // Already created
    }
    mHandle = xRingbufferCreate(size, RINGBUF_TYPE_NOSPLIT);
}

bool NmeaRingBuffer::send(const char *sentence, size_t len) {
    if (mHandle == nullptr) {
        return false;
    }
    if (xRingbufferSend(mHandle, sentence, len, 0) != pdTRUE) {
        mDropCount++;
        return false;
    }
    return true;
}

char *NmeaRingBuffer::receive(size_t &size, TickType_t timeout) {
    if (mHandle == nullptr) {
        size = 0;
        return nullptr;
    }
    return static_cast<char *>(xRingbufferReceive(mHandle, &size, timeout));
}

void NmeaRingBuffer::returnItem(char *item) {
    if (mHandle != nullptr && item != nullptr) {
        vRingbufferReturnItem(mHandle, item);
    }
}

uint32_t NmeaRingBuffer::getAndClearDropCount() {
    uint32_t count = mDropCount;
    mDropCount = 0;
    return count;
}

bool NmeaRingBuffer::isCreated() const {
    return mHandle != nullptr;
}
