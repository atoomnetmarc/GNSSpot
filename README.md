# GNSSpot, a GPS NMEA server

GNSSpot is ESP32 firmware that turns a GNSS module into a GPS/NMEA server on your network. It reads raw NMEA-0183 sentences from a GPS receiver and shares them in two ways:

- Parsed GPS data as JSON over MQTT.
- Raw NMEA-0183 sentences over TCP (port 10110). The device advertises this server via mDNS as \_nmea-0183.\_tcp, so your tools can find it without configuration.

The device also has a TFT status display, WiFi management, and a web UI for configuration and over-the-air firmware updates.

![](gnsspot-screenshot.png) ![](gnsspot-screenshot-ap.png)

# Features

- Parsed GPS data published as JSON over MQTT
- Raw NMEA-0183 TCP server on port 10110 with mDNS discovery (`_nmea-0183._tcp`)
- TFT status display showing GPS fix, WiFi, NMEA clients, and mDNS name
- Web-based configuration UI with a live position map and over-the-air firmware updates
- Serial command line for status and diagnostics (type `help`)
- PPS-disciplined RTC for ~10ms time synchronization
- Up to 10 WiFi networks, with a config access point as automatic fallback

# Requirements

- MH-ET LIVE ESP32 Minikit
- u-blox M7N GNSS module
- ILI9341 TFT display (SPI, 240×320)

# Pins

| ESP32 GPIO | TFT pin | GPS pin |
| ---------- | ------- | ------- |
| 4          | —       | PPS     |
| 12         | RST     | —       |
| 14         | DC      | —       |
| 15         | CS      | —       |
| 16         | —       | TX      |
| 17         | —       | RX      |
| 18         | SCLK    | —       |
| 19         | MISO    | —       |
| 23         | MOSI    | —       |
| 33         | BL      | —       |

# Build & Flash

```
pio run          # build
pio run -t upload # flash
```

# Demo

Try GNSSpot in your browser: <https://atoomnetmarc.github.io/GNSSpot/>

The demo runs the firmware on an emulated ESP32, with a dummy GNSS receiver. See [how it works](demo/README.md).

# MQTT Topics

| Topic                         | Description                                                                               |
| ----------------------------- | ----------------------------------------------------------------------------------------- |
| `{topicBase}/gnss`            | Parsed GPS data as JSON                                                                   |
| `{topicBase}/gnss/last`       | Last known position as JSON (retained)                                                    |
| `{topicBase}/status`          | Device status (online/offline, LWT, retained)                                             |
| `{topicBase}/nmea/raw/{type}` | Raw NMEA sentences per type (`gga`, `rmc`, etc.)                                          |
| `{topicBase}/device/{item}`   | `hostname`, `network`, `version`, `capabilities`, `config` and `boot` (retained)          |
| `{topicBase}/wifi/rssi`       | WiFi signal strength in dBm, every 30 seconds                                             |
| `{topicBase}/server/nmea`     | NMEA TCP server clients, client limit and dropped sentences as JSON, every 10 seconds     |
| `{topicBase}/system/health`   | Free heap and uptime as JSON, every 60 seconds                                            |

[![License](https://img.shields.io/badge/License-Apache%202.0-blue.svg)](https://opensource.org/licenses/Apache-2.0)
