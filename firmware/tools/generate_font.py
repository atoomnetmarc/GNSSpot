#!/usr/bin/env python3
"""
Generate font_cp437_8x16.h — a GFXfont-compatible CP437 8x16 monospace
bitmap font for TFT_eSPI, rendered from a CP437 TTF via the pcface library
(https://github.com/susam/pcface).

Default font: ModernDOS8x16.ttf (CC0 / public domain)

GFXfont bitmap format (verified against TFT_eSPI drawChar loop):
  - Row-major: byte 0 = row 0, byte 1 = row 1, ..., byte 15 = row 15
  - Each byte: bit 7 = leftmost pixel, bit 0 = rightmost pixel
  - pcface make_bitmap returns exactly this format — no transpose needed!

Usage:
    python3 tools/generate_font.py --pcface-dir /pad/naar/pcface/src

Requires:
    - Pillow (PIL):  pip install Pillow
    - pcface v0.3.0 from https://github.com/susam/pcface

Output:
    lib/TftStatus/src/font_cp437_8x16.h
"""

import argparse
import os
import sys

FONT_WIDTH = 8
FONT_HEIGHT = 16
BYTES_PER_GLYPH = FONT_HEIGHT  # 16 rows × 1 byte each (8px = 1 byte)


def parse_args():
    p = argparse.ArgumentParser(
        description="Generate GFXfont CP437 8x16 header from pcface TTF")
    p.add_argument("--pcface-dir", required=True,
                   help="Path to pcface/src directory")
    p.add_argument("--ttf", default="ModernDOS8x16.ttf",
                   help="TTF filename (relative to font subdir)")
    p.add_argument("--font-dir", default="moderndos",
                   help="Font subdirectory within pcface font dir")
    p.add_argument("--output", default=None,
                   help="Output .h path (default: lib/TftStatus/src/font_cp437_8x16.h)")
    return p.parse_args()


def resolve_paths(args):
    """Resolve all input/output paths."""
    project_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    pcface_dir = os.path.abspath(args.pcface_dir)
    ttf_path = os.path.join(pcface_dir, "font", args.font_dir, args.ttf)
    if args.output:
        output_path = os.path.abspath(args.output)
    else:
        output_path = os.path.join(
            project_root, "lib", "TftStatus", "src", "font_cp437_8x16.h")
    return pcface_dir, ttf_path, output_path


def generate_font(args):
    """Generate the GFXfont C header file."""
    pcface_dir, ttf_path, output_path = resolve_paths(args)

    sys.path.insert(0, pcface_dir)
    import pcface  # noqa: E402

    chars = pcface.cp437()  # All 256 CP437 chars in order
    print(f"Rendering {len(chars)} glyphs from {ttf_path} ...")

    # pcface make_bitmap returns list of FONT_HEIGHT ints,
    # each int = one row, bit 7 = leftmost pixel.
    # GFXfont bitmap is row-major with exactly the same format.
    # No transpose needed — just cast each row int to uint8_t.
    row_bitmaps = pcface.make_bitmaps(chars, ttf_path, FONT_HEIGHT,
                                      FONT_WIDTH, FONT_HEIGHT)
    row_bitmaps[0] = row_bitmaps[32]  # NUL = blank

    # Build flat byte array and glyph offset table
    glyph_offsets = []
    all_bytes = bytearray()
    offset = 0

    for rows in row_bitmaps:
        glyph_offsets.append(offset)
        for row_val in rows:
            all_bytes.append(row_val & 0xFF)
        offset += FONT_HEIGHT

    total_bytes = len(all_bytes)
    print(f"Total bitmap data: {total_bytes} bytes ({len(chars)} glyphs x "
          f"{BYTES_PER_GLYPH} bytes)")

    # Write header file
    print(f"Writing {output_path} ...")
    os.makedirs(os.path.dirname(output_path), exist_ok=True)

    with open(output_path, "w", encoding="utf-8") as f:
        f.write(f"""/**
 * @file font_cp437_8x16.h
 * @brief GFXfont-compatible CP437 8x16 monospace bitmap font
 *
 * Rendered from {args.ttf} via pcface (https://github.com/susam/pcface).
 *
 * Contains all 256 CP437 code points including box-drawing characters.
 * Bitmap data is row-major (matches TFT_eSPI GFXfont drawChar loop).
 *
 * Include TFT_eSPI.h before this header (provides GFXfont/GFXglyph types).
 *
 * Usage:
 *   #include <TFT_eSPI.h>
 *   #include "font_cp437_8x16.h"
 *   tft.setFreeFont(&font_cp437_8x16);
 *   tft.drawChar(x, y, 0xC9, TFT_WHITE, TFT_BLUE, 1);  // ╔
 *
 * Font data derived from ModernDOS8x16.ttf (CC0) via pcface.
 * CC0 applies to the font glyph data in this file.
 */

#pragma once

#include <stdint.h>

// Glyph descriptors
static GFXglyph font_cp437_8x16_glyphs[] = {{
""")

        for i in range(256):
            f.write(f"    {{ {glyph_offsets[i]:4d}, {FONT_WIDTH}, "
                    f"{FONT_HEIGHT}, {FONT_WIDTH}, 0, 0 }}")
            if i < 255:
                char_repr = chars[i]
                if char_repr == '\\':
                    esc = '\\\\'
                elif char_repr == '\'':
                    esc = "\\'"
                elif ord(char_repr) < 32 or ord(char_repr) > 126:
                    esc = f"\\x{ord(char_repr):02X}"
                else:
                    esc = char_repr
                f.write(f",  // {i:3d} 0x{i:02X} '{esc}'\n")
            else:
                f.write(f"   // {i:3d} 0x{i:02X}\n")

        f.write("""};

// Bitmap data (row-major: byte N = row N, bit 7 = leftmost pixel)
static uint8_t font_cp437_8x16_bitmap[] = {
""")

        BYTES_PER_LINE = 16
        for i, byte_val in enumerate(all_bytes):
            f.write(f" 0x{byte_val:02X},")
            if (i + 1) % BYTES_PER_LINE == 0:
                f.write("\n")

        f.write("""};

// GFXfont structure
static GFXfont font_cp437_8x16 = {
    font_cp437_8x16_bitmap,
    font_cp437_8x16_glyphs,
    0,    // first (CP437 code point)
    255,  // last  (CP437 code point)
    16    // yAdvance (line height in pixels)
};
""")

    print(f"Done. Font size: {total_bytes} bytes bitmap + "
          f"{256 * 6} bytes glyph descriptors = "
          f"{total_bytes + 256 * 6} bytes total.")


if __name__ == "__main__":
    generate_font(parse_args())
