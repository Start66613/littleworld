#!/usr/bin/env python3
"""Compose and verify the public V5.2 weather demo card without touching a real SD card."""
# SPDX-License-Identifier: MIT
import argparse
import base64
from pathlib import Path
import hashlib
import json
import re
import shutil
import struct
import tempfile
import zlib

from private_card_paths import public_card_copy_args, public_card_files

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = "card-assets.json"
WET_INDEX = "weather/wet-layout.bin"
WINTER_KNITS = "weather/room-wardrobe-winter.lww"
WINTER_BLINK = "weather/room-wardrobe-blink.lwb"
WET_MODES = {"unknown": 0, "baked": 1, "live": 2, "live-aligned": 3}
WET_PLATES = tuple(f"weather/courtyard-{sky}-{part}.lwr"
                   for sky in ("rain", "storm") for part in ("day", "night"))
# Reviewed exact paints used by the public package. Unknown replacements are
# inventoried but not automatically certified by a conventional filename.
APPROVED_PUBLIC_LAYOUTS = {
    "6e369f60c0e08accf880d6c83fbc4cec7498faa5d032068332e96fda54735934": "baked",
    "324823163dce564482e90c64453131d00c9fbe73572755dc719968c12eb7efc8": "baked",
    "d2f45c86cd51afe6aded30408bcb62eb37f9d1cdfbc34555a469b672060ec1e0": "live",
    "74820eb710e14ff80c62ec2f845fb17faec6c3d1ab0ef27562dafac8688dd3b2": "live",
    "f6661a068d9846fc69b3aae3a348e7ba37a4e6dc0e4e5dfe7f6fab488d2de0fb": "live-aligned",
    "a2a13b844fa1acafbc52e97b6f6846d9f7ced151ddc8b605dcb2ed67ffc82675": "live-aligned",
}
KINDS = {
    ".lwr": "scene-plate", ".lwfa": "animation", ".lwn": "sprite-normals",
    ".wav": "audio", ".lwcx": "device-content", ".lwph": "photo", ".lwp": "animation",
    ".ttf": "font", ".bin": "binary", ".txt": "text", ".lww": "wardrobe-clip",
    ".lwb": "wardrobe-eyes", ".lwy": "winter-idle", ".lwbm": "bed-motion-with-normals",
}
SCENE = re.compile(r"(?:weather/)?(room|courtyard)-(?:(clear|cloudy|overcast|rain|storm|snow)-)?(day|night)(?:-(.*))?\.(lwr|lwfa)")
# Geometry for authored assets added after the source-production manifest.
# Keyed by filename because these files are explicitly fixed to the V5.2 canvas.
FIXED_ORIGINS = {
    "weather/shelter-day.lwfa": [350, 325],
    "weather/shelter-night.lwfa": [350, 325],
    "weather/room-glass-rain.lwfa": [68, 20],
}


def _hash_file(path):
    digest = hashlib.sha256()
    crc = size = 0
    with path.open("rb") as stream:
        while chunk := stream.read(128 * 1024):
            digest.update(chunk)
            crc = zlib.crc32(chunk, crc)
            size += len(chunk)
    return {"bytes": size, "sha256": digest.hexdigest(), "crc32": f"{crc:08x}"}


def _inventory(card):
    report = {}
    for path in public_card_files(card):
        rel = path.relative_to(card).as_posix()
        if rel != MANIFEST:
            report[rel] = _hash_file(path)
    return report


def _wet_index(inventory, layouts):
    content = bytearray(b"LWWP0001")
    for name in WET_PLATES:
        entry = inventory.get(name)
        mode = WET_MODES[layouts.get(name, "unknown")] if entry else 0
        content.extend(struct.pack("<IB3x", int(entry["crc32"], 16) if entry else 0, mode))
    return bytes(content)


