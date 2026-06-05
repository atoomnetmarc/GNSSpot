/**
 * @file WiFiManager.h
 * @brief WiFi connection manager — poll-based STA state machine with AP fallback
 *
 * Uses poll-based WiFi.status() checks instead of Arduino WiFi events
 * for reliable timeout detection, exponential backoff, and explicit
 * WiFi.disconnect() before retry. AP mode starts only after N failed
 * connection cycles as a configuration fallback.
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
 * @brief WiFi connection manager with poll-based STA state machine and AP fallback
 *
 * All connection tracking is done via polled WiFi.status() in update().
 * No Arduino WiFi event handlers are registered — this avoids the
 * "lost event = stuck forever" problem.
 *
 * When STA connection fails after AP_FALLBACK_FAILED_CYCLES full cycles,
 * AP mode starts automatically while background STA reconnect continues.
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
    void update(); // call in loop() — polls WiFi.status()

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
    bool mAPActive = false;   // AP is currently running
    bool mAPFallback = false; // AP was started as fallback (auto-stop on connect)
    bool mIPv6Fired = false;  // onIPv6Ready already fired (one-shot)

    // Multi-callback vectors
    std::vector<WiFiCallback> mOnConnectedCallbacks;
    std::vector<WiFiCallback> mOnDisconnectedCallbacks;
    std::vector<WiFiCallback> mOnAPModeCallbacks;
    std::vector<WiFiCallback> mOnIPv6Callbacks;

    // --- Poll-based state machine timing ---
    unsigned long mConnStartMs = 0;           // When current connect attempt began
    unsigned long mIPv6PollStartMs = 0;       // When IPv6 polling began
    unsigned long mReconnectDelayStartMs = 0; // When reconnect backoff started
    unsigned long mCurrentBackoff = 0;        // Current backoff delay (ms)
    uint8_t mRetryCount = 0;                  // Retries in current cycle
    uint8_t mFailedCycles = 0;                // Full failed connection cycles

    static constexpr unsigned long CONNECT_TIMEOUT_MS = 15000;
    static constexpr unsigned long BACKOFF_INITIAL_MS = 5000;
    static constexpr unsigned long BACKOFF_MAX_MS = 60000;
    static constexpr uint8_t MAX_RETRIES = 3;
    static constexpr uint8_t AP_FALLBACK_CYCLES = 2;
    static constexpr unsigned long IPV6_POLL_TIMEOUT_MS = 5000;

    void setState(WiFiState newState);
    void fireCallbacks(const std::vector<WiFiCallback> &callbacks);
    void startConnection();
    void onStaConnected();
    void handleConnectFailure();
    void startAPMode();
    void stopAPMode();
    void checkIPv6();
    String buildStaHostname() const;
};
