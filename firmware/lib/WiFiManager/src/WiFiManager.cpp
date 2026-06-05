/**
 * @file WiFiManager.cpp
 * @brief Poll-based WiFi connection manager — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "WiFiManager.h"
#include "AppConfig.h"
#include <arpa/inet.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <sys/socket.h>

static const char *TAG = "WiFiManager";

// --- Callback registration ---

void WiFiManager::onConnected(WiFiCallback cb) {
    mOnConnectedCallbacks.push_back(cb);
}

void WiFiManager::onDisconnected(WiFiCallback cb) {
    mOnDisconnectedCallbacks.push_back(cb);
}

void WiFiManager::onAPMode(WiFiCallback cb) {
    mOnAPModeCallbacks.push_back(cb);
}

void WiFiManager::onIPv6Ready(WiFiCallback cb) {
    mOnIPv6Callbacks.push_back(cb);
}

// --- Lifecycle ---

void WiFiManager::begin(AppConfig &config, const String &appName) {
    mConfig = &config;
    mAppName = appName;
    // No WiFi.onEvent() — poll-based only, no event dependency
    ESP_LOGI(TAG, "WiFiManager initialized for '%s' (poll-based)", appName.c_str());
}

void WiFiManager::update() {
    wl_status_t status = WiFi.status();

    switch (mState) {
        case WiFiState::Disconnected: {
            // Auto-start connection if credentials exist
            if (!mConfig->getWiFiSsid().isEmpty()) {
                ESP_LOGI(TAG, "Auto-connecting to stored SSID: %s",
                         mConfig->getWiFiSsid().c_str());
                startConnection();
            }
        } break;

        case WiFiState::Connecting: {
            if (status == WL_CONNECTED) {
                onStaConnected();
            } else if (millis() - mConnStartMs >= CONNECT_TIMEOUT_MS) {
                ESP_LOGW(TAG, "Connection timeout (%lums)", CONNECT_TIMEOUT_MS);
                WiFi.disconnect(true);
                handleConnectFailure();
            }
        } break;

        case WiFiState::Connected: {
            if (status != WL_CONNECTED) {
                ESP_LOGI(TAG, "STA disconnected (status=%d)", static_cast<int>(status));
                fireCallbacks(mOnDisconnectedCallbacks);
                mIPv6Fired = false;
                // Reset for fresh reconnect cycle
                mRetryCount = 0;
                mFailedCycles = 0;
                mCurrentBackoff = BACKOFF_INITIAL_MS;
                setState(WiFiState::Connecting);
                mConnStartMs = millis();
                startConnection();
            } else if (!mIPv6Fired) {
                checkIPv6();
            }
        } break;

        case WiFiState::Reconnecting: {
            if (millis() - mReconnectDelayStartMs >= mCurrentBackoff) {
                ESP_LOGI(TAG, "Retry delay expired (%lums), reconnecting...", mCurrentBackoff);
                startConnection();
            }
        } break;

        case WiFiState::APMode:
            // Nothing to poll — AP is running statically
            break;
    }
}

// --- Actions ---

bool WiFiManager::connect(const String &ssid, const String &password) {
    ESP_LOGI(TAG, "Connecting to SSID: %s", ssid.c_str());

    // Persist credentials
    mConfig->setWiFiSsid(ssid);
    mConfig->setWiFiPassword(password);

    // Clean disconnect first
    if (WiFi.status() == WL_CONNECTED) {
        WiFi.disconnect(true);
        delay(100);
    }

    // Reset cycle counters — fresh start
    mRetryCount = 0;
    mFailedCycles = 0;
    mCurrentBackoff = BACKOFF_INITIAL_MS;
    mIPv6Fired = false;

    startConnection();
    return true;
}

bool WiFiManager::connect() {
    String ssid = mConfig->getWiFiSsid();
    String password = mConfig->getWiFiPassword();

    if (ssid.isEmpty()) {
        ESP_LOGW(TAG, "No stored SSID — cannot reconnect");
        return false;
    }

    ESP_LOGI(TAG, "Reconnecting to stored SSID: %s", ssid.c_str());

    // Clean disconnect first
    if (WiFi.status() == WL_CONNECTED) {
        WiFi.disconnect(true);
        delay(100);
    }

    // Reset cycle counters
    mRetryCount = 0;
    mFailedCycles = 0;
    mCurrentBackoff = BACKOFF_INITIAL_MS;
    mIPv6Fired = false;

    startConnection();
    return true;
}

void WiFiManager::disconnect() {
    ESP_LOGI(TAG, "Disconnecting...");
    WiFi.disconnect(true);
    if (mAPActive) {
        stopAPMode();
    }
    mRetryCount = 0;
    mFailedCycles = 0;
    mCurrentBackoff = BACKOFF_INITIAL_MS;
    mIPv6Fired = false;
    setState(WiFiState::Disconnected);
}

void WiFiManager::startAP() {
    startAPMode();
    mAPFallback = false; // explicit, not auto-fallback
}

void WiFiManager::reconnect() {
    disconnect();
    connect();
}

// --- State queries ---

WiFiState WiFiManager::getState() const {
    return mState;
}

bool WiFiManager::isConnected() const {
    return mState == WiFiState::Connected;
}

bool WiFiManager::isAPMode() const {
    return mAPActive;
}

String WiFiManager::getLocalIP() const {
    if (mAPActive && mState != WiFiState::Connected) {
        return WiFi.softAPIP().toString();
    }
    return WiFi.localIP().toString();
}

String WiFiManager::getSSID() const {
    if (mState == WiFiState::Connected) {
        return WiFi.SSID();
    }
    return "";
}

String WiFiManager::getAPSSID() const {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char suffix[7];
    snprintf(suffix, sizeof(suffix), "%02X%02X%02X", mac[3], mac[4], mac[5]);
    return mAppName + "-" + String(suffix);
}

String WiFiManager::buildStaHostname() const {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char suffix[7];
    snprintf(suffix, sizeof(suffix), "%02X%02X%02X", mac[3], mac[4], mac[5]);
    String lower = mAppName;
    lower.toLowerCase();
    return lower + "-" + String(suffix);
}

String WiFiManager::getAPPassword() const {
    return mConfig->getApPassword();
}

String WiFiManager::getIpv6Global() const {
    if (mState != WiFiState::Connected) {
        return "";
    }

    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif) {
        return "";
    }

    esp_ip6_addr_t addr;
    if (esp_netif_get_ip6_global(netif, &addr) != ESP_OK) {
        return "";
    }

    char buf[INET6_ADDRSTRLEN];
    inet_ntop(AF_INET6, &addr, buf, sizeof(buf));
    return String(buf);
}

int WiFiManager::getRSSI() const {
    if (mState == WiFiState::Connected) {
        return WiFi.RSSI();
    }
    return 0;
}

// --- Private helpers ---

void WiFiManager::setState(WiFiState newState) {
    if (mState == newState) {
        return;
    }
    ESP_LOGI(TAG, "State: %d → %d", static_cast<int>(mState), static_cast<int>(newState));
    mState = newState;
}

void WiFiManager::fireCallbacks(const std::vector<WiFiCallback> &callbacks) {
    for (const auto &cb : callbacks) {
        if (cb) {
            cb();
        }
    }
}

void WiFiManager::startConnection() {
    // Always clean up before starting — prevents stuck states
    WiFi.disconnect(true);
    esp_wifi_set_ps(WIFI_PS_NONE);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(buildStaHostname().c_str());
    WiFi.begin(mConfig->getWiFiSsid().c_str(), mConfig->getWiFiPassword().c_str());

    mConnStartMs = millis();
    setState(WiFiState::Connecting);
    ESP_LOGI(TAG, "WiFi.begin() called for '%s'", mConfig->getWiFiSsid().c_str());
}

void WiFiManager::onStaConnected() {
    int rssi = WiFi.RSSI();
    ESP_LOGI(TAG, "STA got IP: %s  RSSI: %d dBm", WiFi.localIP().toString().c_str(), rssi);
    esp_wifi_set_ps(WIFI_PS_NONE);

    // Enable IPv6 link-local + trigger SLAAC
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif) {
        if (esp_netif_create_ip6_linklocal(netif) == ESP_OK) {
            ESP_LOGI(TAG, "IPv6 link-local created, SLAAC pending");
            mIPv6PollStartMs = millis();
        } else {
            ESP_LOGW(TAG, "esp_netif_create_ip6_linklocal failed");
            mIPv6Fired = true; // give up on IPv6
        }
    }

    // Reset cycle counters on successful connection
    mRetryCount = 0;
    mFailedCycles = 0;
    mCurrentBackoff = BACKOFF_INITIAL_MS;

    setState(WiFiState::Connected);
    fireCallbacks(mOnConnectedCallbacks);

    // Stop AP if it was auto-started as fallback
    if (mAPActive && mAPFallback) {
        stopAPMode();
    }
}

void WiFiManager::handleConnectFailure() {
    mRetryCount++;

    if (mRetryCount < MAX_RETRIES) {
        // Within-cycle retry with exponential backoff
        mCurrentBackoff = (mCurrentBackoff == 0)
                              ? BACKOFF_INITIAL_MS
                              : std::min(mCurrentBackoff * 2, BACKOFF_MAX_MS);
        ESP_LOGI(TAG, "Retry %u/%u — waiting %lums",
                 mRetryCount, MAX_RETRIES, mCurrentBackoff);
        mReconnectDelayStartMs = millis();
        setState(WiFiState::Reconnecting);
    } else {
        // Cycle exhausted
        mFailedCycles++;
        mRetryCount = 0;
        mCurrentBackoff = BACKOFF_MAX_MS;

        ESP_LOGW(TAG, "Connect cycle %u failed — waiting %lums before next cycle",
                 mFailedCycles, mCurrentBackoff);

        // AP fallback after N failed cycles
        if (mFailedCycles >= AP_FALLBACK_CYCLES && !mAPActive) {
            ESP_LOGW(TAG, "AP fallback triggered after %u failed cycles", mFailedCycles);
            startAPMode();
            mAPFallback = true;
        }

        mReconnectDelayStartMs = millis();
        setState(WiFiState::Reconnecting);
    }
}

void WiFiManager::checkIPv6() {
    if (millis() - mIPv6PollStartMs >= IPV6_POLL_TIMEOUT_MS) {
        ESP_LOGW(TAG, "IPv6 SLAAC timeout — giving up");
        mIPv6Fired = true;
        return;
    }

    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif) {
        mIPv6Fired = true;
        return;
    }

    esp_ip6_addr_t addr;
    if (esp_netif_get_ip6_global(netif, &addr) == ESP_OK) {
        ESP_LOGI(TAG, "IPv6 SLAAC complete");
        mIPv6Fired = true;
        fireCallbacks(mOnIPv6Callbacks);
    }
}

void WiFiManager::startAPMode() {
    if (mAPActive) {
        return; // Already running
    }

    String apSsid = getAPSSID();
    String apPass = mConfig->getApPassword();

    ESP_LOGI(TAG, "Starting AP: %s", apSsid.c_str());

    if (WiFi.getMode() == WIFI_MODE_STA) {
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_AP_STA);
    }

    WiFi.softAP(apSsid.c_str(), apPass.c_str());
    esp_wifi_set_ps(WIFI_PS_NONE);
    mAPActive = true;

    if (mState != WiFiState::Connecting && mState != WiFiState::Reconnecting) {
        setState(WiFiState::APMode);
    }
    fireCallbacks(mOnAPModeCallbacks);
}

void WiFiManager::stopAPMode() {
    if (!mAPActive) {
        return;
    }

    ESP_LOGI(TAG, "Stopping AP");
    WiFi.softAPdisconnect(false);
    mAPActive = false;
    mAPFallback = false;

    // Return to STA-only mode if we're not in APMode state
    if (WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) {
        WiFi.mode(WIFI_STA);
    }

    if (mState == WiFiState::APMode) {
        setState(WiFiState::Disconnected);
    }
}
