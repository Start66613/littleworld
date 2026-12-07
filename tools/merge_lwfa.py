#!/usr/bin/env python3
"""Merge single-record LWFA files into one pack. Local, free.

Each `ambient_clip_pack.py` / `couple_breath_strip.py` run writes a one-record
pack. The firmware wants one file per scene state, so this concatenates them
and re-checks every constraint `find_clip()` enforces.
"""
import argparse
import pathlib
import struct

HEADER = struct.Struct("<8sHHI")
RECORD = struct.Struct("<12sHHHHHHHHI")
MAX_RECORDS = 48
MAX_CLIP_W, MAX_CLIP_H = 512, 384
MAX_FRAMES = 32


def read(path):
    blob = pathlib.Path(path).read_bytes()
    magic, version, count, length = HEADER.unpack_from(blob)
    if magic != b"LWFA0001" or version != 1 or length != len(blob):
        raise SystemExit(f"{path}: bad header")
    out = []
    for i in range(count):
        row = RECORD.unpack_from(blob, HEADER.size + i * RECORD.size)
        key = row[0].rstrip(b"\0").decode("ascii")
        frames, w, h, ax, ay, _, ms, _, off = row[1:]
        size = w * h * 3 * frames
        if off + size > len(blob):
            raise SystemExit(f"{path}: record {key} runs past the file")
        out.append((key, frames, w, h, ax, ay, ms, blob[off:off + size]))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("inputs", nargs="+")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()

    clips = []
    for p in a.inputs:
        clips += read(p)
    names = [c[0] for c in clips]
    if len(set(names)) != len(names):
        raise SystemExit(f"duplicate keys: {names}")
    if len(clips) > MAX_RECORDS:
        raise SystemExit(f"{len(clips)} records exceeds the {MAX_RECORDS} limit")

    table = HEADER.size + len(clips) * RECORD.size
    offset = table
    records = bytearray()
    payload = bytearray()
    for key, frames, w, h, ax, ay, ms, data in clips:
        if not (1 <= frames <= MAX_FRAMES):
            raise SystemExit(f"{key}: {frames} frames")
        if not (0 < w <= MAX_CLIP_W and 0 < h <= MAX_CLIP_H):
            raise SystemExit(f"{key}: {w}x{h}")
        if ax > w or ay > h:
            raise SystemExit(f"{key}: anchor {ax},{ay} outside {w}x{h}")
        if ms < 20:
            raise SystemExit(f"{key}: frame_ms {ms}")
        if frames > 1 and (w * h) % 2:
            raise SystemExit(f"{key}: {w}x{h} has an odd pixel count")
        if offset % 2:
            offset += 1
        records += key.encode("ascii")[:12].ljust(12, b"\0")
        records += struct.pack("<HHHHHHHHI", frames, w, h, ax, ay, 0, ms, 0, offset)
        payload += data
        offset += len(data)

    total = table + len(payload)
    blob = HEADER.pack(b"LWFA0001", 1, len(clips), total) + bytes(records) + bytes(payload)
    out = pathlib.Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)

    for key, frames, w, h, ax, ay, ms, data in clips:
        print(f"  {key:14s} {frames:2d} frames {w}x{h} anchor=({ax},{ay}) {ms} ms "
              f"{len(data):>9,} B")
    print(f"{out}: {len(clips)} records, {len(blob):,} B")
    read(out)
    print("readback: OK")


if __name__ == "__main__":
    main()
