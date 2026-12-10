/**
 * @brief GPS data structure
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>

struct GPSData {
    enum class GpsFixType { NONE,
                            D2,
                            D3 };

    GpsFixType FixType = GpsFixType::NONE;
    float Pdop = -1.0F;      // Position DOP (unitless, from GNGSA field 15) - -1 = invalid
    float Hdop = -1.0F;      // Horizontal DOP (unitless, from GNGSA field 16) - -1 = invalid
    float Vdop = -1.0F;      // Vertical DOP (unitless, from GNGSA field 17) - -1 = invalid
    uint8_t Satellites = 0;
    uint16_t Year = 0;
    uint8_t Month = 0, Day = 0;
    uint8_t Hour = 0, Minute = 0, Second = 0;
    double Latitude = -999999.0;
    double Longitude = -999999.0;
    double Altitude = -999999.0; // Meters
    bool Valid = false;
    unsigned long AgeMs = ULONG_MAX;

    // Speed and course data from TinyGPS++
    float SpeedKmh = 0.0F;       // Speed in km/h
    float CourseDeg = 0.0F;      // Course in degrees
    char CourseCardinal[8] = ""; // Cardinal direction (SSE, NNW, etc.)

    // Fix type name: "3D", "2D" or "NoFix"
    static const char *getFixTypeName(GpsFixType fixType) {
        switch (fixType) {
            case GpsFixType::D3:
                return "3D";
            case GpsFixType::D2:
                return "2D";
            default:
                return "NoFix";
        }
    }

    // DOP Rating helper (unitless values)
    static const char *getDopRating(float dop) {
        if (dop < 0.0F) {
            return "-";
        }
        if (dop < 1.0F) {
            return "Ideal";
        }
        if (dop < 2.0F) {
            return "Excellent";
        }
        if (dop < 5.0F) {
            return "Good";
        }
        if (dop < 10.0F) {
            return "Moderate";
        }
        if (dop < 20.0F) {
            return "Fair";
        }
        return "Poor";
    }
};