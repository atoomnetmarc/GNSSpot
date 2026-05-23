/**
 * @file NmeaSentenceBuffer.cpp
 * @brief Implementation of NMEA sentence buffering
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaSentenceBuffer.h"
#include <cstring>

void NmeaSentenceBuffer::begin() {
    mBufferIndex = 0;
    mOverflowCount = 0;
}

const char *NmeaSentenceBuffer::feed(char c) {
    if (mBufferIndex < BUFFER_SIZE - 1) {
        mBuffer[mBufferIndex++] = c;

        // Sentence detection: \n always, \r only if not preceded by \n
        // (reproduces GpsParser.cpp:103 exactly)
        if (c == '\n' || (c == '\r' && mBufferIndex > 1 && mBuffer[mBufferIndex - 2] != '\n')) {
            // Null-terminate the sentence
            mBuffer[mBufferIndex] = '\0';

            // Strip trailing \n and \r characters
            int cleanLen = mBufferIndex;
            while (cleanLen > 0 && (mBuffer[cleanLen - 1] == '\n' || mBuffer[cleanLen - 1] == '\r')) {
                mBuffer[cleanLen - 1] = '\0';
                cleanLen--;
            }

            mBufferIndex = 0;
            return mBuffer;
        }

        return nullptr;
    }

    // Buffer overflow — discard and track
    mOverflowCount++;
    mBufferIndex = 0;
    return nullptr;
}

void NmeaSentenceBuffer::reset() {
    mBufferIndex = 0;
}

size_t NmeaSentenceBuffer::overflowCount() const {
    return mOverflowCount;
}

void NmeaSentenceBuffer::clearOverflowCount() {
    mOverflowCount = 0;
}
