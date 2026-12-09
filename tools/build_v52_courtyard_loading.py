#!/usr/bin/env python3
"""Center-crop the approved loading art and emit a 75 KiB RGB565 flash array."""
# SPDX-License-Identifier: MIT
from argparse import ArgumentParser
from pathlib import Path
from PIL import Image, ImageOps

WIDTH, HEIGHT = 256, 150

def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with Image.open(args.image) as source:
        if source.width < WIDTH or source.height < HEIGHT:
            parser.error("the source artwork must be at least 256×150")
        art = ImageOps.fit(source.convert("RGB"), (WIDTH, HEIGHT), Image.Resampling.BOX)
        raw = art.tobytes()
        pixels = [(r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)
                  for r, g, b in zip(raw[0::3], raw[1::3], raw[2::3])]
    lines = ["/* Generated RGB565 artwork. Build with tools/build_v52_courtyard_loading.py. */"]
    for i in range(0, len(pixels), 16):
        lines.append("    " + ",".join(f"0x{v:04x}" for v in pixels[i:i + 16]) + ",")
    args.output.write_text("\n".join(lines) + "\n", encoding="ascii")

if __name__ == "__main__":
    main()
