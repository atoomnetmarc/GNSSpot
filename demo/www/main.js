// Demo page: connects the emulated ESP32 to the virtual board and shows the result.

import { Board } from "./board.js";
import { Ili9341 } from "./ili9341.js";

const CONSOLE_LINES = 500;

const statusElement = document.getElementById("status");
const nmeaElement = document.getElementById("nmea");
const consoleElement = document.getElementById("console");

function showError(text) {
  statusElement.textContent = `The demo stopped: ${text}`;
  statusElement.className = "error";
}

function showOutput(text) {
  consoleElement.textContent = (consoleElement.textContent + text).split("\n").slice(-CONSOLE_LINES).join("\n");
  consoleElement.scrollTop = consoleElement.scrollHeight;
}

async function start() {
  const response = await fetch("firmware.bin");
  if (!response.ok) throw new Error(`cannot load the firmware (HTTP ${response.status})`);
  const firmware = await response.arrayBuffer();

  const channel = new MessageChannel();
  const display = new Ili9341(document.getElementById("display"));
  new Board(channel.port1, display, (sentences) => { nmeaElement.textContent = sentences.join("\n"); }, showError);

  const worker = new Worker("emulator-worker.js", { type: "module" });
  worker.onmessage = ({ data }) => (data.error ? showError(data.error) : showOutput(data.output));
  worker.onerror = (event) => showError(event.message);
  worker.postMessage({ firmware, board: channel.port2 }, [firmware, channel.port2]);
  statusElement.textContent = "Running. The start screen takes about 15 seconds.";
}

start().catch((error) => showError(error.message));
