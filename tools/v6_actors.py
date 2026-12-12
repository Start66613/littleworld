#!/usr/bin/env python3
"""Build a private, lossless RGB565+A8 Little World native motion bank.

Reads only reviewed local exports. No API calls or raw source art in the repo.
The existing Dot LWB2 and LPC1 sidecars are decoded and verified before import.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path

import lz4.block
import numpy as np
from PIL import Image, ImageSequence

ROOT = Path(__file__).resolve().parents[1]
CHARS = ROOT / "assets/visual-v4-2/characters"
CLIPS = ("idle", "rise", "down", "left", "right", "up", "down_left", "down_right",
         "up_left", "up_right", "take", "read", "put", "cat", "spine")
REVIEWED = {
    "rise_a": "f6c7fe75f71b1f24", "rise_b": "4fe0c3a82ea23e66",
    "take_b": "2168ec35de967c34", "read_b": "c2b3d26cf4794477",
}
DESCRIPTOR = struct.Struct("<BBHHhhHHIIH")


def reviewed(root: Path) -> dict[str, Path]:
    """Select by content, never by account order or guessed job IDs."""
    by_hash = {}
    for f in root.rglob("01_*"):
        if f.suffix.lower() in (".webp", ".png") and f.stat().st_size < 1_000_000:
            by_hash[hashlib.sha256(f.read_bytes()).hexdigest()[:16]] = f
    missing = set(REVIEWED.values()) - by_hash.keys()
    if missing:
        raise ValueError(f"Missing reviewed final outputs: {sorted(missing)}")
    return {key: by_hash[digest] for key, digest in REVIEWED.items()}


def frames(path: Path) -> list[Image.Image]:
    with Image.open(path) as im:
        return [f.convert("RGBA") for f in ImageSequence.Iterator(im)]


def unpack_frame(data: bytes, w: int, h: int) -> Image.Image:
    if len(data) != 3 * w * h:
        raise ValueError("invalid frame extent")
    p = np.frombuffer(data, "<u2", w * h)
    a = np.frombuffer(data, np.uint8, w * h, 2 * w * h)
    # Replicate the original bits so requantization is exact.
    c = np.column_stack(((p >> 11) * 8, ((p >> 5) & 63) * 4, (p & 31) * 8, a))
    return Image.fromarray(c.reshape(h, w, 4).astype(np.uint8))


def decompress(data: bytes, expected: int) -> bytes:
    if not data or data[0] != 1:
        raise ValueError("unrecognized LWB2 codec")
    out = bytearray()
    i = 1
    while i < len(data):
        tag = data[i]
        i += 1
        if tag < 128:
            if i + tag + 1 > len(data):
                raise ValueError("truncated literal")
            out.extend(data[i:i + tag + 1])
            i += tag + 1
        else:
            back, = struct.unpack_from("<H", data, i)
            i += 2
            if not 0 < back <= len(out):
                raise ValueError("bad match")
            for _ in range((tag & 127) + 4):
                out.append(out[-back])
        if len(out) > expected:
            raise ValueError("frame overflow")
    if len(out) != expected:
        raise ValueError("frame short")
    return bytes(out)


def dot_books(f: Path):
    data = f.read_bytes()
    if data[:8] != b"LWB2\x04\x01\x00\x00":
        raise ValueError("requires the native male LWB2, not a renamed female pack")
    offset = 40 + 49 * 16
    index = 40
    for cid, name in enumerate(("spine", "take", "read", "put")):
        w, h, x, y, n, ms, pad = struct.unpack_from("<BBBBBHB", data, 8 + cid * 8)
        if not (w <= 160 and h <= 240 and n == (1 if cid == 0 else 16) and not pad):
            raise ValueError("bad book geometry")
        images = []
        for _ in range(n):
            at, length, crc, duration = struct.unpack_from("<4I", data, index)
            index += 16
            src = data[at:at + length]
            if at != offset or duration != ms or len(src) != length or zlib.crc32(src) != crc:
                raise ValueError("bad book frame")
            offset += length
            images.append(unpack_frame(decompress(src, w * h * 3), w, h))
        yield name, images, (x, y), ms
    if offset != len(data):
        raise ValueError("unaccounted book bytes")


def dot_cat(f: Path):
    data = f.read_bytes()
    if len(data) != 2069840 or data[:10] != b"LPC1\xdc\x00\xc4\x00\x10\x00":
        raise ValueError("invalid native cat interaction")
    result = []
    for i, crc in enumerate(struct.unpack_from("<16I", data, 16)):
        block = data[80 + i * 129360:80 + (i + 1) * 129360]
        if zlib.crc32(block) != crc:
            raise ValueError("bad cat interaction frame")
        result.append(unpack_frame(block, 220, 196))
    return result


def encode(im: Image.Image) -> bytes:
    """One independently decodable raw LZ4 block per RGB565+A8 frame."""
    pixels = np.asarray(im, dtype=np.uint16).reshape(-1, 4)
    color = (((pixels[:, 0] >> 3) << 11) | ((pixels[:, 1] >> 2) << 5) |
             (pixels[:, 2] >> 3)).astype("<u2")
    alpha = pixels[:, 3].astype("u1")
    color[alpha == 0] = 0
    plain = color.tobytes() + alpha.tobytes()
    data = lz4.block.compress(plain, store_size=False, mode="high_compression", compression=10)
    if lz4.block.decompress(data, uncompressed_size=len(plain)) != plain:
        raise ValueError("lossy frame")
    return data


class Bank:
    def __init__(self):
        self.blocks = []
        self.info = []

    def add(self, actor, name, images, anchor, ms):
        if not 1 <= len(images) <= 32 or not 32 <= ms <= 500:
            raise ValueError("invalid timing")
        a = [im.getchannel("A").getbbox() for im in images]
        if not all(a) or len(set(im.size for im in images)) != 1:
            raise ValueError("blank or incompatible frame")
        # The union of ALL bounds and a shared anchor, never per-frame centering.
        x0, y0 = min(x[0] for x in a), min(x[1] for x in a)
        x0 = min(x0, anchor[0])
        y0 = min(y0, anchor[1])
        x1, y1 = max(x[2] for x in a), max(x[3] for x in a)
        x1 = max(x1, anchor[0] + 1)
        y1 = max(y1, anchor[1])
        x1 += (x1 - x0) % 2
        width, height = x1 - x0, y1 - y0
        if not 2 <= width <= 224 or not 1 <= height <= 240:
            raise ValueError(f"oversize {actor} {name} {width} {height}")
        chunk = bytearray((len(images) + 1) * 4)
        for i, im in enumerate(images):
            struct.pack_into("<I", chunk, i * 4, len(chunk))
            chunk.extend(encode(im.crop((x0, y0, x1, y1))))
        struct.pack_into("<I", chunk, len(images) * 4, len(chunk))
        self.info.append((actor, CLIPS.index(name), width, height, anchor[0] - x0,
                          anchor[1] - y0, len(images), ms))
        self.blocks.append(chunk)

    def finish(self):
        start = 16 + len(self.blocks) * DESCRIPTOR.size
        entries = bytearray()
        for info, block in zip(self.info, self.blocks):
            entries += DESCRIPTOR.pack(*info, start, len(block), 0)
            start += len(block)
        body = entries + b"".join(self.blocks)
        return struct.pack("<4sHHII", b"L6A1", 1, len(self.info), start, zlib.crc32(body)) + body


def build(stride, history, overlays, output):
    art = reviewed(history)
    bank = Bank()
    walked = json.loads((stride / "manifest.json").read_text(encoding="utf8"))
    for actor, folder in enumerate(("male/idle.webp", "qianqian/original-idle.webp")):
        bank.add(actor, "idle", frames(ROOT / "assets/visual-v4/characters" / folder),
                 (128, 225 + actor), 125)
        bank.add(actor, "rise", frames(art["rise_b" if actor else "rise_a"]), (128, 232), 102)
        for name in CLIPS[2:10 if actor else 6]:
            if actor:
                meta = walked["clips"]["walk_" + name]
                folder = stride / ("walk_" + name)
                images = [frames(p)[0] for p in sorted(folder.glob("*.png"))]
                if len(images) != 8 or any(t != 100 for t in meta["duration_ms"]):
                    raise ValueError("DesktopPet cadence changed")
                bank.add(actor, name, images, tuple(meta["anchor"]), 100)
            else:
                folder = CHARS / ("male.walk_" + name)
                meta = json.loads((folder / "REVIEW.json").read_text(encoding="utf8"))
                # PNGs are already exported in retained order (the 15 left
                # frames are numbered 000..014, source indices 1..15).
                images = [frames(p)[0] for p in sorted(folder.glob("???.png"))]
                if len(images) != len(meta["retained_indices"]):
                    raise ValueError("reviewed cycle mismatch")
                foot = round(float(np.median([im.getchannel("A").getbbox()[3] for im in images])))
                bank.add(actor, name, images, (128, foot), round(meta["runtime_cycle_ms"] / len(images)))
    for name, images, anchor, ms in dot_books(overlays / "room-resident-book-a.lwb"):
        bank.add(0, name, images, anchor, ms)
    take = frames(art["take_b"])
    bank.add(1, "take", take, (128, 225), 102)
    # The reviewed alternate is a holding loop. Reverse the actual pickup so
    # the green book leaves the hand and arrives at exactly the same shelf point.
    bank.add(1, "put", take[::-1], (128, 225), 102)
    read = frames(art["read_b"])[0]
    if read.size != (212, 422):
        raise ValueError("unexpected reading reference")
    bank.add(1, "read", [read.resize((106, 211), Image.Resampling.NEAREST)], (53, 210), 125)
    bank.add(1, "cat", dot_cat(overlays / "room-pet-cat.lpc"), (52, 194), 146)
    packed = bank.finish()
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("xb") as f:
        f.write(packed)
    print(json.dumps({"bytes": len(packed), "frames": sum(i[6] for i in bank.info),
                      "clips": len(bank.blocks), "sha256": hashlib.sha256(packed).hexdigest()}))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for field in ("stride", "history", "overlays", "output"):
        ap.add_argument(field, type=Path)
    build(**vars(ap.parse_args()))
