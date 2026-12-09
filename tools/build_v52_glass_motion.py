#!/usr/bin/env python3
"""Extract only the moving highlights from Meowa's existing rain-on-glass WebP."""
# SPDX-License-Identifier: MIT
import hashlib
import pathlib
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageSequence
from scipy.ndimage import distance_transform_edt, maximum_filter, median_filter

# Verified against the painted room. The Meowa image's top left is (0, 14).
X, Y, W, H = 68, 20, 128, 120
FRAMES, FRAME_MS = 10, 215
SOURCE = "626c8be05b40b5f35d5d3fcce93fb2c89e055b8ddc9aafd731f2769581ba0dfb"


def build(source):
    if hashlib.sha256(source.read_bytes()).hexdigest() != SOURCE:
        raise ValueError("expected the checked Meowa glass clip")
    im = Image.open(source)
    if im.size != (246, 132) or not im.is_animated:
        raise ValueError("unexpected Meowa canvas")
    grey = np.stack([np.asarray(f.convert("L"), dtype=np.float32)
                     for f in ImageSequence.Iterator(im)])
    # White narrow streaks rise above nearby horizontal pixels. Subtract the
    # temporal median so static clouds and fixed dark window bars never bake in.
    streak = grey - median_filter(grey, size=(1, 1, 9), mode="nearest")
    transient = np.minimum(streak - np.median(streak, axis=0),
                           grey - np.median(grey, axis=0))
    # Stay inside glass even when rain/storm paintings differ slightly.
    stencil = Image.new("1", (246, 132))
    pen = ImageDraw.Draw(stencil)
    for pane in [
        [(92, 7), (116, 7), (116, 17), (87, 17)],
        [(141, 7), (180, 7), (183, 17), (141, 17)],
        [(83, 33), (116, 33), (116, 89), (69, 89)],
        [(141, 33), (187, 33), (194, 89), (141, 89)],
        [(69, 110), (116, 110), (116, 125), (66, 125)],
        [(141, 110), (194, 110), (196, 125), (141, 125)],
    ]:
        pen.polygon(pane, fill=1)
    feather = np.clip(distance_transform_edt(np.asarray(stencil)) / 3, 0, 1)
    # Keep long vertical streaks, not isolated animation noise. Dilate one
    # pixel vertically to preserve trails after downsampling.
    contrast = np.maximum(0, transient - 3)
    vertical = np.minimum(contrast, np.maximum(np.roll(contrast, 1, axis=1),
                                                np.roll(contrast, -1, axis=1)))
    alpha = np.minimum(156, 6.8 * maximum_filter(vertical, size=(1, 3, 1))) * feather
    area = alpha[:, Y - 14:Y - 14 + H, X:X + W]
    phases = np.linspace(im.n_frames // 7, im.n_frames * 6 // 7, FRAMES, dtype=int)
    pixels = np.full((H, W), (24 << 11) | (53 << 5) | 30, dtype="<u2").tobytes()
    payload = b"".join(pixels + area[i].astype(np.uint8).tobytes() for i in phases)
    if np.count_nonzero(area[phases] > 20) < 40 or len(np.unique(area, axis=0)) < FRAMES:
        raise ValueError("the input did not produce an animated rain layer")
    return (b"LWFA0001" + struct.pack("<HHI", 1, 1, 48 + len(payload))
            + struct.pack("<12sHHHHHHHHI", b"glass.rain", FRAMES, W, H, 0, 0,
                          0, FRAME_MS, 0, 48) + payload)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(f"usage: {sys.argv[0]} Meowa-animated.webp out.lwfa")
    pathlib.Path(sys.argv[2]).write_bytes(build(pathlib.Path(sys.argv[1])))
