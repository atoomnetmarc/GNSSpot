/**
 * @file WiFiManager.cpp
 * @brief WiFi connection manager — implementation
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

    // Register WiFi event handler
    WiFi.onEvent([this](WiFiEvent_t event, WiFiEventInfo_t /*info*/) {
        handleWiFiEvent(event);
    });

    ESP_LOGI(TAG, "WiFiManager initialized for '%s'", appName.c_str());
}

void WiFiManager::update() {
    // Handle reconnection attempts
    if (mState == WiFiState::Disconnected || mState == WiFiState::Reconnecting) {
        unsigned long now = millis();
        if (now - mLastReconnectMs >= RECONNECT_INTERVAL_MS) {
            handleReconnecting();
            mLastReconnectMs = now;
        }
    }
}

// --- Actions ---

bool WiFiManager::connect(const String &ssid, const String &password) {
    ESP_LOGI(TAG, "Connecting to SSID: %s", ssid.c_str());

    // Persist credentials
    mConfig->setWiFiSsid(ssid);
    mConfig->setWiFiPassword(password);

    if (WiFi.status() == WL_CONNECTED) {
        WiFi.disconnect();
        delay(100);
    }

    WiFi.mode(WIFI_STA);
    WiFi.setHostname(buildStaHostname().c_str());
    WiFi.begin(ssid.c_str(), password.c_str());
    setState(WiFiState::Connecting);
    mLastReconnectMs = millis();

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
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(buildStaHostname().c_str());
    WiFi.begin(ssid.c_str(), password.c_str());
    setState(WiFiState::Connecting);
    return true;
}

void WiFiManager::disconnect() {
    ESP_LOGI(TAG, "Disconnecting...");
    WiFi.disconnect(true);
    setState(WiFiState::Disconnected);
}

void WiFiManager::startAP() {
    startAPMode();
}

void WiFiManager::reconnect() {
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
    return mState == WiFiState::APMode;
}

String WiFiManager::getLocalIP() const {
    if (mState == WiFiState::APMode) {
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

void WiFiManager::handleWiFiEvent(WiFiEvent_t event) {
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP: {
            int rssi = WiFi.RSSI();
            ESP_LOGI(TAG, "STA got IP: %s  RSSI: %d dBm", WiFi.localIP().toString().c_str(), rssi);
            esp_wifi_set_ps(WIFI_PS_NONE);

            // Enable IPv6 link-local + trigger SLAAC on STA netif
            esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
            if (netif) {
                if (esp_netif_create_ip6_linklocal(netif) == ESP_OK) {
                    ESP_LOGI(TAG, "IPv6 link-local created, SLAAC pending");
                } else {
                    ESP_LOGW(TAG, "esp_netif_create_ip6_linklocal failed");
                }
            }

            setState(WiFiState::Connected);
            fireCallbacks(mOnConnectedCallbacks);
            // Stop AP if it was running
            if (WiFi.getMode() == WIFI_MODE_APSTA) {
                stopAPMode();
            }
        } break;

        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            ESP_LOGI(TAG, "STA disconnected");
            if (mState == WiFiState::Connected) {
                fireCallbacks(mOnDisconnectedCallbacks);
            }
            // Start AP for fallback (startAPMode manages state)
            startAPMode();
            break;

        case ARDUINO_EVENT_WIFI_AP_START:
            ESP_LOGI(TAG, "AP started: %s", getAPSSID().c_str());
            esp_wifi_set_ps(WIFI_PS_NONE);
            break;

        case ARDUINO_EVENT_WIFI_STA_CONNECTED:
            ESP_LOGI(TAG, "STA connected to AP (waiting for IP)");
            break;

        case ARDUINO_EVENT_WIFI_STA_GOT_IP6:
            ESP_LOGI(TAG, "STA got IPv6 (SLAAC complete)");
            fireCallbacks(mOnIPv6Callbacks);
            break;

        default:
            break;
    }
}

void WiFiManager::handleConnecting() {
    // Check if connection was established
    if (WiFi.status() == WL_CONNECTED && mState == WiFiState::Connecting) {
        setState(WiFiState::Connected);
        fireCallbacks(mOnConnectedCallbacks);
        stopAPMode();
    }
}

void WiFiManager::handleReconnecting() {
    if (mConfig->getWiFiSsid().isEmpty()) {
        return; // No credentials to reconnect with
    }

    if (WiFi.status() == WL_CONNECTED) {
        return; // Already connected
    }

    ESP_LOGI(TAG, "Attempting reconnect...");
    WiFi.setHostname(buildStaHostname().c_str());
    WiFi.begin(mConfig->getWiFiSsid().c_str(), mConfig->getWiFiPassword().c_str());
    setState(WiFiState::Reconnecting);
}

void WiFiManager::startAPMode() {
    if (WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) {
        setState(WiFiState::APMode); // AP already running, ensure state is correct
        return;
    }

    String apSsid = getAPSSID();
    String apPass = mConfig->getApPassword();

    ESP_LOGI(TAG, "Starting AP: %s", apSsid.c_str());

    if (WiFi.getMode() == WIFI_MODE_STA) {
        // Already in STA mode, add AP
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_AP_STA);
    }

    WiFi.setHostname(buildStaHostname().c_str());
    WiFi.softAP(apSsid.c_str(), apPass.c_str());
    setState(WiFiState::APMode);
    fireCallbacks(mOnAPModeCallbacks);
}

void WiFiManager::stopAPMode() {
    if (WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) {
        ESP_LOGI(TAG, "Stopping AP");
        WiFi.softAPdisconnect(false);
        // Switch back to STA only
        WiFi.mode(WIFI_STA);
    }
}
