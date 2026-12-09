#!/usr/bin/env python3
"""Exclude device-owned records from distributable Little World card trees."""
# SPDX-License-Identifier: MIT
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import stat
from typing import Iterator


def _private(entry: Path) -> bool:
    # FAT and default Windows file systems are case insensitive. Reserve the
    # name at every depth and don't follow links into private card contents.
    if entry.name.casefold() == "device" or entry.is_symlink():
        return True
    if os.name == "nt":
        # is_junction() was added in Python 3.12. Reading the stat flag also
        # avoids following other Windows reparse points on older runtimes.
        return bool(entry.lstat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT)
    return False


def _require_public_root(root: Path) -> None:
    if not root.is_dir() or _private(root):
        raise ValueError(f"expected a real, public card directory: {root}")


def public_card_copy_args() -> dict:
    def ignore(directory: str, names: list[str]) -> list[str]:
        return [name for name in names if _private(Path(directory) / name)]
    return {"ignore": ignore}


def public_card_files(root: Path) -> Iterator[Path]:
    """Yield sorted full paths to ordinary files, never inside device/."""
    _require_public_root(root)

    def walk_error(error: OSError) -> None:
        raise error

    for directory, dirs, files in os.walk(root, onerror=walk_error, followlinks=False):
        parent = Path(directory)
        dirs[:] = [name for name in sorted(dirs) if not _private(parent / name)]
        for name in sorted(files):
            path = parent / name
            if not _private(path) and path.is_file():
                yield path


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--into-empty", action="store_true",
                        help="allow an existing, empty destination directory")
    args = parser.parse_args()
    _require_public_root(args.source)
    if args.into_empty and args.destination.exists():
        if not args.destination.is_dir() or _private(args.destination) or any(args.destination.iterdir()):
            parser.error("--into-empty requires a real, empty destination")
    shutil.copytree(args.source, args.destination, dirs_exist_ok=args.into_empty, **public_card_copy_args())


if __name__ == "__main__":
    main()
