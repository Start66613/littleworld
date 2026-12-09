#!/usr/bin/env python3
"""Compose the public V5.2 weather demo card without touching a real SD card."""
# SPDX-License-Identifier: MIT
import argparse
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="new output directory; will contain littleworld/")
    args = parser.parse_args()
    out = args.destination.resolve()
    if out.exists():
        parser.error("destination already exists; choose a new directory")
    base = ROOT / "dist" / "littleworld-v51-sd" / "littleworld"
    weather = ROOT / "dist" / "littleworld-v52-weather" / "littleworld"
    if not (base / "content.lwcx").is_file() or not (weather / "weather").is_dir():
        parser.error("public base card and V5.2 weather overlay are required")
    target = out / "littleworld"
    shutil.copytree(base, target)
    for folder in ("weather", "sfx"):
        for source in sorted((weather / folder).rglob("*")):
            if not source.is_file():
                continue
            name = target / folder / source.relative_to(weather / folder)
            if name.exists():
                continue  # The base carries the newer four courtyard umbrella plates.
            name.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, name)
    print(target)

if __name__ == "__main__":
    main()
