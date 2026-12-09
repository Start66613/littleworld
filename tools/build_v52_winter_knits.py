#!/usr/bin/env python3
"""Convert the LittleWorld paired knitwear donor into a bounded LWW1 clip.

The production input is the 254:226 seated-pose guide with the flat cyan matte.
The matte/geometry rules here are specific to the approved seated stock, not a
general portrait or image editor. The published TF add-on contains the result.
"""
# SPDX-License-Identifier: MIT
import argparse
import struct
from pathlib import Path

import numpy as np
from PIL import Image

DONOR_SIZE = (254, 226)
POSE_BOX = (12, 0, 244, 226)
WIDTH, HEIGHT = 232, 232
SCENE_X, SCENE_Y = 400, 144
MATTE = np.array([108, 164, 189], dtype=np.int32)


def render(source):
    donor = Image.open(source).convert("RGB").resize(DONOR_SIZE, Image.Resampling.NEAREST)
    pixels = np.asarray(donor.crop(POSE_BOX), dtype=np.int32)
    # The matte is a unique cool cyan; no cool cyan is used in the outfit.
    matte = ((np.abs(pixels - MATTE).max(axis=2) < 46) &
             (pixels[:, :, 2] - pixels[:, :, 0] > 43) &
             (pixels[:, :, 1] - pixels[:, :, 0] > 30))
    rgba = np.zeros((HEIGHT, WIDTH, 4), dtype=np.uint8)
    rgba[3:229, :, :3] = pixels
    rgba[3:229, :, 3] = np.where(matte, 0, 255)
    if not (0.3 < np.count_nonzero(rgba[:, :, 3]) / (WIDTH * HEIGHT) < 0.8):
        raise ValueError("unexpected foreground mask; inspect the render before packing")
    rgba[rgba[:, :, 3] == 0] = 0
    return rgba


def frames(rgba):
    y, x = np.indices((HEIGHT, WIDTH))
    # Quiet shoulder/chest rise. Neck, hands in laps and feet stay rooted;
    # the two torsos are intentionally a frame apart.
    centers = [(68, 112), (167, 113)]
    for a, b in ((0, 0), (2, 1), (1, 2)):
        dy = np.zeros_like(y)
        for (cx, cy), amplitude in zip(centers, (a, b)):
            lens = np.clip(1.18 - ((x - cx) / 42)**2 - ((y - cy) / 30)**2, 0, 1)
            dy = np.maximum(dy, np.rint(lens * amplitude).astype(int))
        yield rgba[np.minimum(y + dy, HEIGHT - 1), x]


def packed(frame):
    c = frame[:, :, :3].astype(np.uint16)
    rgb = ((c[:, :, 0] >> 3) << 11) | ((c[:, :, 1] >> 2) << 5) | (c[:, :, 2] >> 3)
    return rgb.astype("<u2").tobytes() + frame[:, :, 3].tobytes()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("clip", type=Path)
    p.add_argument("--preview", type=Path)
    args = p.parse_args()
    rendered = list(frames(render(args.source)))
    args.clip.write_bytes(struct.pack("<4s6H", b"LWW1", WIDTH, HEIGHT, SCENE_X, SCENE_Y, 3, 0)
                          + b"".join(map(packed, rendered)))
    if args.preview:
        Image.fromarray(rendered[0], mode="RGBA").save(args.preview)


if __name__ == "__main__":
    main()
