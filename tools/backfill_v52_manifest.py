"""Record the claimed loops in docs/v52/weather-assets.json.

poll_v52_loops.py writes the packs; the manifest is what the card builder and the
review notes read, so every pack needs an entry there too: file, bytes, sha256,
scene, weather, daypart, element, dimensions, frames, interval, job id, credits.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEDGER = ROOT / "private/v52-weather/environment-loop-jobs.json"
MANIFEST = ROOT / "docs/v52/weather-assets.json"
WEATHER = ROOT / "dist/littleworld-v52-weather/littleworld/weather"
WEATHERS = ("clear", "cloudy", "overcast", "rain", "storm")


def split_name(name: str) -> dict | None:
    """courtyard-rain-night-vine -> scene/weather/daypart/element."""
    for weather in WEATHERS:
        for daypart in ("day", "night"):
            for element in ("vine", "flowers", "puddle", "curtain", "couple"):
                if name.endswith(f"-{weather}-{daypart}-{element}"):
                    scene = name[: -(len(weather) + len(daypart) + len(element) + 4)]
                    return {"scene": scene, "weather": weather, "daypart": daypart, "element": element}
    return None


def main() -> int:
    ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    known = {item["file"] for item in manifest["resources"]}
    added = 0
    for name, entry in sorted(ledger.items()):
        relative = f"weather/{name}.lwfa"
        if relative in known or not entry.get("packed_bytes"):
            continue
        path = WEATHER / f"{name}.lwfa"
        if not path.exists():
            continue
        parts = split_name(name)
        if parts is None:
            print(f"cannot read a scene out of {name}, skipped")
            continue
        blob = path.read_bytes()
        manifest["resources"].append({
            "file": relative,
            "bytes": len(blob),
            "sha256": hashlib.sha256(blob).hexdigest(),
            **parts,
            "dimensions": entry["dimensions"],
            "frames": 8,
            "frame_interval_ms": entry["frame_interval_ms"],
            "position": entry["position"],
            "anchor": [0, 0],
            "frame_memory_bytes": entry["dimensions"][0] * entry["dimensions"][1] * 3,
            "meowa_job_id": entry["job_id"],
            "credits": entry.get("credits", 10),
            "source": "Meowa official animation, local region",
        })
        known.add(relative)
        added += 1
    MANIFEST.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{added} entries added, {len(manifest['resources'])} resources in the manifest")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
