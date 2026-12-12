#!/usr/bin/env python3
"""Verify/generate Little World V6 reader resources offline."""

from __future__ import annotations

import argparse
import dataclasses
import hashlib
import io
import json
import os
from pathlib import Path
import re
import struct
import tempfile
import zipfile
import zlib

PUBLIC_SHA256 = "547bfdac4ee86938679744e6d25686ead155f68443ce34a351e40a163469a38d"
PUBLIC_CATALOG_CRC = 0x52941852
BOOK_PREFIX = "littleworld/books/"
CATALOG = struct.Struct("<4sIII")
ROW = struct.Struct("<III48s96s32s")
INDEX = struct.Struct("<4sIII")
PAGE = struct.Struct("<III")
GLYPH = struct.Struct("<IIBBBBhh")
FONT = struct.Struct("<4sIIIIIII")
SLUG = re.compile(r"[a-z0-9][a-z0-9_-]{0,46}\Z")
MAX_BOOK_BYTES = 32 * 1024 * 1024
MAX_PAGES = 65536
MAX_CATALOG_ROWS = 512
PAGE_LIMIT = 1024
FONT_LIMIT = 2 * 1024 * 1024


@dataclasses.dataclass(frozen=True)
class Book:
    id: int
    revision: int
    slug: str
    title: str
    category: str

    def as_row(self) -> bytes:
        return ROW.pack(
            self.id, self.revision, 0, field(self.slug, 48),
            field(self.title, 96), field(self.category, 32)
        )


def field(value: str, width: int) -> bytes:
    if not value or any(ord(character) < 32 or ord(character) == 127 for character in value):
        raise ValueError("catalogue entry contains an empty field or control character")
    encoded = value.encode("utf-8")
    if len(encoded) >= width:
        raise ValueError(f"catalogue field exceeds {width - 1} UTF-8 bytes")
    return encoded


def parse_catalog(data: bytes) -> tuple[int, list[Book]]:
    if len(data) < CATALOG.size:
        raise ValueError("short catalogue")
    signature, revision, count, repeated = CATALOG.unpack_from(data)
    payload = data[CATALOG.size:]
    if (signature != b"LWL1" or revision != repeated or
            revision != zlib.crc32(payload) or count > MAX_CATALOG_ROWS or
            len(payload) != count * ROW.size):
        raise ValueError("invalid catalogue header, length or CRC")
    books = []
    slugs = set()
    identifiers = set()
    for ident, version, flags, slug, title, category in ROW.iter_unpack(payload):
        slug, title, category = (value.partition(b"\0")[0].decode("utf-8") for value in (slug, title, category))
        book = Book(ident, version, slug, title, category)
        if not ident or flags or not SLUG.fullmatch(slug) or slug in slugs or ident in identifiers:
            raise ValueError(f"invalid or duplicate book {slug!r}")
        field(title, 96)
        field(category, 32)
        books.append(book)
        slugs.add(slug)
        identifiers.add(ident)
    return revision, books


def pack_catalog(books: list[Book]) -> bytes:
    if len(books) > MAX_CATALOG_ROWS:
        raise ValueError("catalogue exceeds the device's row limit")
    payload = b"".join(book.as_row() for book in books)
    crc = zlib.crc32(payload)
    return CATALOG.pack(b"LWL1", crc, len(books), crc) + payload


def validate_book(book: Book, body: bytes, index: bytes) -> tuple[int, int, int]:
    if not INDEX.size <= len(index):
        raise ValueError(f"{book.slug}: short index")
    magic, length, pages, chapters = INDEX.unpack_from(index)
    declared = INDEX.size + PAGE.size * pages + 4 * chapters
    if (magic != b"LWT1" or not 0 < length == len(body) <= MAX_BOOK_BYTES or
            not 0 < chapters <= pages <= MAX_PAGES or declared != len(index) or
            zlib.crc32(body) != book.revision):
        raise ValueError(f"{book.slug}: invalid index or body CRC")
    last_end = 0
    maximum = 0
    spans_end = INDEX.size + PAGE.size * pages
    for start, middle, end in PAGE.iter_unpack(index[INDEX.size:spans_end]):
        if not (start == last_end <= middle <= end <= len(body) and start < end):
            raise ValueError(f"{book.slug}: non-contiguous or empty page")
        if end - start > PAGE_LIMIT:
            raise ValueError(f"{book.slug}: page exceeds device text buffer")
        # Both original halves must begin at a UTF-8 boundary.
        body[start:middle].decode("utf-8")
        body[middle:end].decode("utf-8")
        maximum = max(maximum, end - start)
        last_end = end
    marks = [entry[0] for entry in struct.iter_unpack("<I", index[spans_end:])]
    if last_end != len(body) or marks[0] != 0 or marks != sorted(set(marks)) or marks[-1] >= pages:
        raise ValueError(f"{book.slug}: invalid section boundaries")
    return pages, chapters, maximum