def write_manifests(card, provenance, layouts, author_metadata):
    """Derive release integrity from actual card bytes, not from guessed input hashes."""
    index = card / WET_INDEX
    index.parent.mkdir(parents=True, exist_ok=True)
    inventory = _inventory(card)
    if layouts is None:
        layouts = {name: APPROVED_PUBLIC_LAYOUTS.get(inventory[name]["sha256"], "unknown")
                   for name in WET_PLATES if name in inventory}
    index.write_bytes(_wet_index(inventory, layouts))
    inventory[WET_INDEX] = _hash_file(index)
    resources = []
    for name, stamps in sorted(inventory.items()):
        source_fields = author_metadata.get(name, {})
        row = {
            "file": name,
            "type": "runtime-compatibility-index" if name == WET_INDEX else KINDS.get(Path(name).suffix, "other"),
            **stamps,
            "origin": provenance.get(name, "generated" if name == WET_INDEX else "existing-card"),
        }
        if match := SCENE.fullmatch(name):
            scene, sky, daypart, layer, kind = match.groups()
            row.update(scene=scene, weather=sky or "clear", daypart=daypart)
            if layer:
                row["layer"] = layer
            if kind == "lwr":
                row.update(dimensions=[1024, 600], position=[0, 0], anchor=[0, 0])
        if row["type"] != "scene-plate":
            for field in ("position", "anchor", "dimensions", "frames", "frame_interval_ms"):
                if source_fields.get(field) is not None:
                    row[field] = source_fields[field]
        if name in FIXED_ORIGINS:
            row.update(position=FIXED_ORIGINS[name], anchor=[0, 0])
        if name in WET_PLATES:
            row["pet_layout"] = layouts.get(name, "unknown")
        resources.append(row)
    manifest = {
        "format": "littleworld-tf-assets/1",
        "canvas": [1024, 600],
        "runtime_compatibility": {
            "base": "Little World V5.1 LWCX card",
            "weather_overlay": "V5.2",
            "wet_plates": WET_INDEX,
            "without_wet_index": "legacy sampled wet-plate signatures",
        },
        "resources": resources,
    }
    (card / MANIFEST).write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def verify_manifests(card):
    """Read-only verification of actual, missing, modified and unlisted files."""
    manifest = json.loads((card / MANIFEST).read_text(encoding="utf-8"))
    if manifest.get("format") != "littleworld-tf-assets/1":
        raise ValueError("unsupported card manifest format")
    records = manifest["resources"]
    expected = {row["file"]: row for row in records}
    if len(expected) != len(records):
        raise ValueError("duplicate card manifest paths")
    observed = _inventory(card)
    problems = [f"missing {name}" for name in sorted(expected.keys() - observed.keys())]
    problems.extend(f"unlisted {name}" for name in sorted(observed.keys() - expected.keys()))
    problems.extend(f"mismatch {name}" for name in sorted(observed.keys() & expected.keys())
                    if any(expected[name].get(key) != value for key, value in observed[name].items()))
    layouts = {name: expected[name].get("pet_layout", "unknown") for name in WET_PLATES if name in expected}
    if WET_INDEX in observed:
        index = _wet_index(observed, layouts)
        index_entry = observed[WET_INDEX]
        if index_entry["bytes"] != len(index) or index_entry["sha256"] != hashlib.sha256(index).hexdigest():
            problems.append(f"layout inconsistent with final plates: {WET_INDEX}")
    return problems


PRECIP_PATCH_DIR = ROOT / "assets-src" / "v52-precip-cleanup"
PRECIP_PLATES = tuple(f"weather/{scene}-{sky}-{part}.lwr"
                      for scene in ("room", "courtyard") for sky in ("rain", "storm")
                      for part in ("day", "night"))


def _apply_precip_patch(path, receipt_path):
    """Patch only an exact public paint; preserve its 16-byte format header."""
    if not path.is_file() or not receipt_path.is_file():
        return None
    original = path.read_bytes()
    receipt = json.loads(receipt_path.read_text(encoding="ascii"))
    source_digest = hashlib.sha256(original).hexdigest()
    if source_digest != receipt["source"]:
        return None  # Alternate or private plates are never altered.
    if len(original) != 16 + 1024 * 600 * 2 or not 1 <= receipt["parts"] <= 8:
        raise ValueError(f"bad precipitation patch receipt: {receipt_path.name}")
    encoded = "".join(
        (receipt_path.with_suffix(f".{i}.b85").read_text(encoding="ascii"))
        for i in range(1, receipt["parts"] + 1)
    )
    decoder = zlib.decompressobj()
    payload = decoder.decompress(base64.b85decode("".join(encoded.split())), 400000)
    if not decoder.eof or decoder.unused_data:
        raise ValueError(f"invalid precipitation patch stream: {receipt_path.name}")
    patched = bytearray(original)
    index = -1
    cursor = 0
    for _ in range(receipt["pixels"]):
        gap = 0
        for shift in (0, 7, 14):
            if cursor >= len(payload):
                raise ValueError(f"truncated precipitation patch: {receipt_path.name}")
            octet = payload[cursor]
            cursor += 1
            gap |= (octet & 127) << shift
            if not octet & 128:
                break
        else:
            raise ValueError(f"invalid precipitation pixel index: {receipt_path.name}")
        index += gap
        if not gap or not 0 <= index < 1024 * 600 or cursor + 2 > len(payload):
            raise ValueError(f"invalid precipitation patch span: {receipt_path.name}")
        offset = 16 + 2 * index
        patched[offset:offset + 2] = payload[cursor:cursor + 2]
        cursor += 2
    if cursor != len(payload) or hashlib.sha256(patched).hexdigest() != receipt["result"]:
        raise ValueError(f"precipitation patch failed integrity check: {receipt_path.name}")
    path.write_bytes(patched)
    return source_digest


