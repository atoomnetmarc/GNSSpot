// ILI9341 display: decodes the SPI commands and pixels of the firmware into a canvas.
//
// The firmware sends pixels in landscape coordinates, so the memory access
// setting (MADCTL) needs no handling here.

const CASET = 0x2a;
const RASET = 0x2b;
const RAMWR = 0x2c;

export class Ili9341 {
  constructor(canvas) {
    this.canvas = canvas;
    this.context = canvas.getContext("2d");
    this.image = this.context.createImageData(canvas.width, canvas.height);
    this.pixels = new Uint32Array(this.image.data.buffer);
    this.command = 0;
    this.args = [];
    this.columns = [0, canvas.width - 1];
    this.rows = [0, canvas.height - 1];
    this.x = 0;
    this.y = 0;
    this.highByte = null;
    this.paintPending = false;
  }

  /** Handle the bytes of one SPI transfer. `isData` is the level of the D/C pin. */
  transfer(bytes, isData) {
    for (const byte of bytes) {
      if (!isData) {
        this.startCommand(byte);
      } else if (this.command === RAMWR) {
        this.pixelByte(byte);
      } else {
        this.args.push(byte);
        this.setWindow();
      }
    }
  }

  startCommand(command) {
    this.command = command;
    this.args = [];
    if (command === RAMWR) {
      this.x = this.columns[0];
      this.y = this.rows[0];
      this.highByte = null;
    }
  }

  setWindow() {
    if (this.args.length !== 4) return;
    const [a, b, c, d] = this.args;
    const range = [(a << 8) | b, (c << 8) | d];
    if (this.command === CASET) this.columns = range;
    if (this.command === RASET) this.rows = range;
  }

  pixelByte(byte) {
    if (this.highByte === null) {
      this.highByte = byte;
      return;
    }
    this.drawPixel((this.highByte << 8) | byte);
    this.highByte = null;
  }

  drawPixel(rgb565) {
    if (this.x < this.canvas.width && this.y < this.canvas.height) {
      const red = ((rgb565 >> 11) * 255) / 31;
      const green = (((rgb565 >> 5) & 63) * 255) / 63;
      const blue = ((rgb565 & 31) * 255) / 31;
      this.pixels[this.y * this.canvas.width + this.x] = (255 << 24) | (blue << 16) | (green << 8) | red;
      this.schedulePaint();
    }
    if (++this.x > this.columns[1]) {
      this.x = this.columns[0];
      if (++this.y > this.rows[1]) this.y = this.rows[0];
    }
  }

  schedulePaint() {
    if (this.paintPending) return;
    this.paintPending = true;
    requestAnimationFrame(() => {
      this.paintPending = false;
      this.context.putImageData(this.image, 0, 0);
    });
  }
}
