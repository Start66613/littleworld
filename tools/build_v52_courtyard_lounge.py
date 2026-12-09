#!/usr/bin/env python3
"""Build the optional clear-yard lounge portrait from the approved paired WebP.

Usage: python tools/build_v52_courtyard_lounge.py APPROVED.webp CARD/littleworld/weather
Requires Pillow, NumPy and SciPy. Does not change the original plates.
"""
import argparse
from pathlib import Path
import struct
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "assets-src/courtyard-2026-12-06"
EXPECTED = {"day": 0xE3347ECB, "night": 0x66E98337}


def shade_scene(background, night):
    mask = Image.new("L", background.size)
    draw = ImageDraw.Draw(mask)
    for x in (466, 603):
        draw.ellipse((x - 34, 316, x + 36, 331), fill=98 if night else 80)
        draw.ellipse((x - 41, 422, x + 36, 428), fill=78 if night else 64)
    shade = Image.new("RGBA", background.size, (34, 24, 25))
    shade.putalpha(mask.filter(ImageFilter.GaussianBlur(4.2)))
    return Image.alpha_composite(background.convert("RGBA"), shade)


def local_night(actor, day, night, position):
    def smooth(image):
        return gaussian_filter(np.asarray(image, dtype=np.float64) / 255, (13, 13, 0))

    ratio = np.clip((smooth(night) + 0.035) / (smooth(day) + 0.055), 0.18, 1.13)
    x, y = position
    channels = np.asarray(actor, dtype=np.float64).copy()
    channels[:, :, :3] *= ratio[y : y + actor.height, x : x + actor.width]
    return Image.fromarray(np.clip(np.rint(channels), 0, 255).astype("uint8"))


def lwr(image):
    rgb = np.asarray(image.convert("RGB")).astype(np.uint16)
    packed = ((rgb[:, :, 0] >> 3) << 11) | ((rgb[:, :, 1] >> 2) << 5) | (rgb[:, :, 2] >> 3)
    return b"LWSR0001" + struct.pack("<HHI", 1024, 600, 0) + packed.astype("<u2").tobytes()


def build(approved, output):
    def empty(phase):
        with Image.open(ART / f"courtyard-{phase}.png") as source:
            if source.size != (1024, 600):
                raise ValueError("the authored empty plate must be the 1024x600 release image")
            return source.convert("RGB")

    day, night = empty("day"), empty("night")
    with Image.open(approved) as clip:
        if clip.size != (224, 240) or getattr(clip, "n_frames", 1) != 16:
            raise ValueError("expected the approved 224x240, sixteen-frame paired lounge asset")
        actor = clip.convert("RGBA").resize((302, 324), Image.Resampling.LANCZOS)
    position = (383, 109)
    shaded_night = local_night(actor, day, night, position)
    assets = {}
    for phase, scene, subjects in (("day", day, actor), ("night", night, shaded_night)):
        composite = shade_scene(scene, phase == "night")
        composite.alpha_composite(subjects, position)
        pixels = lwr(composite)
        crc = zlib.crc32(pixels)
        if crc != EXPECTED[phase]:
            raise ValueError(f"unexpected {phase} CRC {crc:08x}; only approved images may be packaged")
        assets[phase] = pixels

    output.mkdir(parents=True, exist_ok=True)
    for phase, pixels in assets.items():
        (output / f"courtyard-lounge-{phase}.lwr").write_bytes(pixels)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("approved", type=Path)
    parser.add_argument("output", type=Path)
    arguments = parser.parse_args()
    build(arguments.approved, arguments.output)