def wardrobe_geometry(data):
    if len(data) < 16:
        raise ValueError("truncated wardrobe header")
    magic, w, h, x, y, frames, flags = struct.unpack_from("<4s6H", data)
    streamed = magic == b"LW16" and frames in (15, 16)
    if ((not streamed and (magic, frames) not in ((b"LWW1", 3), (b"LWW8", 8))) or
            not 0 < w <= 256 or w % 2 or not 0 < h <= 240 or
            x + w > 1024 or y + h > 600 or flags or
            len(data) != 16 + w*h*frames*3 or (not streamed and len(data) - 16 > 1280*1024)):
        raise ValueError("invalid wardrobe dimensions or payload length")
    area = w*h
    for i in range(frames):
        start = 16 + i*area*3 + area*2
        if not any(data[start:start + area]):
            raise ValueError("wardrobe frame has no visible pixels")
    return {"position": [x, y], "dimensions": [w, h], "frames": frames}


def wardrobe_blink_geometry(data, dimensions):
    area = 60 * 28
    if len(data) != 24 + 12*area or data[:4] != b"LWB1" or list(struct.unpack_from("<2H", data, 4)) != dimensions:
        raise ValueError("wrong eye-animation header, size or host wardrobe")
    for i in range(2):
        x, y, w, h = struct.unpack_from("<4H", data, 8 + i*8)
        if (w, h) != (60, 28) or x+w > dimensions[0] or not y or y+h > dimensions[1]:
            raise ValueError("eye-animation patch outside the wardrobe")
    for i in range(4):
        start = 24 + i*area*3 + area*2
        if not any(data[start:start + area]):
            raise ValueError("eye-animation frame has no visible pixels")
    return {"dimensions": [60, 28], "frames": 4}


