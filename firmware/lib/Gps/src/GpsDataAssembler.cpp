/**
 * @brief GPS data assembler implementation
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "GpsDataAssembler.h"
#include <cstring>

namespace GpsDataAssembler {

    bool assemble(TinyGPSPlus &gps, GPSData &data) {
        bool anyUpdated = false;

        // Location update
        if (gps.location.isUpdated()) {
            data.Latitude = gps.location.lat();
            data.Longitude = gps.location.lng();
            data.Altitude = gps.altitude.isValid() ? gps.altitude.meters() : -999999.0;
            data.AgeMs = gps.location.age();
            anyUpdated = true;
        }

        // Satellites update + fix type determination
        if (gps.satellites.isUpdated()) {
            data.Satellites = gps.satellites.value();

            if (data.Satellites >= 4) {
                data.FixType = GPSData::GpsFixType::D3;
            } else if (data.Satellites >= 3) {
                data.FixType = GPSData::GpsFixType::D2;
            } else {
                data.FixType = GPSData::GpsFixType::NONE;
            }

            anyUpdated = true;
        }

        // Date update
        if (gps.date.isUpdated()) {
            data.Year = gps.date.year();
            data.Month = gps.date.month();
            data.Day = gps.date.day();
            anyUpdated = true;
        }

        // Time update
        if (gps.time.isUpdated()) {
            data.Hour = gps.time.hour();
            data.Minute = gps.time.minute();
            data.Second = gps.time.second();
            anyUpdated = true;
        }

        // Speed update (km/h)
        if (gps.speed.isUpdated()) {
            data.SpeedKmh = gps.speed.kmph();
            anyUpdated = true;
        }

        // Course update (degrees + cardinal direction)
        if (gps.course.isUpdated()) {
            data.CourseDeg = gps.course.deg();

            // Calculate cardinal direction with bounds checking
            data.CourseCardinal[0] = '\0';
            if (data.CourseDeg >= 0.0f && data.CourseDeg <= 360.0f &&
                data.CourseDeg == data.CourseDeg) { // NaN check
                static const char *cardinalDirections[] = {
                    "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                    "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
                int index = static_cast<int>((data.CourseDeg + 11.25f) / 22.5f);
                if (index < 0) {
                    index = 0;
                }
                if (index > 15) {
                    index = 15;
                }
                strncpy(data.CourseCardinal, cardinalDirections[index], sizeof(data.CourseCardinal) - 1);
                data.CourseCardinal[sizeof(data.CourseCardinal) - 1] = '\0';
            }

            anyUpdated = true;
        }

        return anyUpdated;
    }

} // namespace GpsDataAssembler
