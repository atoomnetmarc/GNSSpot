// Runs the ESP32 emulator, so that the page stays responsive.
//
// Receives { firmware: ArrayBuffer, nvs: Uint8Array | null, board: MessagePort } once,
// then { input: string } for serial input.
// Posts { output: string } for serial output, { nvs: Uint8Array } when the settings change
// and { error: string } when the emulator stops.

import init, { WasmEmulator } from "./emulator/pkg/esp_emu.js";
import { CosimPump } from "./emulator/cosim.js";

// Same network as nvs.csv
const WIFI_SSID = "GNSSpot-demo";
const CLOCK_INTERVAL_US = 10000;

// Same partition as in build.sh
const NVS_OFFSET = 0x9000;
const NVS_SIZE = 0x5000;
const NVS_CHECK_INTERVAL_MS = 1000;

let emulator;

const postError = (error) => postMessage({ error: String(error?.message ?? error) });

const readNvs = () => emulator.flash_state().slice(NVS_OFFSET, NVS_OFFSET + NVS_SIZE);

/** Returns a function that posts the settings when they differ from the last time. */
function nvsWatcher() {
  let last = readNvs();
  let nextCheck = 0;
  return () => {
    if (performance.now() < nextCheck) return;
    nextCheck = performance.now() + NVS_CHECK_INTERVAL_MS;
    const nvs = readNvs();
    if (nvs.every((byte, i) => byte === last[i])) return;
    last = nvs;
    postMessage({ nvs });
  };
}

async function run({ firmware, nvs, board }) {
  await init();
  const flash = new Uint8Array(firmware);
  if (nvs) flash.set(nvs, NVS_OFFSET);

  const machine = new WasmEmulator("esp32");
  machine.load_default_rom();
  machine.set_wifi_config(WIFI_SSID, "");
  machine.load_firmware(flash);
  emulator = machine;

  const pump = new CosimPump(emulator, { board }, CLOCK_INTERVAL_US);
  if (!(await pump.waitForDevice())) throw new Error("The virtual board does not respond");
  pump.start((output) => postMessage({ output }), postError, { onBatch: nvsWatcher() });
}

onmessage = ({ data }) => {
  if (data.firmware) run(data).catch(postError);
  else emulator?.uart_input(new TextEncoder().encode(data.input));
};
