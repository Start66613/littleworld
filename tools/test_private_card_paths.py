#!/usr/bin/env python3
"""Public package guard for synthetic card files; no real card is used."""
# SPDX-License-Identifier: MIT
from pathlib import Path
import shutil
import tempfile
import unittest

from private_card_paths import public_card_copy_args, public_card_files


class PrivateCardPathsTest(unittest.TestCase):
    def test_device_tree_and_links_are_not_exported(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "littleworld"
            for name in ("weather/use.lwr", "content.lwcx", "device/WIFI0.LW",
                         "weather/DeViCe/CLOCK1.LW"):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"synthetic test")
            try:
                (root / "alias").symlink_to(root / "device", target_is_directory=True)
                (root / "login.bin").symlink_to(root / "device/WIFI0.LW")
            except OSError:
                pass  # Some Windows runners disable creating symlinks.
            output = root.with_name("output")
            shutil.copytree(root, output, **public_card_copy_args())
            expected = {"weather/use.lwr", "content.lwcx"}
            self.assertEqual({p.relative_to(root).as_posix() for p in public_card_files(root)}, expected)
            self.assertEqual({p.relative_to(output).as_posix() for p in output.rglob("*") if p.is_file()}, expected)
            self.assertTrue((root / "device/WIFI0.LW").is_file())


if __name__ == "__main__":
    unittest.main()