def compose(target, winter=None, wardrobe=None, blink=None, cat_bed=None):
    base = ROOT / "dist" / "littleworld-v51-sd" / "littleworld"
    weather = ROOT / "dist" / "littleworld-v52-weather" / "littleworld"
    if not (base / "content.lwcx").is_file() or not (weather / "weather").is_dir():
        raise ValueError("public base card and V5.2 weather overlay are required")
    author_metadata = {r["file"]: r for r in json.loads(
        (ROOT / "docs/v52/weather-assets.json").read_text(encoding="utf-8"))["resources"]}
    shutil.copytree(base, target, **public_card_copy_args())
    provenance = {path.relative_to(target).as_posix(): "v5.1-base"
                  for path in public_card_files(target)}
    for folder in ("weather", "sfx"):
        if not (weather / folder).is_dir():
            continue
        for source in public_card_files(weather / folder):
            rel = f"{folder}/{source.relative_to(weather / folder).as_posix()}"
            name = target / rel
            # Keep the baked-pet ordinary-rain paintings. For thunderstorms
            # use the exact overlay paintings matched to rain.lwfa and live pets.
            paired_storm = rel in WET_PLATES[2:]
            if name.exists() and not paired_storm:
                provenance[rel] = ("v5.1-baked-rain-kept" if rel in WET_PLATES[:2]
                                   else "v5.1-base-kept-over-overlay")
                continue
            name.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, name)
            provenance[rel] = "v5.2-storm-paired-with-rain-motion" if paired_storm else "v5.2-overlay"
    # The original flash-shadow faces match only identified storm paintings.
    rain_clip = ROOT / "assets-src" / "courtyard-rain-2026-12-07" / "runtime" / "rain.lwfa"
    if not (target / "weather" / "rain.lwfa").exists() and rain_clip.is_file():
        shutil.copy2(rain_clip, target / "weather" / "rain.lwfa")
        provenance["weather/rain.lwfa"] = "courtyard-rain-author-motion"
    layouts = {}
    for name in PRECIP_PLATES:
        path = target / name
        source = _apply_precip_patch(path, PRECIP_PATCH_DIR / f"{path.stem}.json")
        if source:
            provenance[name] += "+localized-static-rain-cleanup"
        if name in WET_PLATES and path.is_file():
            layouts[name] = APPROVED_PUBLIC_LAYOUTS.get(source or _hash_file(path)["sha256"], "unknown")
    if winter is not None:
        winter = winter / "littleworld" if (winter / "littleworld").is_dir() else winter
        for scene in ("courtyard", "room"):
            for phase in ("day", "night"):
                rel = f"weather/{scene}-snow-{phase}.lwr"
                source = winter / rel
                if not source.is_file():
                    if scene == "courtyard": raise ValueError(f"missing winter asset: {rel}")
                    continue
                payload = source.read_bytes()
                if (len(payload) != 16 + 1024*600*2 or payload[:8] != b"LWSR0001" or
                    struct.unpack_from("<HH", payload, 8) != (1024, 600)):
                    raise ValueError(f"invalid winter asset: {rel}")
                (target / rel).write_bytes(payload)
                provenance[rel] = "winter-art-overlay"
        for phase in ("day", "night"):
            rel = f"weather/courtyard-snow-idle-{phase}.lwy"
            src = winter / rel
            if not src.is_file():
                continue
            if src.stat().st_size != 16 + 240*180*3*16:
                raise ValueError(f"unexpected winter idle size: {rel}")
            payload = src.read_bytes()
            if struct.unpack_from("<4s6H", payload) != (b"LWY1",240,180,406,146,16,125):
                raise ValueError(f"invalid winter idle geometry: {rel}")
            (target / rel).write_bytes(payload)
            author_metadata[rel] = {"dimensions": [240,180], "position": [406,146],
                                   "frames": 16, "frame_interval_ms": 125}
            provenance[rel] = "meowa-winter-idle-overlay"
        if wardrobe is None and (winter / WINTER_KNITS).is_file():
            wardrobe = winter / WINTER_KNITS
            if blink is None and (winter / WINTER_BLINK).is_file():
                blink = winter / WINTER_BLINK
    if wardrobe is not None:
        payload = wardrobe.read_bytes()
        author_metadata[WINTER_KNITS] = wardrobe_geometry(payload)
        out = target / WINTER_KNITS
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(payload)
        provenance[WINTER_KNITS] = "winter-knits-overlay"
    if blink is not None:
        if wardrobe is None or author_metadata[WINTER_KNITS]["frames"] != 3:
            raise ValueError("eye patches only accompany the legacy three-frame winter wardrobe")
        payload = blink.read_bytes()
        author_metadata[WINTER_BLINK] = wardrobe_blink_geometry(payload, author_metadata[WINTER_KNITS]["dimensions"])
        (target / WINTER_BLINK).write_bytes(payload)
        provenance[WINTER_BLINK] = "gpt-winter-blink-overlay"
    if cat_bed is not None:
        for kind in ("entry","idle"):
            filename=f"room-cat-bed-{kind}.lwbm"
            src=cat_bed/filename
            if not 16 <= src.stat().st_size <= 16+128*104*96:
                raise ValueError("cat bed clip exceeds the declared size")
            payload=src.read_bytes()
            magic,w,h,x,y,count,ms=struct.unpack_from("<4s6H",payload)
            if (magic!=b"LCB1" or not 0<w<=128 or not 0<h<=104 or
                    x<805 or y<335 or x+w>1008 or y+h>472 or
                    (count,ms)!=(16,125) or len(payload)!=16+w*h*6*count):
                raise ValueError("bad cat bed clip geometry")
            rel=f"weather/{filename}"
            (target/rel).write_bytes(payload)
            author_metadata[rel]={"dimensions":[w,h],"position":[x,y],"frames":count,"frame_interval_ms":ms}
            provenance[rel]="meowa-bed-animation-and-aligned-normals"
    write_manifests(target, provenance, layouts, author_metadata)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    command = parser.add_mutually_exclusive_group(required=True)
    command.add_argument("destination", type=Path, nargs="?", help="new output directory; will contain littleworld/")
    command.add_argument("--verify", type=Path, metavar="LITTLEWORLD", help="read-only check of an already composed littleworld directory")
    parser.add_argument("--winter", type=Path, help="add optional winter art from the extracted public TF add-on")
    parser.add_argument("--wardrobe", type=Path, help="add the optional cold-weather wardrobe clip")
    parser.add_argument("--blink", type=Path, help="add the matching optional LWB1 eye-animation frames")
    parser.add_argument("--cat-bed", type=Path, help="add reviewed cat bedtime entry/idle from one folder")
    args = parser.parse_args()
    try:
        if args.verify is not None:
            problems = verify_manifests(args.verify.resolve())
            if problems:
                for problem in problems:
                    print(problem)
                return 1
            print("card manifest verified")
            return 0
        out = args.destination.resolve()
        if out.exists():
            parser.error("destination already exists; choose a new directory")
        out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".weather-card-", dir=out.parent) as scratch:
            tmp = Path(scratch) / "card"
            compose(tmp / "littleworld", args.winter, args.wardrobe, args.blink,args.cat_bed)
            tmp.rename(out)
        print(out / "littleworld")
        return 0
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    raise SystemExit(main())