def public_books(zipped: zipfile.ZipFile) -> list[Book]:
    crc, books = parse_catalog(zipped.read(f"{BOOK_PREFIX}library-v1.bin"))
    if crc != PUBLIC_CATALOG_CRC or len(books) != 128:
        raise ValueError("not the reviewed 128-book archive")
    return books


def change_file(path: Path, payload: bytes, *, overwrite: bool = False) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_bytes() == payload:
        return
    if path.exists() and not overwrite:
        raise FileExistsError(f"existing file differs: {path.name}")
    staged: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as handle:
            staged = Path(handle.name)
            handle.write(payload)
            handle.flush()
            os.fsync(handle.fileno())
        staged.replace(path)
    finally:
        if staged:
            staged.unlink(missing_ok=True)


def approved_archive(path: Path) -> zipfile.ZipFile:
    with path.open("rb") as handle:
        actual = hashlib.file_digest(handle, "sha256").hexdigest()
    if actual != PUBLIC_SHA256:
        raise ValueError("archive SHA-256 differs from the reviewed delivery")
    return zipfile.ZipFile(path)


def public_library(archive: Path, root: Path | None) -> dict:
    """Check all original texts, verify offsets, and optionally stage only books."""
    with approved_archive(archive) as zipped:
        books = public_books(zipped)
        totals = {"books": len(books), "pages": 0, "chapters": 0, "max_page_bytes": 0, "source_bytes": 0}
        for book in books:
            rel = f"{book.slug}/"
            body = zipped.read(f"{BOOK_PREFIX}{rel}original.txt")
            index = zipped.read(f"{BOOK_PREFIX}{rel}index.lwt")
            pages, chapters, maximum = validate_book(book, body, index)
            totals["pages"] += pages
            totals["chapters"] += chapters
            totals["max_page_bytes"] = max(totals["max_page_bytes"], maximum)
            totals["source_bytes"] += len(body)
            if root is not None:
                target = root / "books" / book.slug
                for name, value in (("original.txt", body), ("index.lwt", index)):
                    change_file(target / name, value)
                change_file(target / "出处.json", zipped.read(f"{BOOK_PREFIX}{rel}出处.json"))
        if root is not None:
            change_file(root / "books/library-v1.bin", zipped.read(f"{BOOK_PREFIX}library-v1.bin"))
    return totals


