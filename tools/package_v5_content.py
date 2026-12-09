#!/usr/bin/env python3
"""Build the Little World device resource directory from a Studio content pack."""
from __future__ import annotations

import argparse
from array import array
import hashlib
from io import BytesIO
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

from private_card_paths import public_card_files

from studio_to_device import (
    ConversionError, FIXED_JSON, Report, STUDIO_COMPAT, STUDIO_SCHEMA, check_date,
    open_archive, photo_path, read_json, read_media, require_list, require_object,
    require_text, validate_resources,
)

ROOT = Path(__file__).resolve().parents[1]
BASE_FONT = ROOT / "firmware/components/lw_ui/fonts/lw_font_22.c"
FONT_LICENSE = BASE_FONT.with_name("OFL-WenKai.txt")
FONT_HASH = "cd1a6fa39c4ea42fd8f4e289945789b0e510cf7016435640f8893cdad9b220f3"
IME_FONT = ROOT / "dist/littleworld-v51-sd/littleworld/ime.ttf"
IME_FONT_HASH = "0d61d6394349c3381c8a37bd86466fd1d3b66f0d9b8a616dcce101d969042343"
FONT_LIMIT = 512 * 1024
MAX_BYTES = 32768
LETTER_BYTES = 12288
TITLE_BYTES = 128
REMINDER_BYTES = 95
BODY_BYTES = 512
MAX_MEMORIES = 32
MAX_GIFT_PHOTOS = 32
CLOCK = re.compile(r"(?:[01][0-9]|2[0-3]):[0-5][0-9]")
MAX_MEDIA = 40 * 1024 * 1024
MAX_FILE = 10 * 1024 * 1024


def device_text(value: str, limit: int, what: str, *, single_line: bool = False) -> str:
    value = value.replace("\r\n", "\n").replace("\r", "\n")
    if re.search(r"[\x00-\x08\x0b-\x1f\x7f]", value):
        raise ConversionError(f"{what} contains unsupported control characters")
    if single_line and ("\n" in value or "\t" in value):
        raise ConversionError(f"{what} must be a single line")
    try:
        size = len(value.encode("utf-8"))
    except UnicodeError as exc:
        raise ConversionError(f"{what} is not valid UTF-8") from exc
    if size > limit:
        raise ConversionError(f"{what} uses {size} UTF-8 bytes (limit {limit})")
    return value


def escape(value: str) -> str:
    value = (value.replace("\\", "\\\\").replace("\n", "\\n")
             .replace("\t", "\\t"))
    prefix = len(value) - len(value.lstrip(" "))
    suffix = len(value) - len(value.rstrip(" "))
    if prefix == len(value):
        return "\\s" * prefix
    return "\\s" * prefix + value[prefix:len(value) - suffix] + "\\s" * suffix


def encode_photo(raw: bytes) -> tuple[bytes, tuple[int, int]]:
    from PIL import Image, ImageOps

    try:
        with Image.open(BytesIO(raw), formats=("PNG", "JPEG", "WEBP")) as original:
            if original.width * original.height > 40_000_000:
                raise ConversionError("photo exceeds 40 megapixels")
            if getattr(original, "n_frames", 1) != 1:
                raise ConversionError("animated photos are unsupported")
            picture = ImageOps.exif_transpose(original)
            picture.thumbnail((1024, 600), Image.Resampling.LANCZOS)
            if "A" in picture.getbands() or "transparency" in picture.info:
                rgba = picture.convert("RGBA")
                picture = Image.new("RGB", rgba.size, (244, 238, 227))
                picture.paste(rgba, mask=rgba.getchannel("A"))
            else:
                picture = picture.convert("RGB")
            rgb = picture.tobytes()
            pixels = array("H", (
                (rgb[i] >> 3) << 11 | (rgb[i + 1] >> 2) << 5 | (rgb[i + 2] >> 3)
                for i in range(0, len(rgb), 3)
            ))
            if sys.byteorder != "little":
                pixels.byteswap()
            return struct.pack("<8sHH", b"LWPH0001", *picture.size) + pixels.tobytes(), picture.size
    except (OSError, ValueError, Image.DecompressionBombError) as exc:
        raise ConversionError(f"could not decode photo: {exc}") from exc


