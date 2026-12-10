/**
 * @file WiFiManager.cpp
 * @brief Poll-based WiFi connection manager — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "WiFiManager.h"
#include "AppConfig.h"
#include <esp_log.h>
#include <esp_wifi.h>

static const char *TAG = "WiFiManager";

// --- Callback registration ---

void WiFiManager::onConnected(WiFiCallback cb) {
    mOnConnectedCallbacks.push_back(cb);
}

void WiFiManager::onDisconnected(WiFiCallback cb) {
    mOnDisconnectedCallbacks.push_back(cb);
}

void WiFiManager::onAPFallback(WiFiCallback cb) {
    mOnAPFallbackCallbacks.push_back(cb);
}

void WiFiManager::onStopAP(WiFiCallback cb) {
    mOnStopAPCallbacks.push_back(cb);
}

// --- Lifecycle ---

void WiFiManager::begin(AppConfig &config, const char *apPrefix) {
    mConfig = &config;
    mAPPrefix = apPrefix;
    // The core adds the IPv6 link-local address on each STA connect and AP start; SLAAC adds the global address
    WiFi.enableIPv6();
    WiFi.softAPenableIPv6();
    // No WiFi.onEvent() — poll-based only, no event dependency
    ESP_LOGI(TAG, "WiFiManager initialized (poll-based)");
}

void WiFiManager::update() {
    wl_status_t status = WiFi.status();

    switch (mState) {
        case WiFiState::Disconnected: {
            // Auto-start connection if credentials exist
            if (mConfig->store().wifiNetworkCount() > 0) {
                ESP_LOGI(TAG, "Auto-connecting to stored networks");
                startConnection();
            }
        } break;

        case WiFiState::Connecting: {
            if (status == WL_CONNECTED && mStopAPOnConnect) {
                // Stopping the config AP drops the station link; connect again in STA mode
                ESP_LOGI(TAG, "Station connected — stopping config AP");
                fireCallbacks(mOnStopAPCallbacks);
                startConnection();
            } else if (status == WL_CONNECTED) {
                onStaConnected();
            } else if (millis() - mConnStartMs >= CONNECT_TIMEOUT_MS) {
                ESP_LOGW(TAG, "Connection timeout (%lums)", CONNECT_TIMEOUT_MS);
                WiFi.disconnect(true);
                if (mNetworkIndex + 1 < mConfig->store().wifiNetworkCount()) {
                    mNetworkIndex++;
                    startConnection();
                } else {
                    mNetworkIndex = 0;
                    handleConnectFailure();
                }
            }
        } break;

        case WiFiState::Connected: {
            if (status != WL_CONNECTED) {
                ESP_LOGI(TAG, "STA disconnected (status=%d)", static_cast<int>(status));
                fireCallbacks(mOnDisconnectedCallbacks);
                resetCycle();
                startConnection();
            }
        } break;

        case WiFiState::Reconnecting: {
            if (millis() - mReconnectDelayStartMs >= mCurrentBackoff) {
                ESP_LOGI(TAG, "Retry delay expired (%lums), reconnecting...", mCurrentBackoff);
                startConnection();
            }
        } break;
    }
}

// --- Actions ---

void WiFiManager::disconnect() {
    ESP_LOGI(TAG, "Disconnecting...");
    WiFi.disconnect(true);
    if (mState == WiFiState::Connected) {
        fireCallbacks(mOnDisconnectedCallbacks);
    }
    resetCycle();
    setState(WiFiState::Disconnected);
}

void WiFiManager::reconnect() {
    ESP_LOGI(TAG, "Reconnecting with stored networks");
    if (mState == WiFiState::Connected) {
        fireCallbacks(mOnDisconnectedCallbacks);
    }
    mStopAPOnConnect = mAPActive;
    resetCycle();
    mNetworkIndex = 0;
    startConnection();
}

void WiFiManager::setAPActive(bool active) {
    mAPActive = active;
    if (!active) {
        mStopAPOnConnect = false;
    }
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
    // Same name as DevicePortal::startConfigAp(): prefix plus the last three STA MAC bytes
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char suffix[7];
    snprintf(suffix, sizeof(suffix), "%02x%02x%02x", mac[3], mac[4], mac[5]);
    return String(mAPPrefix) + suffix;
}

String WiFiManager::getAPPassword() const {
    return String(mConfig->getApPassword());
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

void WiFiManager::resetCycle() {
    mRetryCount = 0;
    mFailedCycles = 0;
    mCurrentBackoff = BACKOFF_INITIAL_MS;
}

void WiFiManager::startConnection() {
    const config::ConfigStore &store = mConfig->store();
    if (store.wifiNetworkCount() == 0) {
        setState(WiFiState::Disconnected);
        return;
    }
    if (mNetworkIndex >= store.wifiNetworkCount()) {
        mNetworkIndex = 0;
    }
    const config::WifiNetwork &network = store.wifiNetwork(mNetworkIndex);

    // Always clean up before starting — prevents stuck states. Both calls keep a running config AP.
    WiFi.disconnect(true);
    esp_wifi_set_ps(WIFI_PS_NONE);
    WiFi.enableSTA(true);
    WiFi.setHostname(store.hostname());
    WiFi.begin(network.ssid, network.pass);

    mConnStartMs = millis();
    setState(WiFiState::Connecting);
    ESP_LOGI(TAG, "WiFi.begin() called for '%s'", network.ssid);
}

void WiFiManager::onStaConnected() {
    int rssi = WiFi.RSSI();
    ESP_LOGI(TAG, "STA got IP: %s  RSSI: %d dBm", WiFi.localIP().toString().c_str(), rssi);
    esp_wifi_set_ps(WIFI_PS_NONE);

    resetCycle();
    setState(WiFiState::Connected);
    fireCallbacks(mOnConnectedCallbacks);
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
            fireCallbacks(mOnAPFallbackCallbacks);
            mStopAPOnConnect = mAPActive;
        }

        mReconnectDelayStartMs = millis();
        setState(WiFiState::Reconnecting);
    }
}