def make_font(archive: Path, root: Path) -> dict:
    from fontTools.ttLib import TTFont
    from PIL import Image, ImageFont

    # The full Chinese catalogue also contains rare ideographs and traditional text.
    # Include ASCII, common UI glyphs and all covered glyphs from the verified TTF.
    with approved_archive(archive) as zipped:
        data = zipped.read(f"{BOOK_PREFIX}library-reading.ttf")
        license_text = zipped.read(f"{BOOK_PREFIX}OFL-WenKai.txt")
    with TTFont(io.BytesIO(data), lazy=True) as source:
        coverage = source.getBestCmap()
    face = ImageFont.truetype(io.BytesIO(data), 22)
    asc, desc = face.getmetrics()
    records = bytearray()
    bitmaps = bytearray()
    used: set[int] = set()
    for code, name in sorted(coverage.items()):
        if name == ".notdef" or code < 32 or 127 <= code <= 159:
            continue
        glyph = chr(code)
        mask, (left, top) = face.getmask2(glyph, mode="L", anchor="ls")
        width, height = mask.size
        advance = round(face.getlength(glyph))
        if width and height:
            # Cropping transparent boundaries also reduces PSRAM usage.
            image = Image.frombytes("L", mask.size, bytes(mask))
            rect = image.getbbox()
        else:
            rect = None
        if rect:
            first_x, first_y, last_x, last_y = rect
            left += first_x
            top += first_y
            width, height = last_x - first_x, last_y - first_y
            levels = image.crop(rect).tobytes()
        else:
            width = height = 0
            levels = b""
        bottom = -(top + height)
        if not (0 <= advance <= 64 and width <= 36 and height <= 36 and -36 <= left <= 36 and -36 <= bottom <= 36):
            continue
        records.extend(GLYPH.pack(code, len(bitmaps), width, height, advance, 0, left, bottom))
        used.add(code)
        packed = bytearray((len(levels) + 3) // 4)
        for i, level in enumerate(levels):
            packed[i // 4] |= ((int(level) * 3 + 127) // 255) << (6 - 2 * (i % 4))
        bitmaps.extend(packed)
    payload = records + bitmaps
    if len(payload) > FONT_LIMIT:
        raise ValueError(f"atlas {len(payload)} exceeds {FONT_LIMIT} bytes")
    header = FONT.pack(b"LWF6", len(used), len(bitmaps), zlib.crc32(payload), asc + desc, desc, 22, 0)
    change_file(root / "books/v6-font22.lwbf", header + payload)
    change_file(root / "books/OFL-WenKai-Reader.txt", license_text + (
        b"\nLittle World pre-rendered 22 px reader glyph atlas.\n"
        b"Glyph coverage is the delivered public reading subset. "
        b"The atlas was converted from the listed font software; the license above applies.\n"
    ))
    return {
        "glyphs": len(used),
        "bytes": len(header) + len(payload),
        "baseline": desc,
        "line_height": asc + desc,
        "title_glyphs": {glyph: ord(glyph) in used for glyph in "书架閱讀叢鬱餘曆龍"},
    }


def byte_spans(body: bytes) -> list[tuple[int, int, int]]:
    """Keep precise, contiguous spans and favor newline boundaries."""
    spans = []
    start = 0
    while start < len(body):
        end = next_boundary(body, start, 480)
        middle = end if end - start <= 245 else next_boundary(body, start, 240)
        spans.append((start, middle, end))
        start = end
    return spans


def next_boundary(body: bytes, start: int, limit: int) -> int:
    end = min(start + limit, len(body))
    if end == len(body):
        return end
    newline = body.rfind(b"\n", start + limit // 2, end)
    if newline != -1:
        return newline + 1
    while end > start and body[end] & 0xC0 == 0x80:
        end -= 1
    return end


def normalize_text(text: str) -> bytes:
    text = text.removeprefix("\ufeff").replace("\r\n", "\n").replace("\r", "\n")
    if not text.strip() or any(ord(ch) < 32 and ch not in "\n\t" or ord(ch) == 127 for ch in text):
        raise ValueError("missing body or disallowed control character")
    data = text.encode("utf-8")
    if len(data) > MAX_BOOK_BYTES:
        raise ValueError("body exceeds 32 MiB")
    return data


def fixed_book_key(channel: str, slug: str) -> int:
    return zlib.crc32(f"v6:{channel}:{slug}".encode("ascii")) or 1


def write_imported_book(root: Path, channel: str, book: Book, body: bytes, attribution: dict) -> None:
    target = root / f"books/v6-{channel}" / book.slug
    spans = byte_spans(body)
    if not spans or len(spans) > MAX_PAGES:
        raise ValueError("index exceeds the device's page limit")
    index = INDEX.pack(b"LWT1", len(body), len(spans), 1)
    index += b"".join(PAGE.pack(*span) for span in spans) + b"\0" * 4
    validate_book(book, body, index)
    change_file(target / "original.txt", body)
    change_file(target / "index.lwt", index)
    change_file(target / "出处.json", json.dumps(attribution, ensure_ascii=False, indent=2).encode("utf-8"))


def import_local(args: argparse.Namespace) -> dict:
    if not SLUG.fullmatch(args.slug):
        raise ValueError("slug requires lowercase ASCII letters, digits, hyphens or underscores")
    if args.source.stat().st_size > MAX_BOOK_BYTES:
        raise ValueError("body exceeds 32 MiB")
    body = normalize_text(args.source.read_text(encoding="utf-8-sig"))
    key = fixed_book_key("local", args.slug)
    book = Book(key, zlib.crc32(body), args.slug, args.title, args.category)
    book.as_row()
    path = args.root / "books/library-local-v1.bin"
    current = parse_catalog(path.read_bytes())[1] if path.exists() else []
    existing = next((b for b in current if b.id == key or b.slug == args.slug), None)
    if existing and existing != book:
        raise ValueError("slug already exists with different data; choose a new slug to retain the earlier edition")
    updated = current if existing else [*current, book]
    packed = pack_catalog(updated)
    write_imported_book(args.root, "local", book, body, {
        "title": book.title, "source": "User-supplied local text",
        "rights": "User confirmed local reading authorization", "model_public": False
    })
    change_file(path, packed, overwrite=True)
    return {"title": book.title, "book_id": key, "bytes": len(body), "local_shelf_count": len(updated)}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="verb", required=True)
    public = commands.add_parser("public", help="audit all public book bodies and optionally stage them separately")
    public.add_argument("--archive", type=Path, required=True)
    public.add_argument("--root", type=Path)
    font = commands.add_parser("font", help="build bounded A2 font atlas with Pillow and fontTools")
    font.add_argument("--archive", type=Path, required=True)
    font.add_argument("--root", type=Path, required=True)
    local = commands.add_parser("import-local", help="add explicitly named UTF-8 text to the local shelf")
    local.add_argument("--root", type=Path, required=True)
    local.add_argument("--source", type=Path, required=True)
    local.add_argument("--slug", required=True)
    local.add_argument("--title", required=True)
    local.add_argument("--category", default="本地藏书")
    local.add_argument("--authorized", required=True, action="store_true", help="confirm rights for local reading")
    args = parser.parse_args()
    try:
        if args.verb == "public":
            result = public_library(args.archive, args.root)
        elif args.verb == "font":
            result = make_font(args.archive, args.root)
        else:
            result = import_local(args)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(2, f"{error}\n")
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
