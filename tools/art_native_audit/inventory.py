#!/usr/bin/env python3
"""Header-only art audit. No book, content, photo, context, config, or save inputs."""
# SPDX-License-Identifier: MIT
from __future__ import annotations

import argparse
import csv
import hashlib
import json
from collections import Counter
from pathlib import Path
import struct

FIXED = (
    "life/actors.lwa6", "courtyard.lwfa", "courtyard-day.lwr", "courtyard-night.lwr",
    "daily-room.lwr", "daily-room-day.lwr", "daily-room-night.lwr",
    "rooms/kitchen-day.lwrm", "rooms/kitchen-dusk.lwrm", "rooms/kitchen-night.lwrm",
    "rooms/bedroom.lwrm", "weather/wet-layout.bin",
)
WEATHER = {".lwfa", ".lwr", ".lwbm", ".lww", ".lwy", ".lwn"}
POSES = ("IDLE", "RISE", "DOWN", "LEFT", "RIGHT", "UP", "DOWN_LEFT", "DOWN_RIGHT",
         "UP_LEFT", "UP_RIGHT", "TAKE", "READ", "PUT", "CAT", "SPINE")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def local(root: Path, path: Path):
    return path.resolve().is_relative_to(root) and not path.is_symlink()


def selection(root: Path):
    files = {}
    for name in FIXED:
        p = root / name
        if local(root, p) and p.is_file():
            files[name] = p
    for directory, suffixes in (("lighting", {".lwn"}), ("weather", WEATHER)):
        sub = root / directory
        if not local(root, sub) or not sub.is_dir():
            continue
        for file in sub.iterdir():
            if file.suffix in suffixes and local(root, file) and file.is_file():
                files[file.relative_to(root).as_posix()] = file
    return files


def inspect(name, file, origin, hash_plates):
    size = file.stat().st_size
    row = dict(name=name, origin=origin, bytes=size, magic="", clips=0, frames=0, sha256="")
    clips = []

    def clip(label, w, h, frames=1, ms=None, ax=None, ay=None, actor=None, packed=None):
        require(0 < w <= 4096 and 0 < h <= 4096 and 0 < frames <= 512, "invalid span")
        clips.append(dict(name=name, label=label, actor=actor, width=w, height=h,
                          frames=frames, ms=ms, x=ax, y=ay, payload_bytes=packed))

    with file.open("rb") as f:
        header = f.read(16)
        require(len(header) == 16, "short header")
        magic = header[:4]
        row["magic"] = magic.decode("ascii")
        if magic == b"L6A1":
            version, n, length, _ = struct.unpack_from("<HHII", header, 4)
            require(version == 1 and 0 < n <= len(POSES)*2 and length == size, "actor header")
            offset, used = 16 + 24*n, set()
            for _ in range(n):
                actor, pose, w, h, ax, ay, frames, ms, start, span, reserved = struct.unpack(
                    "<BB6HIIH", f.read(24))
                require(actor in (0, 1) and pose < len(POSES) and (actor, pose) not in used
                        and ax < w <= 224 and not w % 2 and ay <= h <= 240 and frames <= 32
                        and 32 <= ms <= 500 and not reserved and start == offset
                        and span >= 4*(frames+1), "actor index")
                used.add((actor, pose))
                clip(POSES[pose], w, h, frames, ms, ax, ay, actor, span)
                offset += span
            require(offset == size, "actor length")
        elif header.startswith(b"LWFA0001"):
            version, n, length = struct.unpack_from("<HHI", header, 8)
            require(version == 1 and 0 < n <= 4096 and size == length, "LWFA header")
            for _ in range(n):
                key, frames, w, h, ax, ay, loop, ms, start = struct.unpack(
                    "<12sHHHhhBxHxxI", f.read(32))
                span = 3*frames*w*h
                require(start >= 16+32*n and start+span <= size, "LWFA payload")
                clip(key.split(b"\0", 1)[0].decode("ascii"), w, h, frames, ms, ax, ay, packed=span)
        elif header.startswith(b"LWSR0001") or magic == b"LRM1":
            w, h = struct.unpack_from("<HH", header, 8 if magic == b"LWSR" else 4)
            require(size == 16 + w*h*2, "RGB565 payload")
            clip("RGB565", w, h, packed=size-16)
            if hash_plates:
                digest = hashlib.sha256(header)
                while block := f.read(65536):
                    digest.update(block)
                row["sha256"] = digest.hexdigest()
        elif header.startswith(b"LWNM0001"):
            w, h, frames, _ = struct.unpack_from("<4H", header, 8)
            require(size == 16+3*w*h*frames, "normal spans")
            clip("normal", w, h, frames, packed=size-16)
        elif magic in (b"LCB1", b"LWY1", b"LW16"):
            w, h, x, y, frames, ms = struct.unpack_from("<6H", header, 4)
            stride = 6 if magic == b"LCB1" else 3
            require(size == 16+stride*w*h*frames, "animation spans")
            clip("placed", w, h, frames, ms or None, x, y, packed=size-16)
        elif header.startswith(b"LWWP0001") and name == "weather/wet-layout.bin":
            require(size == 40, "wet-layout size")
        else:
            raise ValueError("unsupported game-art header")
    row["clips"] = len(clips)
    row["frames"] = sum(c["frames"] for c in clips)
    return row, clips


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--card", type=Path, required=True)
    parser.add_argument("--stage", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--hash-plates", action="store_true",
                        help="also hash the full .lwr / .lwrm sheets; still never decode source actors")
    args = parser.parse_args()
    card = args.card.resolve(strict=True)
    card_files = selection(card)
    stage_files = {}
    targets = [card]
    if args.stage is not None:
        stage = args.stage.resolve(strict=True)
        targets.append(stage)
        stage_files = selection(stage)
    require(not any(args.out.resolve().is_relative_to(p) for p in targets), "output must be separate")
    require(card_files, "no recognized game art on card")
    assets, clips, failures = [], [], []
    for name, file in sorted((card_files | stage_files).items()):
        try:
            row, pieces = inspect(name, file, "stage" if name in stage_files else "card", args.hash_plates)
        except (ValueError, struct.error, UnicodeError, OSError) as exc:
            failures.append({"file": name, "reason": str(exc) if not isinstance(exc, OSError) else "I/O error"})
            continue
        assets.append(row)
        clips.extend(pieces)
    args.out.mkdir(parents=True, exist_ok=False)
    for label, data in [("assets", assets), ("clips", clips)]:
        if data:
            with (args.out / (label + ".csv")).open("x", encoding="utf-8", newline="") as f:
                writer = csv.DictWriter(f, fieldnames=list(data[0]))
                writer.writeheader()
                writer.writerows(data)
    summary = dict(files=len(assets), bytes=sum(row["bytes"] for row in assets),
                   by_format=dict(Counter(row["magic"] for row in assets)),
                   poses={str(a): {c["label"]: c["frames"] for c in clips if c["actor"] == a}
                          for a in (0, 1)}, clips=len(clips), indexed_frames=sum(c["frames"] for c in clips),
                   missing_from_card_and_stage=sorted(set(FIXED)-set(card_files)-set(stage_files)),
                   invalid=failures)
    text = json.dumps(summary, ensure_ascii=False, indent=2)
    (args.out / "summary.json").write_text(text+"\n", encoding="utf-8")
    print(text)
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
