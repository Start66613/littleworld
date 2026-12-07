#!/usr/bin/env python3
"""Bake the courtyard's wind elements out of the painting itself.

The yard is one still painting, so nothing on the wall moves. Meowa can animate a
region (``anim v2 --local-region``) and ``tools/ambient_clip_pack.py`` packs the
result, but that costs credits per element per scene, and there are four scenes.

This tool takes the cheap road first: it cuts the regions that should move
straight out of the backdrop, gives each a feathered alpha border, and writes a
one-frame clip per element into ``wind.lwfa``. The firmware then slides each clip
one or two pixels with its own phase. The feather is what makes that read as a
breeze rather than a copy sliding: the middle of the crop is opaque and moves, the
border fades to nothing, and what shows through is the painting underneath.

Upgrade path: replace any element with a real Meowa clip of the same name and
geometry - the pack format is identical, the firmware does not care where the
frames came from.

Usage:
  courtyard_wind_pack.py --scene day:dist/.../courtyard-day.lwr \
                         --scene night:dist/.../courtyard-night.lwr \
                         --out dist/.../wind.lwfa --preview build/wind
"""
import argparse
import pathlib
import struct
import sys

import numpy as np
from PIL import Image

WIDTH, HEIGHT = 1024, 600
ROOM_HEADER = 16
FEATHER = 22

# The regions that should move, one entry per element. Coordinates are in the
# 1024x600 painting; the sway amplitude lives in the firmware, not here.
ELEMENTS = [
    # key,        x,    y,   w,   h    what it is (chosen off a coordinate grid
    #                                   drawn on the painting, see build/wind/day-grid.png)
    ("vine",     296,    0, 108, 245),   # ivy hanging down the wall
    ("bush",     762,  196, 148, 140),   # hydrangea heads, above the pot rim
    ("ivy",      868,    0, 100, 150),   # ivy over the gate frame
    ("grass",      0,  470, 250, 130),   # flowers and grass along the bottom left
    ("bloom",     16,  186, 180, 110),   # window box (short key: 12-byte limit)
]


def read_lwr(path):
    blob = pathlib.Path(path).read_bytes()
    if len(blob) < ROOM_HEADER + WIDTH * HEIGHT * 2 or blob[:8] != b"LWSR0001":
        raise SystemExit(f"{path}: not a 1024x600 LWSR0001 backdrop")
    w, h = struct.unpack_from("<HH", blob, 8)
    if (w, h) != (WIDTH, HEIGHT):
        raise SystemExit(f"{path}: {w}x{h}, expected {WIDTH}x{HEIGHT}")
    pixels = np.frombuffer(blob, dtype="<u2", count=WIDTH * HEIGHT, offset=ROOM_HEADER)
    return pixels.reshape(HEIGHT, WIDTH).copy()


def to_rgb565_and_alpha(rgb565, alpha):
    return rgb565.astype("<u2"), alpha.astype(np.uint8)


def feather_mask(w, h, inset=FEATHER):
    """Alpha ramp: 0 at the border, 255 from `inset` pixels inwards."""
    yy, xx = np.mgrid[0:h, 0:w]
    edge = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
    alpha = np.clip(edge / float(inset), 0.0, 1.0)
    return (alpha * 255.0).round().astype(np.uint8)


def pack_clip(key, rgb565, alpha):
    if rgb565.shape[0] > 384 or rgb565.shape[1] > 512:
        raise SystemExit(f"{key}: {rgb565.shape[1]}x{rgb565.shape[0]} exceeds the firmware limit")
    if rgb565.shape[0] * rgb565.shape[1] % 2:
        raise SystemExit(f"{key}: odd pixel count, the pack requires even for multi-frame")
    return (rgb565.astype("<u2").tobytes()) + alpha.astype(np.uint8).tobytes()


def write_pack(path, records):
    """LWFA0001: 16-byte header, 32-byte records, payload behind them."""
    header = struct.pack("<8sHHI", b"LWFA0001", 1, len(records), 0)
    payload_at = len(header) + 32 * len(records)
    records_blob = b""
    payload = b""
    for key, w, h, frame_ms, blob, anchor_x, anchor_y in records:
        key_bytes = key.encode("ascii")
        if len(key_bytes) > 12:
            raise SystemExit(f"{key}: key longer than 12 bytes")
        # 12 key, frames, w, h, anchor_x, anchor_y, reserved, frame_ms, reserved, offset
        # -- the exact 32 bytes find_clip() walks.
        records_blob += struct.pack("<12sHHHHHHHHI", key_bytes.ljust(12, b"\0"), 1, w, h,
                                    anchor_x, anchor_y, 0, frame_ms, 0,
                                    payload_at + len(payload))
        payload += blob
    total = payload_at + len(payload)
    header = struct.pack("<8sHHI", b"LWFA0001", 1, len(records), total)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(header + records_blob + payload)
    return total


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("--scene", action="append", required=True,
                        help="name:path to a .lwr backdrop, e.g. day:.../courtyard-day.lwr")
    parser.add_argument("--out", required=True, help="output .lwfa path")
    parser.add_argument("--preview", help="directory for PNG previews of the crops")
    parser.add_argument("--frame-ms", type=int, default=100)
    args = parser.parse_args(argv)

    scenes = {}
    for item in args.scene:
        name, _, path = item.partition(":")
        if not path:
            raise SystemExit(f"--scene {item}: expected name:path")
        scenes[name] = read_lwr(path)

    preview = pathlib.Path(args.preview) if args.preview else None
    if preview:
        preview.mkdir(parents=True, exist_ok=True)

    records = []
    for key, x, y, w, h in ELEMENTS:
        for scene_name, pixels in scenes.items():
            crop = pixels[y:y + h, x:x + w]
            alpha = feather_mask(w, h)
            blob = pack_clip(key, crop, alpha)
            records.append((f"{key}.{scene_name}", w, h, args.frame_ms, blob, 0, h - 1))
            if preview:
                rgb = np.stack([
                    ((crop >> 11) & 31) * 255 // 31,
                    ((crop >> 5) & 63) * 255 // 63,
                    (crop & 31) * 255 // 31], axis=-1).astype(np.uint8)
                rgba = np.dstack([rgb, alpha])
                Image.fromarray(rgba, "RGBA").save(preview / f"{key}.{scene_name}.png")

    total = write_pack(pathlib.Path(args.out), records)
    print(f"wrote {args.out}: {len(records)} clips, {total} bytes")
    for key, w, h, _ms, blob, _ax, _ay in records:
        print(f"  {key:<16} {w:>3}x{h:<3} {len(blob):>7} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
