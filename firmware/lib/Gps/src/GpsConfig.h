/**
 * @brief GPS Configuration
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>

namespace GPSConfig {
    /**
     * @brief Calculate NMEA checksum for a command string
     *
     * Calculates XOR checksum between '$' and '*' characters.
     * Returns checksum as two-character hex string.
     *
     * @param command The command string (without $ and *checksum)
     * @return String containing two-digit hex checksum
     */
    String calculateChecksum(const String &command);

    /**
     * @brief Send NMEA command with proper checksum
     *
     * Formats and sends a complete NMEA command with checksum.
     * Automatically adds $ prefix, *checksum, and CRLF.
     *
     * @param command The command without $ prefix and checksum
     */
    void sendNMEACmd(const String &command);

    /**
     * @brief Configure U-blox GPS module baud rate
     *
     * Detects current baud rate and configures module to 115200 baud if needed.
     * Handles fallback to working baud rate if configuration fails.
     *
     * @return int The working baud rate after configuration
     */
    int configureGPSBaud();

    /**
     * @brief Configure U-blox NMEA sentences output
     *
     * Configures the module to only send specific NMEA sentences.
     * Currently configured for GGA and RMC only to reduce data traffic.
     *
     * @return true if configuration commands were sent successfully
     */
    bool configureSentences();
}