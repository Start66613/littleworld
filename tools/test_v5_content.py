"""Tests for the V5 PC-to-card conversion and image encoder."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile

from PIL import Image

from make_v5_sample import BODY, make_sample
from package_v5_content import ConversionError, ROOT, convert, encode_photo, escape


class WireFormatTests(unittest.TestCase):
    def test_rgb565_little_endian_and_exif_orientation(self):
        original = Image.new("RGB", (2, 3), (255, 0, 0))
        exif = original.getexif()
        exif[274] = 6
        raw = BytesIO()
        original.save(raw, format="JPEG", exif=exif)
        photo, size = encode_photo(raw.getvalue())
        self.assertEqual(size, (3, 2))
        self.assertEqual(photo, b"LWPH0001" + struct.pack("<HH6H", 3, 2, *([0xF800] * 6)))

    def test_full_size_letterbox_keeps_aspect_and_alpha_is_flattened(self):
        raw = BytesIO()
        Image.new("RGBA", (2000, 1000)).save(raw, format="PNG")
        photo, dimensions = encode_photo(raw.getvalue())
        self.assertEqual(dimensions, (1024, 512))
        self.assertEqual(len(photo), 12 + 1024 * 512 * 2)
        self.assertEqual(photo[12:14], struct.pack("<H", (244 >> 3) << 11 | (238 >> 2) << 5 | 227 >> 3))

    def test_truncated_photo_rejected(self):
        with self.assertRaisesRegex(ConversionError, "could not decode photo"):
            encode_photo(b"\xFF\xD8\xFF\xDB\x00\x12")

    def test_escape_preserves_letters_edge_spaces_tabs_and_lines(self):
        self.assertEqual(escape("  甲\t乙\n \\"), r"\s\s甲\t乙\n \\")
        self.assertEqual(escape("甲 "), r"甲\s")
        self.assertEqual(escape("    "), r"\s\s\s\s")

    def test_long_letter_capacity_contract_stays_in_sync(self):
        header = (ROOT / "firmware/components/lw_content/include/lw_content.h").read_text(
            encoding="utf-8"
        )
        self.assertRegex(header, r"#define LW_CONTENT_LETTER_BODY_MAX 12288u")
        self.assertRegex(header, r"#define LW_CONTENT_MAX_BYTES 32768u")
        self.assertGreater(len(BODY.encode("utf-8")), 9000)
        self.assertLessEqual(len(BODY.encode("utf-8")), 12288)

    def test_missing_or_modified_original_is_refused(self):
        scratch_root = ROOT / "build"
        scratch_root.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch_root) as directory:
            local = Path(directory)
            source, damaged = local / "source.lwpack", local / "damaged.lwpack"
            make_sample(source, [ROOT / "content/v5-sample/lake.jpg"])
            with zipfile.ZipFile(source) as archive:
                entries = {item: archive.read(item) for item in archive.namelist()}
            resources = json.loads(entries["resources.json"])
            original = next(item for item in resources if item["role"] == "original")
            data = b"not a JPEG"
            original["bytes"] = len(data)
            original["sha256"] = hashlib.sha256(data).hexdigest()
            entries[original["path"]] = data
            entries["resources.json"] = json.dumps(resources).encode("utf-8")
            with zipfile.ZipFile(damaged, "w") as archive:
                for name, value in entries.items():
                    archive.writestr(name, value)
            out = local / "littleworld"
            out.mkdir()
            with self.assertRaisesRegex(ConversionError, "could not decode photo"):
                convert(damaged, out, local / "unused.ttf")
            self.assertFalse((out / "content.lwcx").exists())


if __name__ == "__main__":
    unittest.main()
