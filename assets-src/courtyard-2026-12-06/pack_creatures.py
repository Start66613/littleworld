"""Pack the courtyard's approved transparent PNGs into a Little World LWFA card asset."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw

LOCAL = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(LOCAL.parents[1] / "tools"))
from build_character_pack import to_rgb565
from validate_character_pack import HEADER, MAGIC, RECORD, load

TARGET = LOCAL / "runtime/littleworld/courtyard.lwfa"
SIZES = {"cat": ("h", 70), "dog": ("w", 106), "slime": ("w", 50), "dragon": ("w", 306)}


def creature(name: str, axis: str, extent: int) -> tuple:
    source = LOCAL / "creatures" / (name + ".png")
    with Image.open(source) as image:
        rgba = image.convert("RGBA")
    bounds = rgba.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(f"{name}: source alpha is empty")
    trimmed = rgba.crop(bounds)
    scale = extent / (trimmed.width if axis == "w" else trimmed.height)
    size = round(trimmed.width * scale), round(trimmed.height * scale)
    scaled = trimmed.resize(size, Image.Resampling.NEAREST)
    frame = Image.new("RGBA", (scaled.width + 2, scaled.height + 2))
    frame.paste(scaled, (1, 1))
    plane = np.asarray(frame)
    alpha = plane[:, :, 3].copy()
    color = to_rgb565(plane[:, :, :3], alpha)
    visible = frame.getchannel("A").point(lambda value: 255 if value > 8 else 0).getbbox()
    if visible is None or not (alpha == 0).any():
        raise ValueError(f"{name}: resized alpha footprint is invalid")
    x = (visible[0] + visible[2] - 1) // 2
    y = (visible[1] + visible[3] - 1) // 2 if name == "dragon" else visible[3] - 1
    record = (name, 1, frame.width, frame.height, x, y, 0, 500)
    return record, color.tobytes() + alpha.tobytes(), alpha, source


def serialize(frames: list[tuple]) -> bytes:
    table = bytearray()
    body = bytearray()
    first = HEADER.size + RECORD.size * len(frames)
    names = set()
    for record, data, _, _ in frames:
        name, count, width, height, x, y, loop, duration = record
        if name in names or len(name.encode("ascii")) > 11:
            raise ValueError(f"invalid or repeated clip name {name!r}")
        names.add(name)
        if len(data) != width * height * 3 * count:
            raise ValueError(f"{name}: wrong frame payload length")
        if len(body) & 1:
            body.append(0)
        offset = first + len(body)
        table += RECORD.pack(name.encode("ascii").ljust(12, b"\0"), count, width,
                             height, x, y, loop, 0, duration, 0, offset)
        body += data
    return HEADER.pack(MAGIC, 1, len(frames), first + len(body)) + table + body


def unpack_for_preview(staged: Path, frames: list[tuple]) -> tuple[list[dict], Image.Image]:
    data, records, problems = load(staged)
    if problems:
        raise ValueError(problems)
    if [item[0][0] for item in frames] != [record["name"] for record in records]:
        raise ValueError("clip order changed in serialization")
    images = []
    manifest = []
    previous_end = HEADER.size + RECORD.size * len(frames)
    for record, (original, expected, alpha, source) in zip(records, frames, strict=True):
        name, count, w, h, x, y, _, _ = original
        start = record["offset"]
        end = start + len(expected)
        if start & 1 or start < previous_end or start > previous_end + 1 or data[start:end] != expected:
            raise ValueError(f"{name}: wrong alignment, noncontiguous block or changed bytes")
        previous_end = end
        pixel_count = w * h
        values = np.frombuffer(data, dtype="<u2", count=pixel_count, offset=start).reshape(h, w)
        unpacked_alpha = np.frombuffer(data, dtype=np.uint8, count=pixel_count,
                                       offset=start + pixel_count * 2).reshape(h, w)
        if not np.array_equal(alpha, unpacked_alpha) or (values[unpacked_alpha == 0] != 0).any():
            raise ValueError(f"{name}: packed alpha or invisible pixel color changed")
        decoded = np.dstack((((values >> 11) & 31) * 255 // 31,
                             ((values >> 5) & 63) * 255 // 63,
                             (values & 31) * 255 // 31, unpacked_alpha)).astype(np.uint8)
        images.append((name, Image.fromarray(decoded)))
        manifest.append({"name": name, "frames": count, "size": [w, h], "anchor": [x, y],
                         "payload_bytes": len(expected), "transparent": int((unpacked_alpha == 0).sum()),
                         "source": source.name,
                         "source_sha256": hashlib.sha256(source.read_bytes()).hexdigest()})
    if previous_end != len(data):
        raise ValueError("unexpected trailing bytes")

    margin, scale = 16, 2
    width = sum(frame.width * scale for _, frame in images) + margin * (len(images) + 1)
    height = max(frame.height * scale for _, frame in images) + 2 * margin + 16
    sheet = Image.new("RGBA", (width, height), (241, 233, 214, 255))
    ink = ImageDraw.Draw(sheet)
    left = margin
    for name, frame in images:
        scaled = frame.resize((frame.width * scale, frame.height * scale), Image.Resampling.NEAREST)
        bottom = height - margin - 16
        sheet.alpha_composite(scaled, (left, bottom - scaled.height))
        ink.text((left, bottom + 8), name, fill=(53, 45, 34, 255))
        left += scaled.width + margin
    return manifest, sheet


def main() -> None:
    frames = [creature(name, axis, extent) for name, (axis, extent) in SIZES.items()]
    pack = serialize(frames)
    TARGET.parent.mkdir(parents=True, exist_ok=True)
    staged = TARGET.with_suffix(".lwfa.tmp")
    staged.write_bytes(pack)
    try:
        records, preview = unpack_for_preview(staged, frames)
        staged.replace(TARGET)
    finally:
        staged.unlink(missing_ok=True)
    preview.save(LOCAL / "courtyard-packed-preview.png")
    report = {"format": MAGIC.decode("ascii"), "pack_bytes": len(pack),
              "sha256": hashlib.sha256(pack).hexdigest(), "clips": records}
    (LOCAL / "courtyard-packed.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False))


if __name__ == "__main__":
    main()
