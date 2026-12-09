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
            # Keep the baked-pet ordinary-rain paintings. For thunderstorms
            # use the exact overlay paintings matched to rain.lwfa and live pets.
            paired_storm = folder == "weather" and source.name in {
                "courtyard-storm-day.lwr", "courtyard-storm-night.lwr"}
            if name.exists() and not paired_storm:
                continue
            name.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, name)
    # The original flash-shadow faces match only identified storm paintings.
    rain_clip = ROOT / "assets-src" / "courtyard-rain-2026-12-07" / "runtime" / "rain.lwfa"
    if not (target / "weather" / "rain.lwfa").exists() and rain_clip.is_file():
        shutil.copy2(rain_clip, target / "weather" / "rain.lwfa")
    print(target)

if __name__ == "__main__":
    main()
