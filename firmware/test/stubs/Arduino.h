/**
 * @file Arduino.h
 * @brief Minimal Arduino stub for host-based testing
 *
 * Provides only the types and includes needed by the firmware modules
 * under test. Not a full Arduino compatibility layer.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cctype>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Minimal String class stub — supports construction, copy, concatenation,
// and c_str() for testing modules that build topic strings
class String {
public:
    String() { mBuf[0] = '\0'; }
    String(const char *s) {
        if (s) {
            std::strncpy(mBuf, s, kCapacity - 1);
            mBuf[kCapacity - 1] = '\0';
        } else {
            mBuf[0] = '\0';
        }
    }
    String(const String &other) {
        std::strncpy(mBuf, other.mBuf, kCapacity - 1);
        mBuf[kCapacity - 1] = '\0';
    }
    String &operator=(const String &other) {
        if (this != &other) {
            std::strncpy(mBuf, other.mBuf, kCapacity - 1);
            mBuf[kCapacity - 1] = '\0';
        }
        return *this;
    }

    String operator+(const char *rhs) const {
        String result(*this);
        std::strncat(result.mBuf, rhs, kCapacity - 1 - std::strlen(result.mBuf));
        return result;
    }

    bool isEmpty() const { return mBuf[0] == '\0'; }
    const char *c_str() const { return mBuf; }
    int length() const { return static_cast<int>(std::strlen(mBuf)); }

private:
    static constexpr size_t kCapacity = 128;
    char mBuf[kCapacity];
};
