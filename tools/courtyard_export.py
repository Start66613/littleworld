"""Export courtyard sprites as PNGs, for the animation service and for eyes.

The backdrop stores RGB565 little-endian after a 16 byte header; the sprites are
RGB565 plus an alpha plane. Both are expanded to 8 bit with the usual bit
replication, otherwise the values come out in the 0..31 range and everything
looks almost black.

The couple is not in the pack - they are painted into the backdrop - so they are
cut out of courtyard-day.lwr. That cut is what the breathing loop is generated
from and pasted back onto.
"""
import argparse
import os
import struct

import numpy as np
from PIL import Image

PACK = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard.lwfa'
DAY = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard-day.lwr'
OUT = r'build\courtyard-gen\actors'
COUPLE_BOX = (430, 120, 700, 470)


def expand565(values):
    r = (values >> 11) & 0x1F
    g = (values >> 5) & 0x3F
    b = values & 0x1F
    rgb = np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], axis=-1)
    return rgb.astype(np.uint8)


def clips(path):
    blob = open(path, 'rb').read()
    version, records = struct.unpack_from('<HH', blob, 8)
    found = {}
    for i in range(records):
        o = 16 + i * 32
        key = blob[o:o + 12].split(b'\x00')[0].decode()
        frames, w, h, ax, ay = struct.unpack_from('<HHHHH', blob, o + 12)
        offset = struct.unpack_from('<I', blob, o + 28)[0]
        found[key] = (blob, frames, w, h, ax, ay, offset)
    return found


def frame_image(entry, index):
    blob, frames, w, h, ax, ay, offset = entry
    base = offset + index * w * h * 3
    rgb = np.frombuffer(blob, dtype='<u2', count=w * h, offset=base).reshape(h, w)
    alpha = np.frombuffer(blob, dtype=np.uint8, count=w * h, offset=base + w * h * 2).reshape(h, w)
    image = Image.fromarray(expand565(rgb), 'RGB').convert('RGBA')
    image.putalpha(Image.fromarray(alpha, 'L'))
    return image


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--pack', default=PACK)
    parser.add_argument('--out', default=OUT)
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)
    for key, entry in clips(args.pack).items():
        image = frame_image(entry, 0)
        image.save(os.path.join(args.out, f'{key}.png'))
        ground = Image.new('RGBA', image.size, (196, 178, 150, 255))
        ground.alpha_composite(image)
        ground.convert('RGB').save(os.path.join(args.out, f'{key}-on-ground.png'))
        print(f'{key}: {image.size}')

    day = open(DAY, 'rb').read()
    width, height = 1024, 600
    values = np.frombuffer(day, dtype='<u2', count=width * height, offset=16).reshape(height, width)
    style = Image.fromarray(expand565(values), 'RGB')
    style = style.crop(COUPLE_BOX)
    style.save(os.path.join(args.out, 'couple-crop.png'))
    print('couple:', style.size)


if __name__ == '__main__':
    main()
