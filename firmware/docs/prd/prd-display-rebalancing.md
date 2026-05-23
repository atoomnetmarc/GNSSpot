# PRD: Display Rebalancing — From GPS Dashboard to Integration Hub

## Problem Statement

The GNSSpot TFT display currently presents itself as a GPS quality dashboard. The upper-right panel devotes three rows to GPS Dilution of Precision metrics (HDOP, VDOP, PDOP) with text ratings like "Excellent" and "Good." The bottom panel shows network information in a densely packed layout that buries the device's integration capabilities at the bottom.

When the device boots in Access Point mode (no WiFi configured), the bottom panel shows half-empty fields: "NMEA: off," "mDNS: ---," "MQTT: disconnected." A first-time user staring at the display has no idea what to do — the screen shows status of services that aren't running, rather than instructions for getting started.

A hackerspace visitor seeing the display in STA mode should immediately understand what they can do with this device. Currently, the most important information — the mDNS service type that enables automatic discovery — is completely absent from the display. The mDNS hostname is shown, but without the service type, a visitor can't know that `_nmea-0183._tcp` is what their tools should look for.

The VDOP and PDOP values that currently occupy two full display rows are already available in the MQTT GPS JSON (`{topicBase}/gnss`). Keeping them on the display is redundant for integrators and irrelevant for first-time users.

## Solution

### Right Panel Simplification
The three DOP rows are compressed to one. Only HDOP remains on the display as a quick GPS quality indicator — a single number that tells you "good fix" or "poor fix" at a glance. VDOP and PDOP remain available via MQTT for subscribers who need them.

The freed rows display the mDNS service type (`_nmea-0183._tcp`) — the critical piece of information a visitor needs to auto-discover the NMEA TCP server. This is shown only when the NMEA server is running and mDNS is enabled.

### AP Mode Configuration Screen
When the device is in Access Point mode, the entire bottom panel (six rows) is replaced with a WiFi configuration prompt. Instead of showing meaningless service status fields, the display tells the user exactly what to do: connect to the device's AP (showing the actual SSID and password), open a browser to the captive portal IP, and enter WiFi credentials.

This transforms the display from a passive status indicator into an active onboarding tool. A first-time user who just powered on the device sees a clear call to action.

### STA Mode Bottom Panel Reorganization
In STA mode, the bottom panel is reorganized to put the most integration-relevant information first. WiFi SSID and RSSI share one row. The MQTT status row gains a topic hint (e.g., "topics: gnss + raw") so visitors know which topics to subscribe to. The layout flows from network identity (WiFi, IP, mode) to services (NMEA port and clients, mDNS hostname) to data outputs (MQTT topics).

## User Stories

1. As a first-time user in AP mode, I want the display to tell me to connect to the device's WiFi and open a browser, so that I can configure it without reading a manual.
2. As a first-time user in AP mode, I want to see the actual WiFi SSID and password on the display, so that I can connect my phone or laptop without guessing credentials.
3. As a first-time user in AP mode, I want to know the exact URL to open (http://192.168.4.1/), so that I don't have to figure out the captive portal address.
4. As a hackerspace visitor in STA mode, I want to see the mDNS service type on the display, so that I know what to search for with mDNS discovery tools.
5. As a hackerspace visitor, I want to see the NMEA TCP port prominently, so that I can open a raw TCP connection without searching documentation.
6. As a hackerspace visitor, I want to see a hint about available MQTT topics, so that I know what data I can subscribe to without trial and error.
7. As a GPS data consumer, I want to see HDOP at a glance, so that I can quickly assess GPS fix quality without parsing MQTT JSON.
8. As an MQTT integrator, I want VDOP and PDOP values to remain available via MQTT even though they're removed from the display, so that I can still access detailed signal quality data programmatically.
9. As an operator, I want to see WiFi SSID, RSSI, and mode on one compact line, so that I can verify connectivity without the display feeling cluttered.
10. As an operator, I want the display to automatically switch from the AP configuration screen to the STA network panel when WiFi connects, so that I see the transition happen in real time.
11. As a developer, I want the display header to use the centralized product name and version from the Version namespace, so that a version bump is reflected automatically.
12. As a developer, I want the mDNS service type to be shown or hidden based on the actual service state, so that I don't see `_nmea-0183._tcp` when the NMEA server is stopped.

## Implementation Decisions

### DOP Compression Strategy
HDOP is retained as the single GPS quality indicator. The format is a simple number with one decimal place (e.g., "HDOP:0.8"). The verbal ratings ("Excellent," "Good," "Moderate," "Poor") are removed — they use scarce display characters and the numeric value is sufficient for a quick glance. VDOP and PDOP remain in the `{topicBase}/gnss` MQTT JSON payload as they always have been.

### AP Mode Branching
The display data rendering function checks the WiFi mode flag in the Status Data snapshot. When AP mode is detected, the bottom panel rendering path is entirely replaced with the configuration prompt. When the device transitions from AP to STA mode (WiFi credentials saved and connected), the next periodic refresh automatically switches back to the normal network panel. No state machine or mode tracking is needed — the Status Collector always provides the current mode.

### Configuration Prompt Content
The AP configuration screen uses five of the six available bottom panel rows, with one spacer row for visual balance. The SSID and password are taken directly from the Status Data snapshot (populated by the WiFi Manager). If the SSID is longer than the available display width, it is truncated without ellipsis or decoration — the user needs the exact SSID to connect, so partial display is a known limitation.

### Service Type Visibility
The mDNS service type string is shown in the right panel only when both conditions are met: the NMEA server is running, and mDNS advertisement is enabled. Otherwise, the row is left empty. This prevents showing stale or misleading information.

### MQTT Topic Hint
In STA mode, the MQTT status row gains a compact hint showing the available topic suffixes. When MQTT is connected, the row reads "MQTT: connected  topics: gnss + raw." When disconnected, it shows only the status without the hint. The hint uses abbreviated topic names to fit within the display width — "gnss" refers to `{topicBase}/gnss` (parsed GPS JSON) and "raw" refers to `{topicBase}/nmea/raw/{type}` (raw NMEA sentences via the NMEA MQTT Bridge).

### Static Label Cleanup
The three DOP static labels in the display layout function are removed. These labels were drawn once at boot and then overpainted by the periodic data refresh sprites. Since the data rendering now uses different row formats, the old labels serve no purpose and are misleading to developers reading the code.

## Testing Decisions

The display rendering function is a pure function of the Status Data struct — it receives a data snapshot and renders it without side effects beyond display output. Manual verification covers all display states: AP mode with the configuration prompt, STA mode with the network panel, the transition between modes, and edge cases like empty data fields and long SSIDs. Existing tests are unaffected. No automated tests are required for this PRD.

## Out of Scope

- Changing the display font, colors, or hardware interface
- Adding new data fields to the Status Data struct (all needed fields already exist)
- Modifying the Status Collector (no new data sources needed)
- Adding IPv6 addresses to the display (the single-row IPv4 display is sufficient for visual identification; all IPs are available via MQTT)
- Real-time client count animation or other dynamic display effects
- Multi-language support for the AP configuration prompt
- Changing the display in the Web UI

## Further Notes

The AP configuration prompt intentionally uses simple, conversational English rather than technical jargon. The goal is to be understood by a first-time user who may not know what "NMEA," "mDNS," or "captive portal" means. The prompt leads with an action ("Please configure me!") and gives concrete, sequential steps.

The display does not scroll or paginate — all information fits on the fixed 40×15 character grid. This constraint drove the DOP compression and bottom panel reorganization decisions. Every character position was considered against the goal of maximizing integration discoverability within the fixed grid.
