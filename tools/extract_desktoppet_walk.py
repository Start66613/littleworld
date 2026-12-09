#!/usr/bin/env python3
"""Extract the user's public DesktopPet gait atlas exports without altering the pixels."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
from decimal import Decimal
from pathlib import Path

from PIL import Image

DIRECTIONS = ("down", "down_left", "down_right", "left", "right", "up", "up_left", "up_right")
PUBLIC_COMMIT = "b00a7005f4889644737092dbc7379e2a9b011315"

def get_clip(base: Path, out: Path) -> tuple[dict, Image.Image]:
    (resource,) = sorted(base.glob("*/*_frames.tres"))
    data = resource.read_text(encoding="utf-8")
    (sheet_name,) = re.findall(r'^\[ext_resource type="Texture2D" path="(textures/[\w-]+\.png)"', data, re.M)
    sheet_path = resource.parent / sheet_name
    with Image.open(sheet_path) as image:
        sheet = image.convert("RGBA")
    regions = {}
    for record in re.split(r'(?=^\[)', data, flags=re.M):
        name = re.match(r'\[sub_resource type="AtlasTexture" id="([\w]+)"\]', record)
        if not name:
            continue
        (coords,) = re.findall(r'^region = Rect2\((\d+, \d+, \d+, \d+)\)$', record, re.M)
        x, y, w, h = map(int, coords.split(", "))
        if (w, h) != (256, 256) or x + w > sheet.width or y + h > sheet.height or name[1] in regions:
            raise ValueError(f"invalid atlas region in {resource}: {coords}")
        regions[name[1]] = (x, y, x + w, y + h)
    _, animation = data.split("[resource]", 1)
    (speed,) = re.findall(r'"speed": ([\d.]+)', animation)
    frames = re.findall(r'"duration": ([\d.]+),\s*"texture": SubResource\("([\w]+)"\)', animation)
    if len(frames) != 8 or len({key for _, key in frames}) != 8 or '"loop": true' not in animation:
        raise ValueError(f"{resource}: expected one eight-frame loop")
    durations = [Decimal(multiplier) * 1000 / Decimal(speed) for multiplier, _ in frames]
    if any(ms != 100 for ms in durations):
        raise ValueError(f"{resource}: unexpected frame durations {durations}")
    out.mkdir(parents=True, exist_ok=True)
    bounds, alpha_bounds, first = [], [], None
    for i, (_, key) in enumerate(frames):
        frame = sheet.crop(regions[key])
        bbox = frame.getchannel("A").point(lambda a: 255 if a >= 128 else 0).getbbox()
        if not bbox:
            raise ValueError(f"{resource}: empty gait frame {i}")
        frame.save(out / f"{i:03d}.png")
        bounds.append(bbox)
        alpha_bounds.append(frame.getchannel("A").getbbox())
        if first is None:
            first = frame
    ys = sorted(box[3] for box in bounds)
    return {
        "source_resource": str(resource.relative_to(base.parents[2])),
        "source_texture": str(sheet_path.relative_to(base.parents[2])),
        "atlas_sha256": hashlib.sha256(sheet_path.read_bytes()).hexdigest(),
        "frame_count": len(frames),
        "duration_ms": [int(ms) for ms in durations],
        "loop_ms": int(sum(durations)),
        "anchor": [128, (ys[3] + ys[4] + 1) // 2],
        "anchor_note": "Fixed source-grid center X, median visible foot baseline Y for this direction; no per-frame recentering.",
        "alpha_bbox": alpha_bounds,
        "alpha128_bbox": bounds,
        "atlas_regions": [regions[key] for _, key in frames],
    }, first

def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="DesktopPet checkout (or local mirror of assets/movement and assets/sprites/idle/idle_01.png)")
    parser.add_argument("output", type=Path, help="new or existing scratch directory for extracted PNGs and metadata")
    parser.add_argument("--verify-report", type=Path, help="compare against LittleWorld reports/pixel-duo/qianqian-analysis.json")
    parser.add_argument("--verify-idle", type=Path, help="assert identical decoded RGBA to LittleWorld original-idle.webp")
    args = parser.parse_args()
    historic = None
    if args.verify_report:
        historic = json.loads(args.verify_report.read_text(encoding="utf-8"))
        if historic.get("commit") != PUBLIC_COMMIT:
            raise ValueError("the supplied report covers a different source revision")
        historic = {clip["name"]: clip for clip in historic["animations"]}
    refs = {"source": "https://github.com/Start66613/DesktopPet", "expected_source_revision": PUBLIC_COMMIT, "clips": {}}
    comparison = Image.new("RGBA", (3 * 256, 3 * 256), "#4b4057")
    idle = args.source / "assets/sprites/idle/idle_01.png"
    with Image.open(idle) as image:
        idle_frame = image.convert("RGBA")
    if args.verify_idle:
        with Image.open(args.verify_idle) as image:
            original = image.convert("RGBA")
            if original.size != idle_frame.size or original.tobytes() != idle_frame.tobytes():
                raise ValueError("public idle does not match the historical LittleWorld character")
    comparison.alpha_composite(idle_frame, (0, 0))
    for i, direction in enumerate(DIRECTIONS, 1):
        clip = f"walk_{direction}"
        metadata, frame = get_clip(args.source / "assets/movement" / clip, args.output / clip)
        if historic:
            recorded = historic[clip]
            checks = (("duration_ms", "duration_ms"), ("alpha_bbox", "alpha_bbox_per_frame"),
                      ("alpha128_bbox", "solid_bbox_per_frame"))
            for observed_key, recorded_key in checks:
                observed = json.loads(json.dumps(metadata[observed_key]))
                if observed != recorded[recorded_key]:
                    raise ValueError(f"{clip}: current {observed_key} differs from the historical report")
        refs["clips"][clip] = metadata
        comparison.alpha_composite(frame, (i % 3 * 256, i // 3 * 256))
    comparison.convert("RGB").save(args.output / "public-idle-and-eight-directions.png")
    (args.output / "manifest.json").write_text(json.dumps(refs, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

if __name__ == "__main__":
    main()
