#!/usr/bin/env python3
"""Build a repeatable sample pack with public-domain photos and test text."""
import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SAMPLES = ROOT / "content/v5-sample"
SENTENCES = (
    "请翻到这封测试信的最后一段，检查每一页是否有完整的文字。",
    "清晨的水面照着山影，草叶上还有露水。过了一会儿，远处传来鸟叫。",
    "书页之间夹着一张干净的纸。窗外的风吹了几下，桌上的茶渐渐凉了。",
    "傍晚散步时经过一条小路。树梢被日光染得很浅，脚步不知不觉慢下来。",
)
BODY = "\n\n".join(
    f"第 {index:02d} 段\n" + "".join(SENTENCES[(index + i) % len(SENTENCES)] for i in range(4))
    for index in range(1, 32)
) + "\n\n全文结束 · 验收标记"
assert len(re.findall(r"[\u4e00-\u9fff]", BODY)) >= 3000
assert len(BODY.encode("utf-8")) <= 12288


def make_sample(path: Path, photos: list[Path], *, our_home: bool = False) -> None:
    from PIL import Image, ImageOps

    date = "2024-10-25"
    manifest = {
        "schema": "littleworld-content/1",
        "compatibility": "studio-only; firmware reader not implemented",
        "id": "80000000-0000-4000-8000-000000000000",
        "name": "V5 样例（测试内容）",
        "demo": True,
        "theme": "sakura",
        "createdAt": "2026-01-01T00:00:00.000Z",
        "updatedAt": "2026-01-01T00:00:00.000Z",
    }
    entries = {
        "manifest.json": manifest,
        "anniversary.json": [{
            "id": "80000000-0000-4000-8000-000000000001",
            "title": "示例纪念日", "date": date, "description": "",
        }],
        "letters.json": [{
            "id": "80000000-0000-4000-8000-000000000002",
            "type": "letter", "date": "2026-11-28", "unlockDate": None,
            "title": "桌边的一封信", "subtitle": "", "greeting": "读信的人：",
            "body": BODY, "signature": "Little World · 测试样例",
        }],
        "reminders.json": [{
            "id": "80000000-0000-4000-8000-000000000003",
            "title": "给花浇水（示例）", "date": "2026-11-28", "time": "20:30", "repeat": "daily",
        }],
        "memories.json": [],
        "album.json": {"coverId": None, "photos": []},
        "story.json": {"quest": {"title": "", "objective": "", "reward": ""}, "chapters": []},
        "resources.json": [],
    }
    with zipfile.ZipFile(path, "x", compression=zipfile.ZIP_STORED) as archive:
        for index, file in enumerate(photos, 1):
            ident = f"80000000-0000-4000-8000-{index + 3:012d}"
            with Image.open(file) as image:
                picture = ImageOps.exif_transpose(image)
                ext, mime = {"JPEG": ("jpg", "image/jpeg"), "PNG": ("png", "image/png"),
                             "WEBP": ("webp", "image/webp")}[image.format]
            width, height = picture.size
            picture.thumbnail((1024, 600), Image.Resampling.LANCZOS)
            preview = BytesIO()
            picture.save(preview, format="PNG")
            original_path = f"assets/{ident}/original.{ext}"
            preview_path = f"assets/{ident}/preview.png"
            for name, role, data, kind in (
                (original_path, "original", file.read_bytes(), mime),
                (preview_path, "preview", preview.getvalue(), "image/png"),
            ):
                archive.writestr(name, data)
                entries["resources.json"].append({
                    "path": name, "role": role, "mime": kind,
                    "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
                })
            entries["album.json"]["photos"].append({
                "id": ident, "title": ("湖畔（示例）", "花瓶（示例）")[min(index - 1, 1)],
                "original": original_path, "preview": preview_path,
                "width": width, "height": height, "previewWidth": picture.width,
                "previewHeight": picture.height, "deviceStatus": "pending",
                "estimatedRGB565Bytes": 2 * picture.width * picture.height,
            })
        if our_home:
            album = entries["album.json"]["photos"]
            descriptions = (
                "湖水倒映山影，远处的天光落在水边。", "窗光下放着一束野花，几朵小花挨在一起。"
            )
            for index, photo in enumerate(album):
                photo["date"] = "2026-11-28"
                photo["description"] = descriptions[min(index, len(descriptions) - 1)]
            gift_ids = [photo["id"] for photo in reversed(album)]
            entries["home.json"] = {
                "giftEnabled": True, "welcome": "欢迎来到我们的小家。\n这是送礼流程的测试样例。",
                "giftPhotoIds": gift_ids, "theme": "auto", "brightness": 70,
                "slideshowInterval": 15, "nightStart": "22:00", "nightAuto": False,
                "nightPhoto": False, "giftMusic": True, "letterMusic": True,
                "ambientMusic": False, "touchSound": True,
            }
            entries["reminders.json"].append({
                "id": "80000000-0000-4000-8000-000000000101",
                "title": "整理书桌（示例）", "date": None, "time": None, "repeat": "todo",
            })
            entries["memories.json"].append({
                "id": "80000000-0000-4000-8000-000000000102", "date": "2026-11-28",
                "title": "把天光留在相册里（示例）",
                "body": "这是一页用于验收的回忆。翻开这一页，可以看见照片和当时写下的话。",
                "photoId": album[0]["id"] if album else None, "tags": [], "visible": True,
            })
            manifest["name"] = "我们的小家 · 公开测试样例"
        for name, item in entries.items():
            archive.writestr(name, json.dumps(item, ensure_ascii=False).encode("utf-8"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--photos", nargs="+", type=Path,
                        default=[SAMPLES / "lake.jpg", SAMPLES / "flowers.jpg"])
    parser.add_argument("--our-home", action="store_true", help="include V5.1 gift and room defaults")
    args = parser.parse_args()
    try:
        make_sample(args.file, args.photos, our_home=args.our_home)
    except ImportError as exc:
        parser.exit(1, f"Sample generation requires Pillow. Install tools/requirements-v5-content.txt ({exc}).\n")