def add_font(out: Path, texts: str, font: Path) -> dict:
    builtin = {int(x, 16) for x in re.findall(
        r"/\* U\+([0-9a-fA-F]+)", BASE_FONT.read_text(encoding="utf-8")
    )}
    required = {ord(char) for char in texts if char not in "\n\t"}
    additions = required - builtin
    if not additions:
        return {"glyphs_checked": len(required), "supplement_glyphs": 0, "font_bytes": 0}

    from fontTools.ttLib import TTFont

    if not font.is_file():
        raise ConversionError(
            "补充字库源文件缺失。请运行 tools/setup_scene_font.ps1，或指定 --font。"
        )
    if hashlib.sha256(font.read_bytes()).hexdigest() != FONT_HASH:
        raise ConversionError("font must be pinned LXGWWenKaiScreen v1.522")
    with TTFont(font) as source:
        cmap = source.getBestCmap()
    missing = sorted(additions - set(cmap))
    if missing:
        codes = " ".join(f"U+{cp:04X}" for cp in missing[:20])
        raise ConversionError(f"霞鹜文楷字库缺少 {len(missing)} 个字形，请替换以下字符：{codes}")

    output = out / "content-font.bin"
    charset = out / ".charset"
    charset.write_text("".join(chr(cp) for cp in sorted(additions)), encoding="utf-8")
    try:
        result = subprocess.run(
            ["node", str(ROOT / "tools/gen_v5_font.js"), str(font.resolve()),
             str(charset), str(output)],
            capture_output=True, check=False, encoding="utf-8", errors="replace",
        )
        if result.returncode or not output.is_file():
            raise ConversionError("无法生成补充字库。请在 tools/fonts 运行 npm install。"
                                  + (f"\n{result.stderr.strip()}" if result.stderr else ""))
    finally:
        charset.unlink(missing_ok=True)
    size = output.stat().st_size
    if not 0 < size <= FONT_LIMIT:
        raise ConversionError(f"supplement font uses {size} bytes (limit {FONT_LIMIT})")
    return {"glyphs_checked": len(required), "supplement_glyphs": len(additions), "font_bytes": size}


def room_section(home: dict) -> list[str]:
    theme = home.get("theme")
    brightness = home.get("brightness")
    interval = home.get("slideshowInterval")
    night = home.get("nightStart")
    if theme not in ("auto", "warm", "quiet"):
        raise ConversionError("unsupported room theme")
    if type(brightness) is not int or not 10 <= brightness <= 100:
        raise ConversionError("brightness must be 10–100")
    if type(interval) is not int or interval not in (5, 10, 15, 30, 60, 120, 300):
        raise ConversionError("unsupported slideshow interval")
    if not isinstance(night, str) or not CLOCK.fullmatch(night):
        raise ConversionError("night start must be HH:MM")
    fields = ["", "[home]", f"theme={theme}", f"brightness={brightness}",
              f"slideshow={interval}", f"night_start={night}"]
    for raw, wire in (
        ("nightAuto", "night_auto"), ("nightPhoto", "night_photo"),
        ("giftMusic", "gift_music"), ("letterMusic", "letter_music"),
        ("ambientMusic", "ambient_music"), ("touchSound", "touch_sound"),
    ):
        val = home.get(raw)
        if type(val) is not bool:
            raise ConversionError(f"{raw} must be a boolean")
        fields.append(f"{wire}={int(val)}")
    return fields + ["[/home]"]


