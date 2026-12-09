"""The final TF inventory is reproducible, typed and independently verifiable."""
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

from package_v52_weather import (
    MANIFEST, PRECIP_PATCH_DIR, PRECIP_PLATES, WET_INDEX, WET_PLATES,
    _apply_precip_patch, compose, verify_manifests, write_manifests,
)


class ManifestTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.scratch = Path(directory.name)

    def test_real_composition_is_reproducible_and_describes_final_art(self):
        one, two = self.scratch / "one", self.scratch / "two"
        for target in (one, two):
            compose(target)
            self.assertEqual(verify_manifests(target), [])
        self.assertEqual((one / MANIFEST).read_bytes(), (two / MANIFEST).read_bytes())
        self.assertEqual((one / WET_INDEX).read_bytes(), (two / WET_INDEX).read_bytes())
        manifest = json.loads((one / MANIFEST).read_text(encoding="utf-8"))
        items = {item["file"]: item for item in manifest["resources"]}
        self.assertEqual(items.keys(), {p.relative_to(one).as_posix() for p in one.rglob("*")
                                        if p.is_file() and p.name != MANIFEST})
        self.assertEqual(items[WET_PLATES[0]]["pet_layout"], "baked")
        self.assertEqual(items[WET_PLATES[2]]["pet_layout"], "live-aligned")
        self.assertEqual(items[WET_PLATES[2]]["type"], "scene-plate")
        for name in PRECIP_PLATES:
            receipt = json.loads((PRECIP_PATCH_DIR / f"{Path(name).stem}.json").read_text(encoding="ascii"))
            self.assertEqual(items[name]["sha256"], receipt["result"])
            self.assertIn("localized-static-rain-cleanup", items[name]["origin"])
            self.assertGreater(receipt["pixels"], 100)
            self.assertLess(receipt["pixels"], 1024 * 600 // 12)
        self.assertEqual(items[WET_PLATES[2]]["anchor"], [0, 0])
        self.assertEqual(items["weather/room-glass-rain.lwfa"]["position"], [68, 20])
        self.assertEqual(items["weather/rain.wav"]["sha256"],
                         hashlib.sha256((one / "weather/rain.wav").read_bytes()).hexdigest())

    def test_missing_modified_and_unlisted_are_not_silently_accepted(self):
        target = self.scratch / "card"
        compose(target)
        (target / WET_PLATES[0]).unlink()
        rain = target / WET_PLATES[2]
        with rain.open("r+b") as stream:
            stream.seek(16)  # unsampled pixel; a full checksum catches it
            pixel = stream.read(1)
            stream.seek(16)
            stream.write(bytes([pixel[0] ^ 1]))
        (target / "retained.txt").write_text("extra", encoding="utf-8")
        device = target / "DEVICE"
        device.mkdir()
        (device / "dummy.local").write_text("synthetic placeholder", encoding="utf-8")
        self.assertEqual(verify_manifests(target), [
            f"missing {WET_PLATES[0]}", "unlisted retained.txt", f"mismatch {WET_PLATES[2]}",
            f"layout inconsistent with final plates: {WET_INDEX}",
        ])
        self.assertTrue((target / "retained.txt").exists())

    def test_custom_plate_can_declare_live_layout_without_legacy_signature(self):
        target = self.scratch / "custom"
        (target / "weather").mkdir(parents=True)
        custom = struct.pack("<8sHHI", b"LWSR0001", 1024, 600, 0) + b"\x4a\x4a" * (1024 * 600)
        (target / WET_PLATES[2]).write_bytes(custom)
        write_manifests(target, {}, {WET_PLATES[2]: "live"}, {})
        index = (target / WET_INDEX).read_bytes()
        self.assertEqual(len(index), 40)
        self.assertEqual(index[:8], b"LWWP0001")
        self.assertEqual(struct.unpack_from("<IB3x", index, 8 + 2 * 8), (zlib.crc32(custom), 2))
        self.assertEqual(verify_manifests(target), [])


    def test_custom_wet_plate_is_not_modified_by_public_patch(self):
        target = self.scratch / Path(WET_PLATES[0]).name
        other = struct.pack("<8sHHI", b"LWSR0001", 1024, 600, 0) + b"\xc1\xa5" * (1024 * 600)
        target.write_bytes(other)
        self.assertIsNone(_apply_precip_patch(target, PRECIP_PATCH_DIR / f"{target.stem}.json"))
        self.assertEqual(target.read_bytes(), other)
