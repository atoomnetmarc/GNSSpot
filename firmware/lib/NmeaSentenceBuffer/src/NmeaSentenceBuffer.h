/**
 * @file NmeaSentenceBuffer.h
 * @brief NMEA sentence buffering with \\r\\n detection and overflow tracking
 *
 * Pure char-in/char-out state machine. No FreeRTOS or Arduino dependency.
 * Host-testable without stubs.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstddef>
#include <cstdint>

/**
 * @brief Buffers incoming NMEA characters and detects complete sentences
 *
 * Encapsulates the 128-byte char buffer and \\r\\n detection previously
 * embedded in gpsTask. feed() returns a pointer to the completed
 * sentence (null-terminated, \\r/\\n stripped), valid until the next
 * feed() call.
 *
 * Sentence detection reproduces GpsParser.cpp:103 exactly:
 * - \\n always triggers completion
 * - Bare \\r triggers completion (\\r\\n double-fire guard: \\r is ignored
 *   when preceded by \\n)
 */
class NmeaSentenceBuffer {
public:
    static constexpr size_t BUFFER_SIZE = 128;

    /// Initialize buffer state (reset index, clear overflow counter)
    void begin();

    /**
     * @brief Feed one character into the buffer
     *
     * @param c Character to feed
     * @return Pointer to null-terminated cleaned sentence, or nullptr if
     *         no complete sentence yet. Pointer is valid until the next
     *         feed() or reset() call.
     */
    const char *feed(char c);

    /// Reset buffer index (e.g., after Serial2 hotplug reconnection)
    void reset();

    /// Number of buffer overflows since last clearOverflowCount()
    size_t overflowCount() const;

    /// Clear the overflow counter
    void clearOverflowCount();

private:
    char mBuffer[BUFFER_SIZE];
    uint8_t mBufferIndex = 0;
    size_t mOverflowCount = 0;
};
