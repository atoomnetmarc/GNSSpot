/**
 * @file NmeaServer.cpp
 * @brief NMEA-0183 dual-stack TCP server + mDNS — implementation
 *
 * Raw BSD dual-stack socket on ::10110 accepting IPv4 and IPv6 clients
 * via IPV6_V6ONLY=0. Non-blocking I/O, FreeRTOS task for accept
 * management. Clients disconnected only on write errors. ESPmDNS for
 * _nmea-0183._tcp service advertisement.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaServer.h"
#include "Version.h"

#include <ESPmDNS.h>
#include <arpa/inet.h>
#include <cmath>
#include <errno.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static const char *TAG = "NmeaServer";

// Sentinel mark for unconnected client slot
static constexpr int SOCK_NONE = -1;

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

NmeaServer::NmeaServer() {
    for (auto &c : mClients) {
        c.sock = SOCK_NONE;
    }
}

NmeaServer::~NmeaServer() {
    stop();
    if (mClientMutex) {
        vSemaphoreDelete(mClientMutex);
        mClientMutex = nullptr;
    }
    if (mShutdownComplete) {
        vSemaphoreDelete(mShutdownComplete);
        mShutdownComplete = nullptr;
    }
}

void NmeaServer::begin(const String &appName) {
    mAppName = appName;
    buildHostname();

    if (!mClientMutex) {
        mClientMutex = xSemaphoreCreateMutex();
    }
    if (!mShutdownComplete) {
        mShutdownComplete = xSemaphoreCreateBinary();
    }
    ESP_LOGI(TAG, "Initialized (host=%s, tcp=%d, mdns=%d)", mHostname.c_str(), mTcpEnabled, mMdnsEnabled);
}

// ---------------------------------------------------------------------------
// Start / Stop
// ---------------------------------------------------------------------------

void NmeaServer::start() {
    if (mRunning) {
        ESP_LOGW(TAG, "Already running");
        return;
    }

    logIpv6Addresses();

    if (mTcpEnabled) {
        createDualStackSocket();
    }

    if (mMdnsEnabled) {
        registerMdns();
    }

    if (mListenSock >= 0) {
        mRunning = true;
        BaseType_t ret = xTaskCreate(
            serverTaskFunc,
            "nmeaSrv",
            3584,
            this,
            2,
            &mServerTask);

        if (ret != pdPASS) {
            ESP_LOGE(TAG, "Server task creation failed");
            mRunning = false;
        } else {
            ESP_LOGI(TAG, "Server started on ::%u (dual-stack)", NMEA_TCP_PORT);
        }
    } else {
        ESP_LOGI(TAG, "Server started (TCP disabled, mDNS only)");
        mRunning = true;
    }
}

void NmeaServer::stop() {
    if (!mRunning) {
        return;
    }

    // Signal task to shut down gracefully
    mShutdownRequested = true;

    if (mServerTask && mShutdownComplete) {
        // Wait up to 2s for graceful shutdown
        if (xSemaphoreTake(mShutdownComplete, pdMS_TO_TICKS(2000)) == pdTRUE) {
            ESP_LOGI(TAG, "Server task shut down gracefully");
        } else {
            ESP_LOGW(TAG, "Server task shutdown timeout — forcing");
            vTaskDelete(mServerTask);
        }
        mServerTask = nullptr;
    }

    mRunning = false;
    mShutdownRequested = false;

    // Close all sockets
    closeAllClients();
    if (mListenSock >= 0) {
        close(mListenSock);
        mListenSock = SOCK_NONE;
    }

    unregisterMdns();
    ESP_LOGI(TAG, "Server stopped");
}

// ---------------------------------------------------------------------------
// Configuration toggles
// ---------------------------------------------------------------------------

void NmeaServer::setTcpEnabled(bool enabled) {
    if (mTcpEnabled != enabled) {
        ESP_LOGI(TAG, "TCP server %s", enabled ? "enabled" : "disabled");
    }
    mTcpEnabled = enabled;
}

void NmeaServer::setMdnsEnabled(bool enabled) {
    if (mMdnsEnabled != enabled) {
        ESP_LOGI(TAG, "mDNS advertisement %s", enabled ? "enabled" : "disabled");
    }
    mMdnsEnabled = enabled;
}

bool NmeaServer::isTcpEnabled() const {
    return mTcpEnabled;
}

bool NmeaServer::isMdnsEnabled() const {
    return mMdnsEnabled;
}

// ---------------------------------------------------------------------------
// Fallback position
// ---------------------------------------------------------------------------

void NmeaServer::setFallbackPosition(double lat, double lon, double alt) {
    mFbLat = lat;
    mFbLon = lon;
    mFbAlt = alt;

    if (hasFallbackPosition()) {
        ESP_LOGI(TAG, "Fallback position set: %.6f, %.6f, %.1fm", lat, lon, alt);
    } else {
        ESP_LOGI(TAG, "Fallback position cleared");
    }
}

void NmeaServer::setSystemTime(time_t t) {
    if (t == mSystemTime) {
        return; // no change — suppress log spam
    }
    mSystemTime = t;
    if (t > 0) {
        ESP_LOGI(TAG, "System time set for fallback NMEA: %lld", (long long)t);
    } else {
        ESP_LOGI(TAG, "System time cleared — using hardcoded NMEA time");
    }
}

// ---------------------------------------------------------------------------
// NMEA sentence generation (fallback, no-fix)
// ---------------------------------------------------------------------------

/// Convert decimal degrees to NMEA ddmm.mmmmm or dddmm.mmmmm format
/// @param deg   decimal degrees
/// @param buf   output buffer (min 14 chars)
/// @param lon   true = longitude format (dddmm.mmmmm), false = latitude (ddmm.mmmmm)
static void decimalToNmeaCoord(double deg, char *buf, bool lon) {
    double absDeg = std::fabs(deg);
    double minutes = (absDeg - std::floor(absDeg)) * 60.0;
    int degrees = static_cast<int>(std::floor(absDeg));

    if (lon) {
        snprintf(buf, 14, "%03d%08.5f", degrees, minutes);
    } else {
        snprintf(buf, 13, "%02d%08.5f", degrees, minutes);
    }
}

String NmeaServer::nmeaChecksum(const char *sentence) {
    uint8_t cs = 0;
    for (const char *p = sentence + 1; *p && *p != '*'; p++) {
        cs ^= static_cast<uint8_t>(*p);
    }
    char buf[4];
    snprintf(buf, sizeof(buf), "%02X", cs);
    return String(buf);
}

String NmeaServer::generateFallbackGga() const {
    // $GPGGA,hhmmss.ss,ddmm.mmmmm,N,dddmm.mmmmm,E,1,12,0.9,alt,M,46.9,M,,*HH
    char latBuf[14], lonBuf[14];
    decimalToNmeaCoord(mFbLat, latBuf, false);
    decimalToNmeaCoord(mFbLon, lonBuf, true);

    // Use NTP time if available, else hardcoded 000000.000
    char timeStr[12] = "000000.000";
    if (mSystemTime > 0) {
        struct tm *utc = gmtime(&mSystemTime);
        snprintf(timeStr, sizeof(timeStr), "%02d%02d%02d.000",
                 utc->tm_hour, utc->tm_min, utc->tm_sec);
    }

    char sentence[128];
    int altInt = static_cast<int>(std::round(mFbAlt));
    snprintf(sentence, sizeof(sentence),
             "$GPGGA,%s,%s,%c,%s,%c,1,12,0.9,%d,M,46.9,M,,",
             timeStr,
             latBuf, (mFbLat >= 0 ? 'N' : 'S'),
             lonBuf, (mFbLon >= 0 ? 'E' : 'W'),
             altInt);

    String cs = nmeaChecksum(sentence);
    String result = String(sentence) + "*" + cs + "\r\n";
    return result;
}

String NmeaServer::generateFallbackRmc() const {
    // $GPRMC,hhmmss.ss,A,ddmm.mmmmm,N,dddmm.mmmmm,E,0.0,0.0,ddmmyy,,*HH
    char latBuf[14], lonBuf[14];
    decimalToNmeaCoord(mFbLat, latBuf, false);
    decimalToNmeaCoord(mFbLon, lonBuf, true);

    // Use NTP time if available, else hardcoded 000000.000 / 010180
    char timeStr[12] = "000000.000";
    char dateStr[8] = "010180";
    if (mSystemTime > 0) {
        struct tm *utc = gmtime(&mSystemTime);
        snprintf(timeStr, sizeof(timeStr), "%02d%02d%02d.000",
                 utc->tm_hour, utc->tm_min, utc->tm_sec);
        snprintf(dateStr, sizeof(dateStr), "%02d%02d%02d",
                 utc->tm_mday, utc->tm_mon + 1, utc->tm_year % 100);
    }

    char sentence[128];
    snprintf(sentence, sizeof(sentence),
             "$GPRMC,%s,A,%s,%c,%s,%c,0.0,0.0,%s,,",
             timeStr,
             latBuf, (mFbLat >= 0 ? 'N' : 'S'),
             lonBuf, (mFbLon >= 0 ? 'E' : 'W'),
             dateStr);

    String cs = nmeaChecksum(sentence);
    String result = String(sentence) + "*" + cs + "\r\n";
    return result;
}

// ---------------------------------------------------------------------------
// NMEA fix validation helper
// ---------------------------------------------------------------------------

/// Check whether a raw NMEA GGA or RMC sentence reports a valid fix.
/// GGA: field 6 (0-based) = GPS quality, 0=invalid, 1-8=valid
/// RMC: field 1 = status, A=valid, V=warning/invalid
/// @param sentence  raw NMEA sentence starting with '$'
/// @return true if the sentence reports a valid fix
static bool nmeaSentenceHasValidFix(const char *sentence) {
    if (!sentence || sentence[0] != '$') {
        return false;
    }

    // Sentence type at offset 3: $TTSSS,...
    const char *type = sentence + 3;

    if (strncmp(type, "GGA", 3) == 0) {
        // Walk to 6th comma; next field is quality
        const char *p = sentence;
        int comma = 0;
        while (*p && comma < 6) {
            if (*p == ',') {
                comma++;
            }
            p++;
        }
        return (*p >= '1' && *p <= '8'); // GPS quality 1–8 = valid fix
    }

    if (strncmp(type, "RMC", 3) == 0) {
        // Walk to 1st comma; next field is status (A/V)
        const char *p = strchr(sentence, ',');
        if (!p) {
            return false;
        }
        p++; // skip comma
        return (*p == 'A');
    }

    return false; // unknown sentence type
}

// ---------------------------------------------------------------------------
// NmeaDispatcher callback (runs in dispatcher task context)
// ---------------------------------------------------------------------------

void NmeaServer::onNmeaSentence(const char *sentence) {
    if (!mRunning || !mTcpEnabled) {
        return;
    }

    // Quick guard: only process NMEA sentences ($TTSSS,...)
    if (!sentence || sentence[0] != '$') {
        return;
    }

    size_t len = strlen(sentence);
    // Append CR+LF if not already present (NMEA standard)
    char buf[256];
    if (len >= 2 && sentence[len - 2] == '\r' && sentence[len - 1] == '\n') {
        // Already has CR+LF — use as-is
    } else if (len >= 1 && sentence[len - 1] == '\n') {
        // Has LF only — prepend CR
        snprintf(buf, sizeof(buf), "%.*s\r\n", static_cast<int>(len - 1), sentence);
        sentence = buf;
        len = strlen(sentence);
    } else {
        snprintf(buf, sizeof(buf), "%s\r\n", sentence);
        sentence = buf;
        len = strlen(sentence);
    }

    xSemaphoreTake(mClientMutex, portMAX_DELAY);

    // --- Last-value cache: keep latest GGA and RMC for welcome burst ---
    // Only cache sentences that report a valid fix (GGA quality>0, RMC status=A)
    // NMEA sentence format: $TTSSS,... — SSS at offset 3 is the sentence type
    if (nmeaSentenceHasValidFix(sentence)) {
        const char *type = sentence + 3;
        if (strncmp(type, "GGA", 3) == 0) {
            mLastGga = sentence;
        } else if (strncmp(type, "RMC", 3) == 0) {
            mLastRmc = sentence;
        }
    }

    for (auto &client : mClients) {
        if (client.sock < 0) {
            continue;
        }

        ssize_t sent = send(client.sock, sentence, len, 0);
        if (sent < 0) {
            if (errno == ECONNRESET || errno == EPIPE || errno == ENOTCONN) {
                ESP_LOGI(TAG, "Client fd=%d disconnected (send errno=%d)", client.sock, errno);
                close(client.sock);
                client.sock = SOCK_NONE;
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // TCP buffer full, drop this sentence for this client
                mDropCount++;
            }
        }
    }

    xSemaphoreGive(mClientMutex);
}

// ---------------------------------------------------------------------------
// Query methods
// ---------------------------------------------------------------------------

int NmeaServer::getClientCount() const {
    int count = 0;
    for (const auto &c : mClients) {
        if (c.sock >= 0) {
            count++;
        }
    }
    return count;
}

int NmeaServer::getMaxClients() const {
    return NMEA_MAX_CLIENTS;
}

unsigned long NmeaServer::getDropCount() const {
    return mDropCount;
}

bool NmeaServer::isRunning() const {
    return mRunning;
}

bool NmeaServer::hasIpv6Global() const {
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif) {
        return false;
    }

    esp_ip6_addr_t addr;
    return esp_netif_get_ip6_global(netif, &addr) == ESP_OK;
}

// ---------------------------------------------------------------------------
// Dual-stack socket
// ---------------------------------------------------------------------------

void NmeaServer::createDualStackSocket() {
    int sock = socket(AF_INET6, SOCK_STREAM, 0);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket() failed: errno=%d", errno);
        return;
    }

    // IPV6_V6ONLY=0 → dual-stack: accepts IPv4 + IPv6 clients
    int opt = 0;
    if (setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, &opt, sizeof(opt)) < 0) {
        ESP_LOGW(TAG, "setsockopt(IPV6_V6ONLY) failed: errno=%d (may be IPv6-only)", errno);
    }

    // Reuse address for quick restart
    int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in6 addr = {};
    addr.sin6_family = AF_INET6;
    addr.sin6_port = htons(NMEA_TCP_PORT);
    addr.sin6_addr = in6addr_any; // :: — all IPv4/IPv6 interfaces

    if (bind(sock, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "bind() failed: errno=%d", errno);
        close(sock);
        return;
    }

    if (listen(sock, NMEA_MAX_CLIENTS) < 0) {
        ESP_LOGE(TAG, "listen() failed: errno=%d", errno);
        close(sock);
        return;
    }

    // Non-blocking for select()-based accept loop
    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    mListenSock = sock;
    ESP_LOGI(TAG, "Dual-stack socket created on ::%u", NMEA_TCP_PORT);
}

// ---------------------------------------------------------------------------
// Client management
// ---------------------------------------------------------------------------

void NmeaServer::closeAllClients() {
    xSemaphoreTake(mClientMutex, portMAX_DELAY);
    for (auto &c : mClients) {
        if (c.sock >= 0) {
            close(c.sock);
            c.sock = SOCK_NONE;
        }
    }
    xSemaphoreGive(mClientMutex);
}

void NmeaServer::acceptClient() {
    struct sockaddr_in6 clientAddr = {};
    socklen_t addrLen = sizeof(clientAddr);

    int clientSock = accept(mListenSock,
                            reinterpret_cast<struct sockaddr *>(&clientAddr),
                            &addrLen);

    if (clientSock < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            ESP_LOGW(TAG, "accept() error: errno=%d", errno);
        }
        return;
    }

    // Set non-blocking + TCP_NODELAY
    int flags = fcntl(clientSock, F_GETFL, 0);
    fcntl(clientSock, F_SETFL, flags | O_NONBLOCK);

    int nodelay = 1;
    setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

    // Log address
    char addrStr[INET6_ADDRSTRLEN];
    if (clientAddr.sin6_family == AF_INET6) {
        inet_ntop(AF_INET6, &clientAddr.sin6_addr, addrStr, sizeof(addrStr));
    } else {
        // IPv4-mapped — extract IPv4 portion
        inet_ntop(AF_INET6, &clientAddr.sin6_addr, addrStr, sizeof(addrStr));
    }

    xSemaphoreTake(mClientMutex, portMAX_DELAY);

    int slot = findFreeSlot();
    if (slot < 0) {
        ESP_LOGW(TAG, "Max clients (%d) reached — rejecting %s", NMEA_MAX_CLIENTS, addrStr);
        close(clientSock);
    } else {
        mClients[slot].sock = clientSock;
        ESP_LOGI(TAG, "Client connected fd=%d slot=%d addr=%s",
                 clientSock, slot, addrStr);

        // Send welcome burst: last-known GGA + RMC (empty → no fix yet)
        // Future: when cache is empty, generate no-fix NMEA for initial data
        sendWelcomeMessage(clientSock);
    }

    xSemaphoreGive(mClientMutex);
}

// ---------------------------------------------------------------------------
// Welcome burst for newly connected clients
// ---------------------------------------------------------------------------

void NmeaServer::sendWelcomeMessage(int clientSock) {
    // Priority 1: last valid-fix GGA/RMC from live GPS
    bool hasCachedGga = !mLastGga.isEmpty();
    bool hasCachedRmc = !mLastRmc.isEmpty();

    if (hasCachedGga) {
        ssize_t sent = send(clientSock, mLastGga.c_str(), mLastGga.length(), 0);
        if (sent < 0 && (errno == ECONNRESET || errno == EPIPE || errno == ENOTCONN)) {
            ESP_LOGI(TAG, "Welcome GGA send failed fd=%d errno=%d — client already gone",
                     clientSock, errno);
            return; // client gone, don't try RMC
        }
    }

    if (hasCachedRmc) {
        ssize_t sent = send(clientSock, mLastRmc.c_str(), mLastRmc.length(), 0);
        if (sent < 0 && (errno == ECONNRESET || errno == EPIPE || errno == ENOTCONN)) {
            ESP_LOGI(TAG, "Welcome RMC send failed fd=%d errno=%d — client already gone",
                     clientSock, errno);
        }
        return;
    }

    // Priority 2: no live fix ever received — generate no-fix NMEA from
    // fallback reference position if configured (non-zero coordinates)
    if (!hasCachedGga && !hasCachedRmc && hasFallbackPosition()) {
        String fbGga = generateFallbackGga();
        ssize_t sent = send(clientSock, fbGga.c_str(), fbGga.length(), 0);
        if (sent < 0 && (errno == ECONNRESET || errno == EPIPE || errno == ENOTCONN)) {
            ESP_LOGI(TAG, "Fallback GGA send failed fd=%d errno=%d", clientSock, errno);
            return;
        }

        String fbRmc = generateFallbackRmc();
        sent = send(clientSock, fbRmc.c_str(), fbRmc.length(), 0);
        if (sent < 0 && (errno == ECONNRESET || errno == EPIPE || errno == ENOTCONN)) {
            ESP_LOGI(TAG, "Fallback RMC send failed fd=%d errno=%d", clientSock, errno);
        }
    }
}

int NmeaServer::findFreeSlot() const {
    for (int i = 0; i < NMEA_MAX_CLIENTS; i++) {
        if (mClients[i].sock < 0) {
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Server task
// ---------------------------------------------------------------------------

void NmeaServer::serverTaskFunc(void *pvParameters) {
    auto *self = static_cast<NmeaServer *>(pvParameters);
    self->serverLoop();
    vTaskDelete(nullptr);
}

void NmeaServer::serverLoop() {
    ESP_LOGI(TAG, "Server task loop entered");

    while (!mShutdownRequested) {
        if (mListenSock < 0) {
            // TCP disabled — just sleep
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(mListenSock, &readSet);
        int maxFd = mListenSock;

        // Also watch client sockets: drain any data clients send
        xSemaphoreTake(mClientMutex, portMAX_DELAY);
        for (const auto &c : mClients) {
            if (c.sock >= 0) {
                FD_SET(c.sock, &readSet);
                if (c.sock > maxFd) {
                    maxFd = c.sock;
                }
            }
        }
        xSemaphoreGive(mClientMutex);

        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int ret = select(maxFd + 1, &readSet, nullptr, nullptr, &tv);

        if (ret > 0) {
            // Accept new connections
            if (FD_ISSET(mListenSock, &readSet)) {
                acceptClient();
            }

            // Drain any data sent by existing clients
            xSemaphoreTake(mClientMutex, portMAX_DELAY);
            for (auto &c : mClients) {
                if (c.sock >= 0 && FD_ISSET(c.sock, &readSet)) {
                    char drainBuf[128];
                    ssize_t n = recv(c.sock, drainBuf, sizeof(drainBuf), 0);
                    if (n <= 0) {
                        // 0 = graceful close, <0 = error
                        if (n < 0) {
                            ESP_LOGI(TAG, "Client fd=%d read error: errno=%d", c.sock, errno);
                        } else {
                            ESP_LOGI(TAG, "Client fd=%d disconnected", c.sock);
                        }
                        close(c.sock);
                        c.sock = SOCK_NONE;
                    }
                    // n > 0: data read and discarded, nothing to do
                }
            }
            xSemaphoreGive(mClientMutex);
        }
    }

    // Graceful cleanup: close all sockets before exiting
    closeAllClients();
    if (mListenSock >= 0) {
        close(mListenSock);
        mListenSock = SOCK_NONE;
    }

    ESP_LOGI(TAG, "Server task loop exited");
    xSemaphoreGive(mShutdownComplete);
}

// ---------------------------------------------------------------------------
// IPv6 address logging (lwIP netif direct — ESP-IDF v4.4 compatible)
// ---------------------------------------------------------------------------

void NmeaServer::logIpv6Addresses() {
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif) {
        ESP_LOGW(TAG, "WiFi STA netif not available");
        return;
    }

    // IPv4
    esp_netif_ip_info_t ip4;
    if (esp_netif_get_ip_info(netif, &ip4) == ESP_OK) {
        ESP_LOGI(TAG, "IPv4: " IPSTR, IP2STR(&ip4.ip));
    }

    // IPv6 link-local
    esp_ip6_addr_t addr6;
    if (esp_netif_get_ip6_linklocal(netif, &addr6) == ESP_OK) {
        char buf[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, &addr6, buf, sizeof(buf));
        ESP_LOGI(TAG, "IPv6 link-local: %s", buf);
    }

    // IPv6 global
    if (esp_netif_get_ip6_global(netif, &addr6) == ESP_OK) {
        char buf[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, &addr6, buf, sizeof(buf));
        ESP_LOGI(TAG, "IPv6 global: %s", buf);
    } else {
        ESP_LOGI(TAG, "IPv6 global: not yet assigned (waiting for SLAAC)");
    }
}

// ---------------------------------------------------------------------------
// mDNS
// ---------------------------------------------------------------------------

void NmeaServer::buildHostname() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char suffix[7];
    snprintf(suffix, sizeof(suffix), "%02X%02X%02X", mac[3], mac[4], mac[5]);
    // mDNS hostnames are conventionally lowercase
    String lower = mAppName;
    lower.toLowerCase();
    mHostname = lower + "-" + String(suffix);
}

const String &NmeaServer::getHostname() const {
    return mHostname;
}

void NmeaServer::registerMdns() {
    if (!MDNS.begin(mHostname.c_str())) {
        ESP_LOGE(TAG, "mDNS begin failed for %s", mHostname.c_str());
        return;
    }

    MDNS.addService(NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, NMEA_TCP_PORT);
    // Add TXT record with device info
    MDNS.addServiceTxt(NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, "device", Version::Name);
    MDNS.addServiceTxt(NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, "protocol", "nmea-0183");

    ESP_LOGI(TAG, "mDNS registered: %s (%s.%s.local:%u, A + AAAA)",
             mHostname.c_str(), NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, NMEA_TCP_PORT);
}

void NmeaServer::unregisterMdns() {
    MDNS.end();
    ESP_LOGI(TAG, "mDNS unregistered");
}

void NmeaServer::refreshMdns() {
    if (!mMdnsEnabled || !mRunning) {
        return;
    }

    MDNS.end();
    if (!MDNS.begin(mHostname.c_str())) {
        ESP_LOGE(TAG, "mDNS re-begin failed for %s", mHostname.c_str());
        return;
    }

    MDNS.addService(NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, NMEA_TCP_PORT);
    MDNS.addServiceTxt(NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, "device", Version::Name);
    MDNS.addServiceTxt(NMEA_MDNS_SERVICE, NMEA_MDNS_PROTO, "protocol", "nmea-0183");

    ESP_LOGI(TAG, "mDNS refreshed for IPv6 AAAA");
}
