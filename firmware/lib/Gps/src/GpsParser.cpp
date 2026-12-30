/**
 * @brief GPS parser
 *
 * @copyright 2025-2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "GpsParser.h"
#include "GpsConfig.h"
#include "GpsDataAssembler.h"
#include "esp_log.h"
#include <NmeaSentenceBuffer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <chrono>
#include <sys/time.h>

static const char *tag = "GPS";

// PPS (Pulse Per Second) — GPIO4 interrupt captures system time
static volatile uint64_t lastPpsTime = 0;
static volatile bool ppsAvailable = false;

// RTC two-phase discipline
static bool rtcSynced = false;
static unsigned long lastFullSyncCheck = 0;
static constexpr unsigned long FullSyncIntervalMs = 60000;
static constexpr long PpsCorrectionThresholdUs = 1000;

// A position older than this is not a live fix; TinyGPSPlus never invalidates it
static constexpr uint32_t FixTimeoutMs = 5000;

static void IRAM_ATTR ppsIsr() {
    lastPpsTime = esp_timer_get_time();
    ppsAvailable = true;
}

/// GPS date and time (UTC) as Unix time. Not mktime(): that uses the configured timezone.
static time_t gpsUnixTime(TinyGPSPlus &gps) {
    const std::chrono::sys_days day = std::chrono::year(gps.date.year()) / gps.date.month() / gps.date.day();
    return static_cast<time_t>(day.time_since_epoch().count()) * 86400 +
           gps.time.hour() * 3600 + gps.time.minute() * 60 + gps.time.second();
}

/// Unix time of the second that started with the last PPS pulse.
/// The module sends the NMEA time of a second after its pulse, so the time received before a pulse is of an earlier second.
static time_t gpsUnixTimeAtPulse(TinyGPSPlus &gps, uint32_t msSincePulse) {
    const uint32_t ageMs = gps.time.age();
    const time_t received = gpsUnixTime(gps);
    return ageMs < msSincePulse ? received : received + 1 + (ageMs - msSincePulse) / 1000;
}

namespace GPSParser {

    void gpsTask(void *pvParameters) {
        GpsTaskParams *params = static_cast<GpsTaskParams *>(pvParameters);
        GPSDataHub *gpsDataHub = params->GpsHub;
        NmeaRingBuffer *nmeaRingbuffer = params->NmeaRingbuffer;
        TinyGPSPlus gps;
        GPSData gpsData;

        // TinyGPSCustom for DOP values from GSA sentences
        // Multiple talker IDs: u-blox modules use GN (NMEA 4.10+) or per-constellation
        // prefixes GP/GL/GA/GB (NMEA 4.0) depending on protocol version and configuration
        TinyGPSCustom pdopCustomGn(gps, "GNGSA", 15);
        TinyGPSCustom hdopCustomGn(gps, "GNGSA", 16);
        TinyGPSCustom vdopCustomGn(gps, "GNGSA", 17);
        TinyGPSCustom pdopCustomGp(gps, "GPGSA", 15);
        TinyGPSCustom hdopCustomGp(gps, "GPGSA", 16);
        TinyGPSCustom vdopCustomGp(gps, "GPGSA", 17);
        TinyGPSCustom pdopCustomGl(gps, "GLGSA", 15);
        TinyGPSCustom hdopCustomGl(gps, "GLGSA", 16);
        TinyGPSCustom vdopCustomGl(gps, "GLGSA", 17);
        TinyGPSCustom pdopCustomGa(gps, "GAGSA", 15);
        TinyGPSCustom hdopCustomGa(gps, "GAGSA", 16);
        TinyGPSCustom vdopCustomGa(gps, "GAGSA", 17);
        TinyGPSCustom pdopCustomGb(gps, "GBGSA", 15);
        TinyGPSCustom hdopCustomGb(gps, "GBGSA", 16);
        TinyGPSCustom vdopCustomGb(gps, "GBGSA", 17);

        // Buffer for complete NMEA sentences
        NmeaSentenceBuffer nmeaBuffer;
        nmeaBuffer.begin();

        // Hotplug detection and reconfiguration variables
        unsigned long lastDataTime = 0;
        unsigned long lastConfigTime = 0;
        const unsigned long NoDataTimeout = 30000;  // 30s no data -> reconfig
        const unsigned long ConfigCooldown = 60000; // 1min between configs

        // Initialize GPS serial and configure baud rate
        GNSS_SERIAL.setRxBufferSize(2048);
        GNSS_SERIAL.begin(9600, SERIAL_8N1, GNSS_UART_RX, GNSS_UART_TX);
        ESP_LOGI(tag, "Initializing GNSS serial port at 9600 baud...");

        // Initialize PPS pin for system clock synchronization
        pinMode(GNSS_UART_PPS, INPUT);
        attachInterrupt(digitalPinToInterrupt(GNSS_UART_PPS), ppsIsr, RISING);
        ESP_LOGI(tag, "PPS input configured on GPIO%d", GNSS_UART_PPS);

        int workingBaud = GPSConfig::configureGPSBaud();
        ESP_LOGI(tag, "Initial configuration complete at %d baud", workingBaud);
        lastDataTime = millis();

        GPSData::GpsFixType lastFixType = GPSData::GpsFixType::NONE;

        while (1) {
            bool dataReceivedThisLoop = false;

            // Read and process incoming GPS characters
            while (GNSS_SERIAL.available() > 0) {
                dataReceivedThisLoop = true;
                lastDataTime = millis();
                char c = GNSS_SERIAL.read();

                const char *sentence = nmeaBuffer.feed(c);

                // Parse with TinyGPSPlus (every char, including terminators)
                gps.encode(c);

                // Forward complete NMEA sentence to ringbuffer
                if (sentence != nullptr && sentence[0] == '$' && strlen(sentence) > 6) {
                    if (nmeaRingbuffer != nullptr) {
                        size_t sentenceLen = strlen(sentence) + 1; // Include null terminator
                        if (!nmeaRingbuffer->send(sentence, sentenceLen)) {
                            // Ringbuffer full — drop counted internally by NmeaRingBuffer
                            static unsigned long lastDropLog = 0;
                            if (millis() - lastDropLog > 10000) {
                                ESP_LOGW(tag, "NMEA ringbuffer full — drops: %lu", nmeaRingbuffer->getAndClearDropCount());
                                lastDropLog = millis();
                            }
                        }
                    }
                }
            }

            // Assemble GPS data from TinyGPSPlus (pure function, host-testable)
            bool dataUpdated = GpsDataAssembler::assemble(gps, gpsData);

            // DOP extraction — TinyGPSCustom objects must stay in gpsTask scope
            // because they track isUpdated() state across calls
            {
                const char *pdopVal = "";
                const char *hdopVal = "";
                const char *vdopVal = "";

                if (pdopCustomGn.isUpdated()) {
                    pdopVal = pdopCustomGn.value();
                    hdopVal = hdopCustomGn.value();
                    vdopVal = vdopCustomGn.value();
                } else if (pdopCustomGp.isUpdated()) {
                    pdopVal = pdopCustomGp.value();
                    hdopVal = hdopCustomGp.value();
                    vdopVal = vdopCustomGp.value();
                } else if (pdopCustomGl.isUpdated()) {
                    pdopVal = pdopCustomGl.value();
                    hdopVal = hdopCustomGl.value();
                    vdopVal = vdopCustomGl.value();
                } else if (pdopCustomGa.isUpdated()) {
                    pdopVal = pdopCustomGa.value();
                    hdopVal = hdopCustomGa.value();
                    vdopVal = vdopCustomGa.value();
                } else if (pdopCustomGb.isUpdated()) {
                    pdopVal = pdopCustomGb.value();
                    hdopVal = hdopCustomGb.value();
                    vdopVal = vdopCustomGb.value();
                }

                if (strlen(pdopVal) > 0) {
                    gpsData.Pdop = atof(pdopVal);
                    gpsData.Hdop = atof(hdopVal);
                    gpsData.Vdop = atof(vdopVal);
                    dataUpdated = true;
                }
            }

            // Log first GPS fix transition
            if (gpsData.FixType != lastFixType && gpsData.FixType != GPSData::GpsFixType::NONE) {
                ESP_LOGI(tag, "GPS fix acquired: %s (%u sats)",
                         gpsData.FixType == GPSData::GpsFixType::D3 ? "3D" : "2D",
                         gpsData.Satellites);
            }
            lastFixType = gpsData.FixType;

            // Publish updated data to GPSDataHub, and the loss of the fix even without new data
            const bool valid = gps.location.isValid() && gps.location.age() < FixTimeoutMs;
            if (dataUpdated || valid != gpsData.Valid) {
                gpsData.Valid = valid;
                gpsDataHub->publish(gpsData);
            }

            // --- PPS RTC Discipline (independent of NMEA time updates) ---
            if (ppsAvailable) {
                uint64_t ppsTime = lastPpsTime; // Atomic snapshot
                ppsAvailable = false;
                uint64_t nowUs = esp_timer_get_time();
                uint64_t elapsedUs = (nowUs > ppsTime) ? (nowUs - ppsTime) : 0;

                if (!rtcSynced) {
                    // Phase 1: Initial absolute-time sync via NMEA+PPS
                    if (gps.date.isValid() && gps.time.isValid()) {
                        time_t sec = gpsUnixTimeAtPulse(gps, elapsedUs / 1000);

                        if (sec > 0) {
                            struct timeval tv;
                            tv.tv_sec = sec;
                            tv.tv_usec = static_cast<suseconds_t>(elapsedUs);
                            if (settimeofday(&tv, nullptr) == 0) {
                                rtcSynced = true;
                                ESP_LOGI(tag, "RTC initialized via PPS (NMEA latency=%llu us)", elapsedUs);
                            }
                        }
                    }
                } else {
                    // Phase 2: PPS-only sub-second discipline
                    struct timeval tv;
                    gettimeofday(&tv, nullptr);

                    long usecError = tv.tv_usec;
                    if (usecError > 500000) {
                        usecError -= 1000000; // Clock runs behind: the edge is the next second
                        tv.tv_sec++;
                    }

                    if (abs(usecError) > PpsCorrectionThresholdUs) {
                        tv.tv_usec = 0; // Align to PPS edge
                        settimeofday(&tv, nullptr);
                        static unsigned long lastCorrectionLog = 0;
                        if (millis() - lastCorrectionLog > 10000) {
                            ESP_LOGI(tag, "PPS discipline: corrected %ld us sub-second drift", usecError);
                            lastCorrectionLog = millis();
                        }
                    }

                    // Periodic full re-sync guard
                    if (millis() - lastFullSyncCheck > FullSyncIntervalMs &&
                        gps.date.isValid() && gps.time.isValid()) {
                        time_t gpsEpoch = gpsUnixTimeAtPulse(gps, elapsedUs / 1000);

                        if (gpsEpoch != tv.tv_sec) {
                            ESP_LOGW(tag, "RTC differs from GPS time, triggering full re-sync");
                            rtcSynced = false;
                        }
                        lastFullSyncCheck = millis();
                    }
                }
            }

            // Hotplug detection: if no data for extended period, attempt reconfiguration
            if (millis() - lastDataTime > NoDataTimeout &&
                millis() - lastConfigTime > ConfigCooldown) {
                ESP_LOGW(tag, "No GPS data for 30s, attempting reconfiguration...");
                GNSS_SERIAL.end();
                GNSS_SERIAL.setRxBufferSize(2048);
                GNSS_SERIAL.begin(9600, SERIAL_8N1, GNSS_UART_RX, GNSS_UART_TX);
                GPSConfig::configureGPSBaud();
                nmeaBuffer.reset(); // Discard partial sentences after reconnect
                lastConfigTime = millis();
                lastDataTime = millis(); // Reset to avoid immediate re-trigger
                ESP_LOGI(tag, "Reconfiguration complete");
            }

            // Small delay to prevent CPU hogging
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

} // namespace GPSParser
