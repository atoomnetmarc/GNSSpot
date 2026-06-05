/**
 * @file NmeaServer.h
 * @brief NMEA-0183 dual-stack TCP server + mDNS advertisement
 *
 * Streams NMEA sentences to connected TCP clients (IPv4 + IPv6) on port 10110.
 * Advertises via mDNS _nmea-0183._tcp with A + AAAA records.
 * Receives sentences from NmeaDispatcher via onNmeaSentence() callback.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <netinet/in.h>

/// Maximum simultaneous TCP clients
static constexpr int NMEA_MAX_CLIENTS = 10;

/// TCP server port
static constexpr uint16_t NMEA_TCP_PORT = 10110;

/// mDNS service type
static constexpr const char *NMEA_MDNS_SERVICE = "_nmea-0183";
static constexpr const char *NMEA_MDNS_PROTO = "_tcp";

/**
 * @brief Dual-stack (IPv4+IPv6) NMEA-0183 TCP server with mDNS advertisement
 *
 * Internally manages a raw BSD dual-stack socket on ::10110,
 * client tracking (max NMEA_MAX_CLIENTS), and ESPmDNS service registration.
 * Clients are disconnected only on write errors (ECONNRESET/EPIPE/ENOTCONN).
 *
 * Lifecycle:
 *   begin()  — initialize mutex (no-op for now)
 *   start()  — create socket, start server task, register mDNS
 *   stop()   — stop task, close sockets, unregister mDNS
 *
 * Thread safety: onNmeaSentence() runs in NmeaDispatcher task context.
 * Client list is protected by a FreeRTOS mutex.
 */
class NmeaServer {
public:
    NmeaServer();
    ~NmeaServer();

    // Non-copyable, non-movable
    NmeaServer(const NmeaServer &) = delete;
    NmeaServer &operator=(const NmeaServer &) = delete;
    NmeaServer(NmeaServer &&) = delete;
    NmeaServer &operator=(NmeaServer &&) = delete;

    /// Initialize internal state (mutex, client array) and build unique mDNS hostname
    /// @param appName Base name for mDNS hostname (e.g., "GNSSpot" → "gnsspot-A1B2C3")
    void begin(const String &appName);

    /// Start TCP listener + mDNS advertisement
    void start();

    /// Stop TCP listener + mDNS, disconnect all clients
    void stop();

    /// Refresh mDNS service to pick up AAAA record after IPv6 SLAAC completes
    void refreshMdns();

    // --- Configuration toggles ---
    void setTcpEnabled(bool enabled);
    void setMdnsEnabled(bool enabled);
    bool isTcpEnabled() const;
    bool isMdnsEnabled() const;

    // --- NmeaDispatcher callback (runs in dispatcher task context) ---
    void onNmeaSentence(const char *sentence);

    // --- Query methods (for TftStatus M2 + MqttPublisher stats) ---
    int getClientCount() const;
    int getMaxClients() const;
    bool isRunning() const;
    bool hasIpv6Global() const;
    const String &getHostname() const;
    unsigned long getDropCount() const;

private:
    // --- Client tracking ---
    struct ClientInfo {
        int sock = -1;
    };

    ClientInfo mClients[NMEA_MAX_CLIENTS];
    SemaphoreHandle_t mClientMutex = nullptr;

    // --- Last-value NMEA sentence cache (for welcome burst to new clients) ---
    // Updated by onNmeaSentence() in dispatcher task context.
    // When empty, no GPS fix has been received yet — future: fall back to
    // generated no-fix GGA/RMC via sendWelcomeMessage().
    String mLastGga; // e.g., "$GNGGA,123519,...*HH\r\n"
    String mLastRmc; // e.g., "$GNRMC,123519,...*HH\r\n"

    // --- Server state ---
    int mListenSock = -1;
    TaskHandle_t mServerTask = nullptr;
    SemaphoreHandle_t mShutdownComplete = nullptr;
    bool mRunning = false;
    bool mShutdownRequested = false;
    bool mTcpEnabled = true;
    bool mMdnsEnabled = true;
    unsigned long mDropCount = 0;

    String mAppName;
    String mHostname;

    // --- Internal helpers ---
    void buildHostname();
    void createDualStackSocket();
    void closeAllClients();
    void acceptClient();
    void logIpv6Addresses();
    void registerMdns();
    void unregisterMdns();

    int findFreeSlot() const;
    void disconnectClient(int index);

    /// Send cached GGA+RMC to a newly accepted client socket.
    /// Called from acceptClient() under mClientMutex.
    /// Future: when cache is empty, may generate no-fix NMEA sentences.
    void sendWelcomeMessage(int clientSock);

    static void serverTaskFunc(void *pvParameters);
    void serverLoop();
};