def convert(pack: Path, out: Path, font: Path) -> dict:
    lines = ["LWCX0001", "schema=1", "content_version=2"]
    texts = []

    def text(value: str, limit: int, what: str, *, single_line: bool = False) -> str:
        value = device_text(value, limit, what, single_line=single_line)
        texts.append(value)
        return escape(value)

    with open_archive(pack) as archive:
        documents = {info.filename for info in archive.infolist() if info.filename.endswith(".json")}
        if documents - set(FIXED_JSON) - {"reminders.json", "home.json"}:
            raise ConversionError("archive contains unexpected JSON entries")
        media = [info for info in archive.infolist() if info.filename not in documents]
        if any(info.file_size > MAX_FILE for info in media) or sum(
            info.file_size for info in media
        ) > MAX_MEDIA:
            raise ConversionError("photo assets exceed Studio size limits")

        manifest = require_object(read_json(archive, "manifest.json"), "manifest")
        if manifest.get("schema") != STUDIO_SCHEMA or manifest.get("compatibility") != STUDIO_COMPAT:
            raise ConversionError("unsupported Studio manifest")
        anniversary = require_list(read_json(archive, "anniversary.json"), "anniversary")
        letters = require_list(read_json(archive, "letters.json"), "letters")
        reminders = require_list(read_json(archive, "reminders.json"), "reminders") \
            if "reminders.json" in archive.namelist() else []
        resources = require_list(read_json(archive, "resources.json"), "resources")
        album = require_object(read_json(archive, "album.json"), "album")
        photos = require_list(album.get("photos"), "album.photos")
        memories = [
            item for item in (require_object(item, "memory") for item in
                              require_list(read_json(archive, "memories.json"), "memories"))
            if item.get("visible") is True
        ]
        if len(memories) > MAX_MEMORIES:
            raise ConversionError("设备最多可导入 32 篇回忆录。请取消导出部分条目。")
        home = require_object(read_json(archive, "home.json"), "home") if "home.json" in documents else None
        advanced = home is not None or bool(memories)
        advanced |= any(require_object(photo, "photo").get("date") or photo.get("description")
                        for photo in photos)
        advanced |= any(require_object(item, "reminder").get("repeat") == "todo" for item in reminders)
        if advanced:
            lines[2] = "content_version=3"

        if len(anniversary) > 1 or len(letters) > 1 or len(reminders) > 16 or len(photos) > 40:
            raise ConversionError("设备支持一个纪念日、一封信、16 条提醒和 40 张照片。"
                                  "从旧版导入后，请在 Studio 选择要保留的内容。")
        validate_resources(archive, resources, Report())
        by_path = {}
        for item in resources:
            if item["path"] in by_path:
                raise ConversionError("duplicate Studio photo resource")
            by_path[item["path"]] = item
        if set(by_path) != {info.filename for info in media}:
            raise ConversionError("archive contains unlisted or missing media")

        if anniversary:
            entry = require_object(anniversary[0], "anniversary")
            date = check_date(require_text(entry, "date", "anniversary"), "anniversary date")
            lines.append(f"anniversary={date}")

        if home is not None:
            gift_enabled = home.get("giftEnabled")
            if type(gift_enabled) is not bool:
                raise ConversionError("giftEnabled must be a boolean")
            lines.append(f"gift_enabled={int(gift_enabled)}")
            welcome = require_text(home, "welcome", "home")
            if welcome:
                lines.append(f"welcome={text(welcome, BODY_BYTES, 'welcome')}")
            lines.extend(room_section(home))

        if letters:
            entry = require_object(letters[0], "letter")
            title = text(require_text(entry, "title", "letter"), TITLE_BYTES, "letter title",
                         single_line=True)
            body = text(require_text(entry, "body", "letter"), LETTER_BYTES, "letter body")
            if not title or not body:
                raise ConversionError("请填写信的标题和正文，或删除这封空信。")
            date = check_date(require_text(entry, "date", "letter"), "letter date")
            lines.extend(("", "[letter]", f"title={title}", f"date={date}"))
            for key in ("greeting", "signature"):
                fallback = entry.get("subtitle", "") if key == "greeting" else ""
                value = entry.get(key, fallback)
                if not isinstance(value, str):
                    raise ConversionError(f"letter {key} must be text")
                if value:
                    lines.append(f"{key}={text(value, TITLE_BYTES, f'letter {key}', single_line=True)}")
            lines.extend((f"body={body}", "[/letter]"))

        cover = album.get("coverId")
        if cover is not None:
            order = [i for i, photo in enumerate(photos)
                     if require_object(photo, "photo").get("id") == cover]
            if len(order) != 1:
                raise ConversionError("album cover does not point to a photo")
            photos = photos[order[0]:] + photos[:order[0]]

        photo_indices = {}
        photo_paths = {}
        used_media = set()
        dimensions = []
        if photos:
            (out / "photos").mkdir()
        for index, entry in enumerate(photos, 1):
            item = require_object(entry, "photo")
            original = require_text(item, "original", "photo")
            preview = require_text(item, "preview", "photo")
            path = photo_path(original, "photo.original")
            ident = require_text(item, "id", "photo")
            if Path(path).stem != ident or ident in photo_indices:
                raise ConversionError("invalid or repeated photo ID")
            photo_indices[ident] = index - 1
            if (by_path.get(original, {}).get("role") != "original" or
                    by_path.get(preview, {}).get("role") != "preview" or
                    preview != f"assets/{ident}/preview.png"):
                raise ConversionError("photo original or preview does not match the manifest")
            used_media.update((original, preview))
            title = text(require_text(item, "title", "photo") or f"{index:02}", TITLE_BYTES,
                         "photo title", single_line=True)
            encoded, size = encode_photo(read_media(archive, original))
            relative = f"photos/{path}"
            (out / relative).write_bytes(encoded)
            dimensions.append(list(size))
            photo_paths[ident] = relative
            lines.extend(("", "[album]", f"title={title}", f"photo={relative}"))
            date = item.get("date")
            if date is not None:
                if not isinstance(date, str):
                    raise ConversionError("photo date must be a date or null")
                lines.append(f"date={check_date(date, 'photo date')}")
            description = item.get("description", "")
            if not isinstance(description, str):
                raise ConversionError("photo description must be text")
            if description:
                lines.append(f"description={text(description, BODY_BYTES, 'photo description')}")
            lines.append("[/album]")
        if used_media != set(by_path):
            raise ConversionError("unreferenced Studio photo assets")

        gift_ids = []
        if home is not None:
            gift_ids = require_list(home.get("giftPhotoIds"), "home.giftPhotoIds")
            if (len(gift_ids) > MAX_GIFT_PHOTOS or
                    any(not isinstance(ident, str) or ident not in photo_indices for ident in gift_ids) or
                    len(set(gift_ids)) != len(gift_ids)):
                raise ConversionError("首次精选照片必须来自相册、顺序可调且不能重复，最多 32 张。")
            if gift_ids:
                lines.append("")
                lines.extend(f"gift_photo={photo_indices[ident]}" for ident in gift_ids)

        for memory in memories:
            date = check_date(require_text(memory, "date", "memory"), "memory date")
            title = text(require_text(memory, "title", "memory"), TITLE_BYTES, "memory title",
                         single_line=True)
            body = text(require_text(memory, "body", "memory"), BODY_BYTES, "memory body")
            if not title or not body:
                raise ConversionError("请先填写要导出的回忆标题和正文。")
            lines.extend(("", "[memory]", f"date={date}", f"title={title}", f"body={body}"))
            photo_id = memory.get("photoId")
            if photo_id is not None:
                if not isinstance(photo_id, str) or photo_id not in photo_paths:
                    raise ConversionError("回忆录引用的照片不在相册中。")
                lines.append(f"photo={photo_paths[photo_id]}")
            lines.append("[/memory]")

        for item in reminders:
            item = require_object(item, "reminder")
            title_value = require_text(item, "title", "reminder")
            title = text(title_value, REMINDER_BYTES, "reminder title", single_line=True)
            repeat = require_text(item, "repeat", "reminder")
            if not title_value.strip():
                raise ConversionError("提醒或待办需要标题。")
            lines.extend(("", "[reminder]", f"title={title}"))
            if repeat == "todo":
                if item.get("date") is not None or item.get("time") is not None:
                    raise ConversionError("普通待办无需日期和时间。")
            else:
                if repeat not in {"once", "daily"}:
                    raise ConversionError("reminder repeat must be once, daily or todo")
                date = check_date(require_text(item, "date", "reminder"), "reminder date")
                when = require_text(item, "time", "reminder")
                if not CLOCK.fullmatch(when):
                    raise ConversionError("reminder needs a valid HH:MM time")
                lines.extend((f"date={date}", f"time={when}"))
            lines.extend((f"repeat={repeat}", "[/reminder]"))

    data = ("\n".join(lines) + "\n").encode("utf-8")
    if len(data) > MAX_BYTES:
        raise ConversionError(f"content index uses {len(data)} bytes (limit {MAX_BYTES})")
    (out / "content.lwcx").write_bytes(data)
    coverage = add_font(out, "".join(texts), font)
    ime_font = IME_FONT.read_bytes()
    if hashlib.sha256(ime_font).hexdigest() != IME_FONT_HASH:
        raise ConversionError("拼音输入字库校验失败，请从仓库恢复 dist/littleworld-v51-sd/littleworld/ime.ttf。")
    (out / "ime.ttf").write_bytes(ime_font)
    shutil.copyfile(FONT_LICENSE, out / "OFL-WenKai.txt")
    return {"content_bytes": len(data), "photos": dimensions, "letters": len(letters),
            "reminders": len(reminders), "memories": len(memories),
            "gift_photos": len(gift_ids), "content_version": 3 if advanced else 2,
            "ime_font_bytes": len(ime_font), **coverage}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pack", type=Path)
    destination = parser.add_mutually_exclusive_group(required=True)
    destination.add_argument("--out", type=Path, help="new SD directory ending in littleworld")
    destination.add_argument("--zip", type=Path, help="ZIP with littleworld/ at its root")
    parser.add_argument("--font", type=Path, default=Path(os.environ.get(
        "LW_STUDIO_FONT", ROOT / "tools/fonts/cache/LXGWWenKaiScreen.ttf")))
    args = parser.parse_args()
    target = (args.out or args.zip).resolve()
    if args.out and target.name != "littleworld":
        parser.error("--out must end in littleworld to match the SD card layout")
    if target.exists():
        parser.error("output already exists; choose a new destination")
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix=".littleworld-", dir=target.parent) as scratch:
            out = Path(scratch) / "littleworld"
            out.mkdir()
            report = convert(args.pack, out, args.font)
            if args.out:
                out.rename(target)
            else:
                staged = Path(scratch) / "card.zip"
                with zipfile.ZipFile(staged, "w", compression=zipfile.ZIP_DEFLATED) as card:
                    for file in public_card_files(out):
                        card.write(file, file.relative_to(out.parent).as_posix())
                staged.rename(target)
        print(json.dumps(report, ensure_ascii=False))
    except ImportError as exc:
        print(f"设备导出缺少 Python 依赖。请安装 tools/requirements-v5-content.txt（{exc}）。",
              file=sys.stderr)
        return 1
    except (ConversionError, OSError, UnicodeError, zipfile.BadZipFile) as exc:
        print(f"设备导出失败：{exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
