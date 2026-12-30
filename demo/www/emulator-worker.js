// Runs the ESP32 emulator, so that the page stays responsive.
//
// Receives { firmware: ArrayBuffer, board: MessagePort }.
// Posts { output: string } for serial output and { error: string } when the emulator stops.

import init, { WasmEmulator } from "./emulator/pkg/esp_emu.js";
import { CosimPump } from "./emulator/cosim.js";

// Same network as nvs.csv
const WIFI_SSID = "GNSSpot-demo";
const CLOCK_INTERVAL_US = 10000;

const postError = (error) => postMessage({ error: String(error?.message ?? error) });

async function run({ firmware, board }) {
  await init();
  const emulator = new WasmEmulator("esp32");
  emulator.load_default_rom();
  emulator.set_wifi_config(WIFI_SSID, "");
  emulator.load_firmware(new Uint8Array(firmware));

  const pump = new CosimPump(emulator, { board }, CLOCK_INTERVAL_US);
  if (!(await pump.waitForDevice())) throw new Error("The virtual board does not respond");
  pump.start((output) => postMessage({ output }), postError);
}

onmessage = (event) => run(event.data).catch(postError);
