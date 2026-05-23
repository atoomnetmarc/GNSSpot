/**
 * @brief GPS parser
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <GpsData.h>
#include <GpsDataHub.h>
#include <NmeaRingBuffer.h>
#include <TinyGPSPlus.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace GPSParser {

    /**
     * @brief Parameters struct for gpsTask (dependency injection)
     */
    struct GpsTaskParams {
        GPSDataHub *GpsHub;
        NmeaRingBuffer *NmeaRingbuffer;

        GpsTaskParams(GPSDataHub *hub, NmeaRingBuffer *ringbuffer)
            : GpsHub(hub), NmeaRingbuffer(ringbuffer) {}
    };

    /**
     * @brief GPS parsing task function
     *
     * Reads NMEA data from Serial2, parses it using TinyGPSPlus,
     * extracts GPS data, and publishes to GPSDataHub for subscribers.
     *
     * @param pvParameters Pointer to GpsTaskParams struct
     */
    void gpsTask(void *pvParameters);

}