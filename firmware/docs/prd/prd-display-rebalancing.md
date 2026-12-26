# PRD: Display Rebalancing — From GPS Dashboard to Integration Hub

## Problem Statement

A TFT display that works as a GPS quality dashboard does not show people what they can do with GNSSpot. In such a layout, the upper-right panel uses three rows for GPS Dilution of Precision metrics (HDOP, VDOP, PDOP) with text ratings like "Excellent" and "Good." The bottom panel is so densely packed with network information that the integration options are hard to find.

This layout fails three groups:

- **First-time users in Access Point (AP) mode**, when no WiFi is configured. The bottom panel shows half-empty fields: "NMEA: off," "mDNS: ---," "MQTT: disconnected." This is the status of services that aren't running, not instructions for getting started. The user has no idea what to do.
- **Hackerspace visitors in station (STA) mode**. They should immediately understand what they can do with this device. The most important information is missing: the mDNS service type that enables automatic discovery. The mDNS hostname alone does not tell a visitor that their tools should look for `_nmea-0183._tcp`.
- **Integrators**. VDOP and PDOP take two full display rows, but they are already available in the MQTT GPS JSON (`{topicBase}/gnss`). On the display they are redundant for integrators and irrelevant for first-time users.

## Solution

### Right Panel Simplification
One row replaces the three DOP rows. It shows only HDOP: a single number that tells you "good fix" or "poor fix" at a glance. VDOP and PDOP remain available via MQTT for subscribers who need them.

The freed rows display the mDNS service type (`_nmea-0183._tcp`), which a visitor needs to auto-discover the NMEA TCP server. It appears only when the NMEA server is running and mDNS is enabled.

### AP Mode Configuration Screen
When the device is in Access Point mode, a WiFi configuration prompt replaces the entire bottom panel (six rows). The display tells the user exactly what to do:

- Connect to the device's AP. The display shows the actual SSID and password.
- Open a browser to the captive portal IP.
- Enter WiFi credentials.

A first-time user who has just powered on the device sees at once what the next step is.

### STA Mode Bottom Panel Reorganization
In STA mode, the bottom panel puts the information that matters most for integration first. WiFi SSID and RSSI share one row. The MQTT status row has a topic hint (e.g., "topics: gnss + raw") so visitors know which topics to subscribe to. The order is:

- Network identity: WiFi, IP, mode.
- Services: NMEA port and clients, mDNS hostname.
- Data outputs: MQTT topics.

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
HDOP is the single GPS quality indicator. The format is a simple number with one decimal place (e.g., "HDOP:0.8"). The display shows no verbal ratings ("Excellent," "Good," "Moderate," "Poor"): they use scarce display characters, and the number is enough for a quick glance. VDOP and PDOP stay in the `{topicBase}/gnss` MQTT JSON payload.

### AP Mode Branching
The function that renders the display data checks the WiFi mode flag in the Status Data snapshot. In AP mode, it renders the configuration prompt instead of the network panel. When the device goes from AP to STA mode (WiFi credentials saved and connected), the next periodic refresh shows the normal network panel again. No state machine or mode tracking is needed, because the Status Collector always provides the current mode.

### Configuration Prompt Content
The AP configuration screen uses five of the six available bottom panel rows, with one spacer row for visual balance. The SSID and password come directly from the Status Data snapshot (filled by the WiFi Manager).

An SSID that is wider than the display is cut off without an ellipsis or other mark. This is a known limitation, because the user needs the exact SSID to connect.

### Service Type Visibility
The right panel shows the mDNS service type only when the NMEA server is running and mDNS advertisement is enabled. Otherwise, the row is empty, so that the display never shows stale or misleading information.

### MQTT Topic Hint
In STA mode, the MQTT status row has a short hint with the available topics. When MQTT is connected, the row reads "MQTT: connected  topics: gnss + raw." When disconnected, it shows only the status without the hint.

The hint uses short topic names to fit the display width:

- "gnss" refers to `{topicBase}/gnss` (parsed GPS JSON).
- "raw" refers to `{topicBase}/nmea/raw/{type}` (raw NMEA sentences via the NMEA MQTT Bridge).

### Static Label Cleanup
The display layout function draws no static DOP labels. The sprites of the periodic data refresh paint over anything that is drawn once at boot, and they use a different row format. The three static DOP labels have no purpose and mislead developers who read the code.

## Testing Decisions

The display rendering function is a pure function of the Status Data struct: it receives a data snapshot and renders it, with no side effects beyond display output. This PRD requires no automated tests and does not affect existing tests.

Manual verification covers all display states:

- AP mode with the configuration prompt
- STA mode with the network panel
- The transition between modes
- Edge cases like empty data fields and long SSIDs

## Out of Scope

- Changing the display font, colors, or hardware interface
- Adding new data fields to the Status Data struct (all needed fields already exist)
- Modifying the Status Collector (no new data sources needed)
- Adding IPv6 addresses to the display (the single-row IPv4 display is sufficient for visual identification; all IPs are available via MQTT)
- Real-time client count animation or other dynamic display effects
- Multi-language support for the AP configuration prompt
- Changing the display in the Web UI

## Further Notes

The AP configuration prompt intentionally uses simple, conversational English, not technical jargon. A first-time user who does not know what "NMEA," "mDNS," or "captive portal" means must be able to understand it. The prompt starts with an action ("Please configure me!") and gives concrete steps in order.

The display does not scroll or paginate: all information fits on the fixed 40×15 character grid. This limit is the reason for the single DOP row and the layout of the bottom panel. Each character position must help people discover how to integrate with the device.
