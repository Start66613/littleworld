#!/usr/bin/env python3
"""Build the chest breathing strip for a new courtyard backdrop. Local, free.

The shipped `couple.day` / `couple.night` records are a 148x30 overlay placed at
scene (459, 263) with anchor (74, 15). Frame 0 is fully transparent and the
rest show the chest lifted by one pixel under a bell-shaped alpha, so the
couple appears to breathe without the backdrop ever being redrawn.

This rebuilds the same strip for a different backdrop: the alpha masks are
taken verbatim from the shipped record, only the colour comes from the new
image. Nothing is generated and no credits are spent.
"""
import argparse
import pathlib
import struct

import numpy as np
from PIL import Image

SOURCE_PACK = "dist/littleworld-v51-sd/littleworld/courtyard.lwfa"
SOURCE_KEY = "couple.day"
SCENE_X, SCENE_Y = 459, 263
LIFT = 1


def expand565(v):
    r = (v >> 11) & 0x1F
    g = (v >> 5) & 0x3F
    b = v & 0x1F
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], axis=-1).astype(np.uint8)


def to565(rgb):
    r = (rgb[..., 0].astype(np.uint16) >> 3) & 0x1F
    g = (rgb[..., 1].astype(np.uint16) >> 2) & 0x3F
    b = (rgb[..., 2].astype(np.uint16) >> 3) & 0x1F
    return ((r << 11) | (g << 5) | b).astype("<u2")


def read_source(path, key):
    blob = pathlib.Path(path).read_bytes()
    count = struct.unpack_from("<H", blob, 10)[0]
    for i in range(count):
        o = 16 + i * 32
        if blob[o:o + 12].split(b"\x00")[0].decode() != key:
            continue
        frames, w, h, ax, ay, _, ms, _, off = struct.unpack_from("<HHHHHHHHI", blob, o + 12)
        px = w * h
        alphas = []
        for f in range(frames):
            base = off + f * px * 3
            alphas.append(np.frombuffer(blob, dtype=np.uint8, count=px,
                                        offset=base + px * 2).reshape(h, w).copy())
        return alphas, (frames, w, h, ax, ay, ms)
    raise SystemExit(f"{key} not found in {path}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--backdrop", required=True)
    ap.add_argument("--key", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--source-pack", default=SOURCE_PACK)
    ap.add_argument("--source-key", default=SOURCE_KEY)
    a = ap.parse_args()

    if len(a.key.encode("ascii")) > 12:
        raise SystemExit(f"key {a.key!r} is longer than the 12-byte LWFA key field")

    alphas, (frames, w, h, ax, ay, ms) = read_source(a.source_pack, a.source_key)
    scene = np.asarray(Image.open(a.backdrop).convert("RGB"))
    need_y = SCENE_Y + LIFT + h
    if scene.shape[0] < need_y or scene.shape[1] < SCENE_X + w:
        raise SystemExit(f"backdrop {scene.shape[1]}x{scene.shape[0]} is too small for the strip")

    lifted = scene[SCENE_Y + LIFT:SCENE_Y + LIFT + h, SCENE_X:SCENE_X + w]
    colour = to565(lifted)

    payload = bytearray()
    for alpha in alphas:
        payload += colour.tobytes()
        payload += alpha.tobytes()

    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    table = 16 + 32
    header = b"LWFA0001" + struct.pack("<HHI", 1, 1, table + len(payload))
    record = a.key.encode()[:12].ljust(12, b"\x00") + struct.pack(
        "<HHHHHHHHI", frames, w, h, ax, ay, 0, ms, 0, table)
    blob = header + record + bytes(payload)
    (out / f"{a.key}.lwfa").write_bytes(blob)

    print(f"key={a.key} frames={frames} {w}x{h} anchor=({ax},{ay}) ms={ms} "
          f"scene_pos=({SCENE_X},{SCENE_Y}) lift={LIFT}px")
    print(f"pack={len(blob)} B")
    for i, alpha in enumerate(alphas):
        print(f"   f{i} alpha max={int(alpha.max())} mean={float(alpha[alpha > 0].mean()) if alpha.max() else 0:.1f}")


if __name__ == "__main__":
    main()
