/**
 * @brief GPS Configuration
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "GpsConfig.h"
#include "esp_log.h"
#include <Arduino.h>

static const char *tag = "GPSConfig";

namespace GPSConfig {

    String calculateChecksum(const String &command) {
        uint8_t checksum = 0;

        // XOR all characters between '$' and '*' (excluding both)
        for (size_t i = 0; i < command.length(); i++) {
            checksum ^= command.charAt(i);
        }

        // Convert to two-digit hex string
        String checksumStr = String(checksum, HEX);
        // Convert to uppercase and ensure two digits
        checksumStr.toUpperCase();
        if (checksumStr.length() == 1) {
            checksumStr = "0" + checksumStr;
        }

        return checksumStr;
    }

    void sendNMEACmd(const String &command) {
        String fullCommand = "$" + command + "*" + calculateChecksum(command);
        GNSS_SERIAL.println(fullCommand);
        GNSS_SERIAL.flush();
        ESP_LOGD(tag, "Sent: %s", fullCommand.c_str());
        delay(200);
    }

    int detectCurrentBaudRate() {
        ESP_LOGI(tag, "Detecting current GPS module baud rate...");

        // Common U-blox default baud rates to try
        const int baudRates[] = {9600, 115200};
        const int numBaudRates = sizeof(baudRates) / sizeof(baudRates[0]);

        for (int i = 0; i < numBaudRates; i++) {
            int currentBaud = baudRates[i];

            ESP_LOGD(tag, "Trying to detect at %d baud...", currentBaud);

            // Set GNSS serial port to current baud rate for testing
            GNSS_SERIAL.end();
            GNSS_SERIAL.setRxBufferSize(2048);
            GNSS_SERIAL.begin(currentBaud, SERIAL_8N1, GNSS_UART_RX, GNSS_UART_TX);

            // Try to read data for 3 seconds to see if we get NMEA data
            unsigned long startTime = millis();
            bool foundData = false;

            while (millis() - startTime < 3000) {
                if (GNSS_SERIAL.available()) {
                    char c = GNSS_SERIAL.read();
                    // Look for NMEA sentence start character
                    if (c == '$') {
                        foundData = true;
                        break;
                    }
                }
            }

            if (foundData) {
                ESP_LOGI(tag, "Current baud rate detected: %d", currentBaud);
                return currentBaud;
            }

            ESP_LOGD(tag, "No data detected at %d baud, trying next...", currentBaud);
        }

        ESP_LOGW(tag, "Could not detect current baud rate. Defaulting to 9600.");
        return 9600; // Default fallback
    }

    bool tryConfigureBaud(int fromBaud, int toBaud) {
        ESP_LOGI(tag, "Attempting to change from %d to %d baud...", fromBaud, toBaud);

        GNSS_SERIAL.flush();

        // Set GNSS serial port to source baud rate
        GNSS_SERIAL.end();
        GNSS_SERIAL.setRxBufferSize(2048);
        GNSS_SERIAL.begin(fromBaud, SERIAL_8N1, GNSS_UART_RX, GNSS_UART_TX);
        delay(200); // Wait for esp32 to configure baud

        // Use U-blox PUBX,41 command for baud rate configuration
        String baudCommand;
        baudCommand = "PUBX,41,1,0007,0003," + String(toBaud) + ",0";

        sendNMEACmd(baudCommand);

        // Switch GNSS serial port to target baud rate
        GNSS_SERIAL.end();
        GNSS_SERIAL.setRxBufferSize(2048);
        GNSS_SERIAL.begin(toBaud, SERIAL_8N1, GNSS_UART_RX, GNSS_UART_TX);

        ESP_LOGI(tag, "Switched to %d baud, waiting for response...", toBaud);

        // Try to read data for 2 seconds to verify communication
        unsigned long startTime = millis();
        bool foundData = false;

        while (millis() - startTime < 2000) {
            if (GNSS_SERIAL.available()) {
                char c = GNSS_SERIAL.read();
                // Look for NMEA sentence start character
                if (c == '$') {
                    ESP_LOGI(tag, "Received NMEA data at %d baud - configuration successful!", toBaud);
                    foundData = true;
                    break;
                }
            }
        }

        return foundData;
    }

    int configureGPSBaud() {
        ESP_LOGI(tag, "Configuring U-blox GPS module for 115200 baud...");

        // First, try to detect the current baud rate
        int currentBaud = detectCurrentBaudRate();
        int workingBaud = currentBaud; // Keep track of what we know works

        // If we detected a working baud rate and it's not already 115200, try to change
        if (currentBaud != 115200) {
            bool success = tryConfigureBaud(currentBaud, 115200);

            if (success) {
                ESP_LOGI(tag, "Successfully configured GPS module from %d to 115200 baud", currentBaud);
                workingBaud = 115200; // Update working baud rate
            } else {
                ESP_LOGE(tag, "Failed to configure from %d to 115200 baud", currentBaud);
                ESP_LOGW(tag, "Falling back to working baud rate: %d", currentBaud);
                // Switch back to the baud rate we know works
                GNSS_SERIAL.end();
                GNSS_SERIAL.setRxBufferSize(2048);
                GNSS_SERIAL.begin(currentBaud, SERIAL_8N1, GNSS_UART_RX, GNSS_UART_TX);
                workingBaud = currentBaud;
            }
        } else {
            ESP_LOGI(tag, "Module is already at 115200 baud - no configuration needed.");
        }

        // Final verification - check if we have data at our working baud rate
        ESP_LOGI(tag, "Verifying communication at %d baud...", workingBaud);
        unsigned long startTime = millis();
        bool foundData = false;

        while (millis() - startTime < 3000) {
            if (GNSS_SERIAL.available()) {
                char c = GNSS_SERIAL.read();
                if (c == '$') {
                    ESP_LOGI(tag, "Found NMEA data at %d baud - communication verified!", workingBaud);
                    foundData = true;
                    break;
                }
            }
        }

        if (!foundData) {
            ESP_LOGW(tag, "No NMEA data detected at %d baud.", workingBaud);
            ESP_LOGW(tag, "The module may not be responding or there may be a connection issue.");
            ESP_LOGW(tag, "Continuing with %d baud, but GPS data may not be available.", workingBaud);
        } else {
            ESP_LOGI(tag, "GPS module successfully configured and working at %d baud.", workingBaud);

            // Configure all supported NMEA sentences
            ESP_LOGI(tag, "Configuring all supported NMEA sentences...");
            bool sentencesConfigured = configureSentences();

            if (sentencesConfigured) {
                ESP_LOGI(tag, "All supported NMEA sentences configured.");
            }
        }

        ESP_LOGI(tag, "GPS configuration complete.");
        return workingBaud;
    }

    bool configureSentences() {
        ESP_LOGI(tag, "Sending NMEA sentence configuration commands...");

        // Configure all supported NMEA sentences using U-blox PUBX,40 commands
        static constexpr const char *kNmeaSentences[] = {
            "DTM",
            "GBS",
            "GGA",
            "GLL",
            "GNS",
            "GRS",
            "GSA",
            "GST",
            "GSV",
            "RMC",
            "TXT",
            "VTG",
            "ZDA",
        };
        for (const char *sentence : kNmeaSentences) {
            sendNMEACmd(String("PUBX,40,") + sentence + ",0,1,0,0,0,0");
        }

        ESP_LOGI(tag, "NMEA sentence configuration commands sent.");
        return true;
    }

} // namespace GPSConfig