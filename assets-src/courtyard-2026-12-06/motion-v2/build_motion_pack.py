"""Build courtyard motion clips from reviewed Meowa frames."""
from __future__ import annotations

import importlib.util
import json
import sys
from hashlib import sha256
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[2]
BASE_PACK = HERE.parent / "repair/littleworld/courtyard.lwfa"
OUT = HERE / "littleworld"
BUILDER = HERE.parent / "repair/build_repaired_courtyard.py"
spec = importlib.util.spec_from_file_location("court_assets", BUILDER)
assets = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = assets
spec.loader.exec_module(assets)


def frames(name, selected):
    paths = list((HERE / name).glob("**/01_output_0.webp"))
    if len(paths) != 1:
        raise ValueError(f"{name}: expected one transparent animation")
    result = []
    with Image.open(paths[0]) as image:
        for index in selected:
            image.seek(index)
            frame = image.convert("RGBA")
            strong = frame.getchannel("A").point(lambda value: 255 if value >= 128 else 0)
            bounds = strong.getbbox()
            if bounds is None or bounds[0] == 0 or bounds[1] == 0 or bounds[2] == image.width or bounds[3] == image.height:
                raise ValueError(f"{name} frame {index} touches a canvas edge")
            result.append(frame)
    return result


def crop_clip(images, anchor, scale=1.0):
    boxes = [image.getchannel("A").getbbox() for image in images]
    left = min(box[0] for box in boxes if box)
    top = min(box[1] for box in boxes if box)
    right = max(box[2] for box in boxes if box)
    bottom = max(box[3] for box in boxes if box)
    width, height = right - left + 8, bottom - top + 8
    if width % 2:
        width += 1
    cropped = []
    for image in images:
        canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        canvas.paste(image, (4 - left, 4 - top))
        cropped.append(canvas)
    anchor = (anchor[0] - left + 4, anchor[1] - top + 4)
    if scale != 1.0:
        target = (int(round(width * scale / 2)) * 2, int(round(height * scale)))
        cropped = [image.resize(target, Image.Resampling.LANCZOS) for image in cropped]
        anchor = (round(anchor[0] * target[0] / width), round(anchor[1] * target[1] / height))
        width, height = target
        padded = []
        for image in cropped:
            canvas = Image.new("RGBA", (width + 8, height + 8), (0, 0, 0, 0))
            canvas.paste(image, (4, 4))
            padded.append(canvas)
        cropped = padded
        anchor = (anchor[0] + 4, anchor[1] + 4)
    return cropped, anchor


def add_pair(clips, name, images, anchor, frame_ms):
    images, anchor = crop_clip(images, anchor)
    clips.append(assets.make_clip(name, images, anchor, frame_ms))


def head_frames(name, width):
    paths = list((HERE / name).glob("**/02_auxiliary_baked_patch_path_0.webp"))
    if len(paths) != 1:
        raise ValueError(f"{name}: expected one feathered local animation")
    result = []
    with Image.open(paths[0]) as image:
        for index in (0, 1, 2, 3, 5, 7):
            image.seek(index)
            cut = image.convert("RGBA").crop((32, 32, 32 + width, 147))
            rgba = np.asarray(cut).copy()
            height = rgba.shape[0]
            edge_x = np.minimum(np.arange(width), np.arange(width)[::-1])
            edge_y = np.minimum(np.arange(height), np.arange(height)[::-1])
            feather = np.minimum(np.minimum(edge_x[None, :], edge_y[:, None]), 8) / 8.0
            rgba[:, :, 3] = (rgba[:, :, 3] * feather).astype(np.uint8)
            canvas = Image.new("RGBA", (width + 8, height + 8), (0, 0, 0, 0))
            canvas.paste(Image.fromarray(rgba, "RGBA"), (4, 4))
            result.append(canvas)
    return result


def main():
    original = BASE_PACK.read_bytes()
    if sha256(original).hexdigest() != "cf38bd7f70d1de81b2fc04860e2cdbce4ce1c969c1bddf149ce76cd12dc33a4e":
        raise ValueError("baseline courtyard pack does not match the reviewed version")
    clips = [clip for clip in assets.parse(original) if clip.name != "slime.walk"]
    dog_rest = frames("dog-rest-idle", range(16))
    dog_stand = frames("dog-stand-idle", range(16))
    cat_stand = frames("cat-stand-idle", range(16))
    cat_rest = frames("cat-rest-idle", range(16))
    dog_rise = [dog_rest[0], *frames("dog-rise", [2, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]), dog_stand[0]]
    cat_rise = [cat_rest[0], *frames("cat-lie-down", list(range(22, -1, -1))), cat_stand[0]]

    for prefix, stand, rest, rise, anchor in (
        ("dog", dog_stand, dog_rest, dog_rise, (80, 110)),
        ("cat", cat_stand, cat_rest, cat_rise, (64, 94)),
    ):
        add_pair(clips, prefix + ".stand", stand, anchor, 125)
        add_pair(clips, prefix + ".rest", rest, anchor, 125)
        add_pair(clips, prefix + ".rise", rise, anchor, 80)
        jump_anchor = (anchor[0], anchor[1] + 48)
        add_pair(clips, prefix + ".jump", frames(prefix + "-jump-padded", range(12)), jump_anchor, 75)

    slime, slime_anchor = crop_clip(frames("slime-idle", range(16)), (44, 62))
    clips.append(assets.make_clip("slime.stand", slime, slime_anchor, 125))
    slime_jump, slime_jump_anchor = crop_clip(frames("slime-hop", range(13)), (44, 98))
    clips.append(assets.make_clip("slime.walk", slime_jump, slime_jump_anchor, 75))
    dragon, dragon_anchor = crop_clip(
        frames("dragon-flap-padded", [0, 1, 2, 3, 4, 3, 2, 1]), (208, 200), scale=0.82
    )
    clips.append(assets.make_clip("dragon.flap", dragon, dragon_anchor, 125))
    for person, width in (("boy", 112), ("girl", 116)):
        for lighting in ("day", "night"):
            action = head_frames(f"{person}-idle-{lighting}", width)
            clips.append(assets.make_clip(f"{person}.{lighting}", action, (4, 4), 100))

    packed = assets.pack(clips)
    if len(packed) > 8 * 1024 * 1024:
        for clip in clips:
            print(clip.name, clip.row[1], clip.row[2:4], len(clip.data))
        raise ValueError(f"animation pack exceeds the firmware limit: {len(packed)} bytes")
    decoded = assets.parse(packed)
    if len(decoded) != len(clips) or any(a.row[:-1] != b.row[:-1] or a.data != b.data for a, b in zip(decoded, clips)):
        raise ValueError("pack readback differs")
    for clip in decoded:
        if clip.row[1] > 1 and clip.row[2] * clip.row[3] % 2:
            raise ValueError(f"{clip.name} frames do not preserve RGB565 alignment")
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "courtyard.lwfa").write_bytes(packed)
    for name in ("courtyard-day.lwr", "courtyard-night.lwr"):
        (OUT / name).write_bytes((BASE_PACK.parent / name).read_bytes())
    report = {
        "sha256": sha256(packed).hexdigest(),
        "bytes": len(packed),
        "clips": {
            clip.name: {"frames": clip.row[1], "size": clip.row[2:4], "anchor": clip.row[4:6], "frame_ms": clip.row[7]}
            for clip in decoded
        },
    }
    (HERE / "review/pack-report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Built {len(decoded)} clips, {len(packed)} bytes, SHA-256 {report['sha256']}")


if __name__ == "__main__":
    main()
