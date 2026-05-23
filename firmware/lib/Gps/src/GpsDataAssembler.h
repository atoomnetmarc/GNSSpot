/**
 * @brief GPS data assembler — pure function extracting GPSData from TinyGPSPlus
 *
 * Separates data assembly from I/O concerns (Serial2 reading, ringbuffer,
 * PPS clock sync, hotplug). Testable on host with recorded NMEA sentences.
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <GpsData.h>
#include <TinyGPSPlus.h>

/**
 * @brief Pure-function GPS data extraction from a TinyGPSPlus instance
 *
 * Merges updated fields from the gps object into the persistent data struct.
 * Fields that did not update this cycle retain their previous values.
 * DOP values are NOT extracted here — they require persistent TinyGPSCustom
 * objects that live in the caller (gpsTask).
 *
 * Caller merges DOP values afterward and handles all side effects
 * (logging, publishing to GPSDataHub).
 */
namespace GpsDataAssembler {

    /**
     * @brief Assemble GPS data from a TinyGPSPlus instance into persistent storage
     *
     * Reads all isUpdated() flags from gps and merges updated fields into data.
     * Non-updated fields retain their previous values from prior cycles.
     *
     * @param gps   TinyGPSPlus instance that has been fed NMEA characters
     * @param data  Persistent GPSData struct to merge updated fields into
     * @return      true if any field was updated this cycle
     */
    bool assemble(TinyGPSPlus &gps, GPSData &data);

} // namespace GpsDataAssembler
