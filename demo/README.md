# GNSSpot browser demo

This demo runs the GNSSpot firmware on an emulated ESP32 in the browser. The page shows the TFT display and the NMEA sentences of a dummy GNSS receiver. The visitor installs nothing.

# Build and run

You need PlatformIO, Python 3 and curl.

```
./build.sh
python3 -m http.server -d dist
```

Open <http://localhost:8000>. The folder `dist` is a static site, so any web server can host it.

# How it works

| File | Purpose |
| ---- | ------- |
| `build.sh` | Builds the firmware, downloads the emulator and puts the site in `dist` |
| `nvs.csv` | Settings in the firmware image: the emulated WiFi network |
| `www/main.js` | Connects the page, the board and the emulator |
| `www/emulator-worker.js` | Runs the emulator in a web worker |
| `www/board.js` | Virtual board: SPI display, GNSS serial port and PPS pulse |
| `www/ili9341.js` | Draws the display commands on a canvas |
| `www/gnss.js` | Makes the NMEA sentences: the dox-free position with a small drift |

The emulator is [esp-emu](https://github.com/espressif/esp-emulator) by Espressif (Apache-2.0). It emulates UART0 and UART1, so the PlatformIO environment `demo` connects the GNSS receiver to `Serial1`.

The emulated WiFi network has no internet access. The web UI, MQTT and the NMEA server are not reachable from outside the page.
