/**
 * @file WiFiManager.h
 * @brief WiFi connection manager — AP+STA dual-mode with multi-callback observer
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <functional>
#include <vector>

class AppConfig;

/**
 * @brief WiFi connection state
 */
enum class WiFiState {
    Disconnected,
    Connecting,
    Connected,
    APMode,
    Reconnecting
};

using WiFiCallback = std::function<void()>;

/**
 * @brief WiFi connection manager with AP+STA dual-mode and multi-callback observer
 *
 * Registers WiFi event handlers internally. When STA connection fails,
 * immediately starts AP while continuing background reconnect attempts.
 * Supports multiple callback registrations per event type.
 */
class WiFiManager {
public:
    // --- Callback registration (multi-callback Observer pattern) ---
    void onConnected(WiFiCallback cb);
    void onDisconnected(WiFiCallback cb);
    void onAPMode(WiFiCallback cb);
    void onIPv6Ready(WiFiCallback cb);

    // --- Lifecycle ---
    void begin(AppConfig &config, const String &appName);
    void update(); // call in loop()

    // --- Actions ---
    bool connect(const String &ssid, const String &password);
    bool connect(); // reconnect using stored credentials
    void disconnect();
    void startAP();
    void reconnect();

    // --- State queries ---
    WiFiState getState() const;
    bool isConnected() const;
    bool isAPMode() const;
    String getLocalIP() const;
    String getIpv6Global() const;
    String getSSID() const;
    String getAPSSID() const;
    String getAPPassword() const;
    int getRSSI() const;

private:
    AppConfig *mConfig = nullptr;
    WiFiState mState = WiFiState::Disconnected;
    String mAppName;
    unsigned long mLastReconnectMs = 0;
    static constexpr unsigned long RECONNECT_INTERVAL_MS = 30000;

    // Multi-callback vectors
    std::vector<WiFiCallback> mOnConnectedCallbacks;
    std::vector<WiFiCallback> mOnDisconnectedCallbacks;
    std::vector<WiFiCallback> mOnAPModeCallbacks;
    std::vector<WiFiCallback> mOnIPv6Callbacks;

    void setState(WiFiState newState);
    void fireCallbacks(const std::vector<WiFiCallback> &callbacks);
    void handleWiFiEvent(WiFiEvent_t event);
    void handleConnecting();
    void handleReconnecting();
    void startAPMode();
    void stopAPMode();
    String buildStaHostname() const;
};
