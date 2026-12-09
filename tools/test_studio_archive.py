"""Studio bridge limits and streaming validation, with ordinary ZIP files."""
import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import studio_to_device as bridge


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "test.lwpack"
        self.media = "assets/80000000-0000-4000-8000-000000000004/original.png"

    def make_archive(self, files, method=zipfile.ZIP_STORED):
        entries = {name: b"[]" for name in bridge.FIXED_JSON}
        entries.update(files)
        with zipfile.ZipFile(self.path, "w", compression=method) as archive:
            for name, data in entries.items():
                archive.writestr(name, data)

    def test_limits_match_studio(self):
        model = (Path(__file__).resolve().parents[1] / "studio/shared/model.ts").read_text(encoding="utf-8")
        for key, limit in {
            "archive": bridge.MAX_ARCHIVE,
            "totalMedia": bridge.MAX_MEDIA,
            "file": bridge.MAX_MEDIA_FILE,
            "json": bridge.MAX_JSON,
        }.items():
            self.assertIn(f"{key}: {limit // (1024 * 1024)} * 1024 * 1024", model)

    def test_single_oversize_rejected_before_opening_any_member(self):
        self.make_archive({self.media: b"a" * 129})
        before = self.path.read_bytes()
        with patch.object(bridge, "MAX_MEDIA_FILE", 128), patch.object(
            zipfile.ZipFile, "open", side_effect=AssertionError("must fail preflight")
        ):
            with self.assertRaisesRegex(bridge.ConversionError, "over its 128 B limit"):
                bridge.open_archive(self.path)
        self.assertEqual(self.path.read_bytes(), before)

    def test_combined_text_and_media_budgets(self):
        self.make_archive({"home.json": b" " * 50})
        with patch.object(bridge, "MAX_JSON", 60):
            with self.assertRaisesRegex(bridge.ConversionError, "combined JSON"):
                bridge.open_archive(self.path)
        sibling = self.media.replace("original.png", "preview.png")
        self.make_archive({self.media: b"a" * 96, sibling: b"b" * 96})
        with patch.object(bridge, "MAX_MEDIA", 128):
            with self.assertRaisesRegex(bridge.ConversionError, "combined media"):
                bridge.open_archive(self.path)

    def test_media_is_streamed_and_verified(self):
        payload = bytes(range(256)) * 10000
        self.make_archive({self.media: payload}, zipfile.ZIP_DEFLATED)
        item = {
            "path": self.media, "mime": "image/png", "role": "original",
            "bytes": len(payload), "sha256": hashlib.sha256(payload).hexdigest(),
        }
        read = zipfile.ZipExtFile.read

        def bounded(stream, size=-1):
            self.assertGreater(size, 0)
            self.assertLessEqual(size, bridge.READ_CHUNK)
            return read(stream, size)

        with bridge.open_archive(self.path) as archive, patch.object(zipfile.ZipExtFile, "read", bounded):
            self.assertEqual(bridge.read_json(archive, "manifest.json"), [])
            bridge.validate_resources(archive, [item], bridge.Report())
            self.assertEqual(bridge.read_media(archive, self.media), payload)
            with self.assertRaisesRegex(bridge.ConversionError, "sha256"):
                bridge.validate_resources(archive, [{**item, "sha256": "0" * 64}], bridge.Report())
            with self.assertRaisesRegex(bridge.ConversionError, "declared more than once"):
                bridge.validate_resources(archive, [item, item], bridge.Report())


if __name__ == "__main__":
    unittest.main()
