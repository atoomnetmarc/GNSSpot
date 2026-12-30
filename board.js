// The parts around the ESP32: the display and the GNSS receiver.
//
// The board talks to the emulator with the co-simulation messages of esp-emu
// (proto/esp_cosim.proto in the esp-emulator repository).

import protobuf from "./emulator/vendor/esp_cosim_pb.js";
import { unpackFrame } from "./emulator/cosim.js";
import { nmeaSentences } from "./gnss.js";

const { BusOp, EmulatorMessage, ProtoVersion } = protobuf.esp_cosim.v1;

// Same pins as firmware/platformio.ini
const PIN = { tftCs: 15, tftDc: 14, tftSclk: 18, tftMosi: 23, gnssRx: 16, gnssTx: 17, pps: 4 };

const SECOND_NS = 1e9;
const PULSE_NS = 0.1 * SECOND_NS;
const NMEA_DELAY_NS = 0.15 * SECOND_NS;

export class Board {
  /**
   * @param {MessagePort} port channel to the emulator
   * @param {import("./ili9341.js").Ili9341} display
   * @param {(sentences: string[]) => void} onNmea called with the sentences of each second
   * @param {(reason: string) => void} onError called when the emulator refuses the board
   */
  constructor(port, display, onNmea, onError) {
    this.port = port;
    this.display = display;
    this.onNmea = onNmea;
    this.onError = onError;
    port.onmessage = (event) => this.receive(new Uint8Array(event.data));
    this.send({
      register: {
        protoVersion: ProtoVersion.PROTO_VERSION_CURRENT,
        name: "gnsspot-board",
        claims: [
          { spi: { csPin: PIN.tftCs, clkPin: PIN.tftSclk, mosiPin: PIN.tftMosi } },
          { uart: { txPin: PIN.gnssTx, rxPin: PIN.gnssRx } },
          { gpio: { drivePins: 1 << PIN.pps } },
        ],
      },
    });
    this.drivePps(0, false);
  }

  /** Emulated time starts at zero on each chip reset. */
  restartClock() {
    this.startSecond = Math.floor(Date.now() / 1000);
    this.pulsedSecond = 0;
    this.reportedSecond = 0;
  }

  send(message) {
    const bytes = EmulatorMessage.encode(EmulatorMessage.create(message)).finish().slice();
    this.port.postMessage(bytes.buffer, [bytes.buffer]);
  }

  receive(frame) {
    const message = EmulatorMessage.decode(unpackFrame(frame).payload);
    if (message.busRequest) this.onSpi(message.busRequest);
    else if (message.clockSync) this.onClock(Number(message.simTimeNs));
    else if (message.chipReset) this.restartClock();
    else if (message.registerAck) this.onRegistered(message.registerAck);
  }

  onRegistered({ accepted, rejectReason }) {
    if (accepted) this.restartClock();
    else this.onError(rejectReason);
  }

  onSpi({ correlationId, spi }) {
    const isData = Boolean((BigInt(spi.pinLevels.toString()) >> BigInt(PIN.tftDc)) & 1n);
    this.display.transfer(spi.tx, isData);
    if (spi.rxLen) {
      this.send({ busReply: { correlationId, ack: true, data: new Uint8Array(spi.rxLen), op: BusOp.BUS_OP_SPI } });
    }
  }

  onClock(nowNs) {
    // Schedule the pulse of the next second ahead of time, so that it is exact
    const nextSecond = Math.floor(nowNs / SECOND_NS) + 1;
    if (nextSecond > this.pulsedSecond) {
      this.pulsedSecond = nextSecond;
      this.drivePps(nextSecond * SECOND_NS, true);
      this.drivePps(nextSecond * SECOND_NS + PULSE_NS, false);
    }

    const second = Math.floor((nowNs - NMEA_DELAY_NS) / SECOND_NS);
    if (second > this.reportedSecond) {
      this.reportedSecond = second;
      const sentences = nmeaSentences(new Date((this.startSecond + second) * 1000));
      this.send({ simTimeNs: nowNs, uartRx: { data: new TextEncoder().encode(`${sentences.join("\r\n")}\r\n`) } });
      this.onNmea(sentences);
    }
  }

  drivePps(atNs, level) {
    this.send({ simTimeNs: atNs, gpioDrive: { pin: PIN.pps, level } });
  }
}
