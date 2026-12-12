"""Prepare only the verified Little World kitchen and approved bedroom art."""

from __future__ import annotations

import argparse
import array
import hashlib
import json
from pathlib import Path
import struct
import sys
import zlib

from PIL import Image


WIDTH, HEIGHT = 1024, 600
BITMAP_SIZE = WIDTH * HEIGHT * 2
KITCHEN = {
    "kitchen-day.lwrm": "13f5529165ac41f8bbb6772bd99520aa1f88be043497074fc2d4d148aeb83dba",
    "kitchen-dusk.lwrm": "fa5be8f373b8ab13909a46d9c8bf3d7444fa4220269ae8c8796dca459b488786",
    "kitchen-night.lwrm": "2437546faf6f5a65ce9c6652b50e898d069e0d47713949b45dae571f91100997",
}
REPO = Path(__file__).resolve().parents[1]
BEDROOM = Path("deliverables/2026-12-10/concepts/bedroom-bathroom-door.png")


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def validate(data: bytes) -> int:
    if len(data) != 16 + BITMAP_SIZE:
        raise ValueError("Incorrect LRM1 file length")
    magic, w, h, n, crc = struct.unpack_from("<4sHHII", data)
    if (magic, w, h, n) != (b"LRM1", WIDTH, HEIGHT, BITMAP_SIZE):
        raise ValueError("Incorrect LRM1 header")
    if zlib.crc32(memoryview(data)[16:]) != crc:
        raise ValueError("Incorrect LRM1 pixel CRC")
    return crc


def encode_bedroom(path: Path) -> bytes:
    with Image.open(path) as source:
        if source.size != (1672, 941):
            raise ValueError("Unexpected bedroom source dimensions")
        rgb = source.convert("RGB").resize((WIDTH, HEIGHT), Image.Resampling.NEAREST)
        raw = rgb.tobytes()
    pixels = array.array("H", ((r >> 3) << 11 | (g >> 2) << 5 | b >> 3
                               for r, g, b in zip(raw[::3], raw[1::3], raw[2::3])))
    if sys.byteorder != "little":
        pixels.byteswap()
    payload = pixels.tobytes()
    return struct.pack("<4sHHII", b"LRM1", WIDTH, HEIGHT, len(payload), zlib.crc32(payload)) + payload


def install_staged(path: Path, data: bytes) -> None:
    try:
        with path.open("xb") as stream:
            stream.write(data)
    except FileExistsError:
        if path.read_bytes() != data:
            raise ValueError(f"Existing different file was preserved: {path}")


def package(verified: Path, output: Path) -> list[dict]:
    if output.name != "littleworld":
        raise ValueError("Specify a staging directory ending in littleworld")

    entries = []
    for name, expected in KITCHEN.items():
        data = (verified / name).read_bytes()
        crc = validate(data)
        if sha(data) != expected:
            raise ValueError(f"Builder needs the verified 2026-12-10 native file for {name}")
        entries.append((name, data, crc, "2026-12-10 verified native room asset"))
    data = encode_bedroom(REPO / BEDROOM)
    entries.append(("bedroom.lwrm", data, validate(data), BEDROOM.as_posix()))

    target = output / "rooms"
    target.mkdir(parents=True, exist_ok=True)
    manifest = [
        {"file": name, "bytes": len(data), "sha256": sha(data), "crc32": f"{crc:08x}", "source": source}
        for name, data, crc, source in entries
    ]
    # Check the whole output set before writing. A mistakenly selected old
    # install or private card stays untouched if any existing member differs.
    output_files = [(target / name, data) for name, data, _, _ in entries]
    metadata = {"schema": 1, "format": "LRM1", "bedroom_source_sha256": sha((REPO / BEDROOM).read_bytes()),
                "resources": manifest}
    output_files.append((target / "v6-room-assets.json",
                         (json.dumps(metadata, ensure_ascii=False, indent=2) + "\n").encode("utf-8")))
    for path, data in output_files:
        if path.exists() and path.read_bytes() != data:
            raise ValueError(f"Existing different file was preserved: {path}")
    for path, data in output_files:
        install_staged(path, data)
    return manifest


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verified-kitchen", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path, help="Staging directory ending in littleworld")
    args = parser.parse_args()
    try:
        for row in package(args.verified_kitchen.resolve(), args.output.resolve()):
            print(f"{row['sha256']}  rooms/{row['file']}")
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")
