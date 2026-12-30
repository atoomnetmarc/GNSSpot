#!/bin/sh
# Build the browser demo in demo/dist. Set PIO to use another PlatformIO command.
set -eu

EMULATOR_VERSION=1.7.0
EMULATOR_SHA256=de48ea776db8b91761fbb6391e6da060d19b20170d7da05eba759cfac81702b1
NVS_GENERATOR_VERSION=0.4.0
NVS_OFFSET=0x9000 # From the partition table
NVS_SIZE=0x5000

cd "$(dirname "$0")"
mkdir -p build
build=$PWD/build

# Firmware, with the settings from nvs.csv
PLATFORMIO_BUILD_DIR="$build/pio" "${PIO:-pio}" run -d ../firmware -e demo
[ -d build/venv ] || python3 -m venv build/venv
build/venv/bin/pip install --quiet "esp-idf-nvs-partition-gen==$NVS_GENERATOR_VERSION"
build/venv/bin/python -m esp_idf_nvs_partition_gen generate nvs.csv build/nvs.bin $NVS_SIZE

# Emulator
archive=build/esp-emu-$EMULATOR_VERSION-wasm.tar.gz
[ -f "$archive" ] || curl -fsSL -o "$archive" \
  "https://github.com/espressif/esp-emulator/releases/download/v$EMULATOR_VERSION/$(basename "$archive")"
echo "$EMULATOR_SHA256  $archive" | sha256sum -c -
tar xzf "$archive" -C build

# Site
rm -rf dist
cp -r www dist
mkdir dist/emulator
emulator=build/esp-emu-$EMULATOR_VERSION-wasm/www
cp -r "$emulator/pkg" "$emulator/vendor" "$emulator/cosim.js" dist/emulator/
rm dist/emulator/pkg/.gitignore
cp build/pio/demo/firmware.factory.bin dist/firmware.bin
dd if=build/nvs.bin of=dist/firmware.bin bs=1 seek=$((NVS_OFFSET)) conv=notrunc status=none

echo "Done. Start the demo with: python3 -m http.server -d demo/dist"
