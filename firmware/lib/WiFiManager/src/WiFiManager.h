/**
 * @file WiFiManager.h
 * @brief WiFi connection manager — poll-based STA state machine with AP fallback trigger
 *
 * Uses poll-based WiFi.status() checks instead of Arduino WiFi events
 * for reliable timeout detection, exponential backoff, and explicit
 * WiFi.disconnect() before retry. Each attempt tries the stored networks
 * in order. After N failed connection cycles the AP fallback callbacks
 * fire; the owner of the config AP starts it.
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
    Reconnecting
};

using WiFiCallback = std::function<void()>;

/**
 * @brief WiFi STA connection manager with poll-based state machine and AP fallback trigger
 *
 * All connection tracking is done via polled WiFi.status() in update().
 * No Arduino WiFi event handlers are registered — this avoids the
 * "lost event = stuck forever" problem.
 *
 * When STA connection fails after AP_FALLBACK_CYCLES full cycles, the
 * onAPFallback callbacks fire while background STA reconnect continues.
 * A config AP that runs during a fallback or a credentials change stops
 * through the onStopAP callbacks once the station connects.
 */
class WiFiManager {
public:
    // --- Callback registration (multi-callback Observer pattern) ---
    void onConnected(WiFiCallback cb);
    void onDisconnected(WiFiCallback cb);
    void onAPFallback(WiFiCallback cb);
    void onStopAP(WiFiCallback cb);

    // --- Lifecycle ---
    void begin(AppConfig &config, const char *apPrefix);
    void update(); // call in loop() — polls WiFi.status()

    // --- Actions ---
    void disconnect();
    void reconnect(); // restart the connect cycle; a running config AP stops on connect

    /// Report the config AP state; the AP owner calls this when the AP starts or stops
    void setAPActive(bool active);

    // --- State queries ---
    WiFiState getState() const;
    bool isConnected() const;
    bool isAPMode() const;
    String getLocalIP() const;
    String getSSID() const;
    String getAPSSID() const;
    String getAPPassword() const;
    int getRSSI() const;

private:
    AppConfig *mConfig = nullptr;
    WiFiState mState = WiFiState::Disconnected;
    const char *mAPPrefix = "";
    bool mAPActive = false;        // Config AP is currently running
    bool mStopAPOnConnect = false; // Stop the config AP once the station connects

    // Multi-callback vectors
    std::vector<WiFiCallback> mOnConnectedCallbacks;
    std::vector<WiFiCallback> mOnDisconnectedCallbacks;
    std::vector<WiFiCallback> mOnAPFallbackCallbacks;
    std::vector<WiFiCallback> mOnStopAPCallbacks;

    // --- Poll-based state machine timing ---
    unsigned long mConnStartMs = 0;           // When current connect attempt began
    unsigned long mReconnectDelayStartMs = 0; // When reconnect backoff started
    unsigned long mCurrentBackoff = 0;        // Current backoff delay (ms)
    uint8_t mRetryCount = 0;                  // Retries in current cycle
    uint8_t mFailedCycles = 0;                // Full failed connection cycles
    size_t mNetworkIndex = 0;                 // Stored network of the current attempt

    static constexpr unsigned long CONNECT_TIMEOUT_MS = 15000;
    static constexpr unsigned long BACKOFF_INITIAL_MS = 5000;
    static constexpr unsigned long BACKOFF_MAX_MS = 60000;
    static constexpr uint8_t MAX_RETRIES = 3;
    static constexpr uint8_t AP_FALLBACK_CYCLES = 2;

    void setState(WiFiState newState);
    void fireCallbacks(const std::vector<WiFiCallback> &callbacks);
    void resetCycle();
    void startConnection();
    void onStaConnected();
    void handleConnectFailure();
};
