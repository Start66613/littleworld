"""Claim the environment loops this afternoon's job ledger paid for.

`private/v52-weather/environment-loop-jobs.json` lists 39 Meowa jobs, each
quoted at ten credits. Every one of them finished - polling job
job_c84c2d88... returns status success with an animation and its baked patch -
but only the five loops hard-coded in package_v52_weather.LOOPS were ever
fetched. The rest sat on the server while the yard swayed nothing.

This polls each recorded job, converts the primary animation through the same
convert_loop() the shipped packs went through, and writes weather/<name>.lwfa
into both the distributable overlay and the card image. Downloads are free.

    python tools/poll_v52_loops.py            # fetch and pack everything missing
    python tools/poll_v52_loops.py --only courtyard-clear-day-flowers
    python tools/poll_v52_loops.py --dry-run  # poll and report, write nothing
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEDGER = ROOT / "private/v52-weather/environment-loop-jobs.json"
DIST = ROOT / "dist/littleworld-v52-weather/littleworld/weather"
CARD = ROOT / "build/v52-card/littleworld/weather"
POLLS = ROOT / "build/v52-polls"
CLI = Path("D:/LittleWorld-Meowa/tools/meowa-skills-current/skills/game-assets/meowa.py")

sys.path.insert(0, str(ROOT / "tools"))
from package_v52_weather import convert_loop  # noqa: E402


def poll(job_id: str, out: Path) -> Path | None:
    """Ask the API for one job; return the primary animation it wrote."""
    command = [sys.executable, str(CLI), "poll", job_id, "--out", str(out), "--json"]
    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if result.returncode != 0:
        print(f"  poll failed: {result.stdout.strip()[-200:]} {result.stderr.strip()[-200:]}")
        return None
    payload = None
    for line in result.stdout.splitlines():
        line = line.strip()
        if line.startswith("{"):
            try:
                payload = json.loads(line)
            except json.JSONDecodeError:
                continue
    if not payload or payload.get("status") != "success":
        print(f"  status {payload.get('status') if payload else 'unreadable'}")
        return None
    # The primary render is fully opaque; the service also hands back a baked
    # patch whose alpha is feathered exactly the way the yard wants it.
    outputs = payload.get("outputs", [])
    for output in outputs:
        if output.get("output_key", "").startswith("auxiliary:baked_patch"):
            return Path(output["path"])
    for output in outputs:
        if output.get("role") == "primary":
            return Path(output["path"])
    return None


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--only", help="one ledger key")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
    keys = [args.only] if args.only else [k for k, v in ledger.items() if not v.get("packed_bytes")]
    if not keys:
        print("every recorded loop is already packed")
        return 0

    packed = failed = 0
    for key in keys:
        entry = ledger[key]
        element = key.rsplit("-", 1)[1]
        print(f"{key} (job {entry['job_id']})")
        webp = poll(entry["job_id"], POLLS / key)
        if webp is None:
            failed += 1
            continue
        blob, info = convert_loop(webp)
        if args.dry_run:
            print(f"  would write {len(blob)} B, {info['dimensions'][0]}x{info['dimensions'][1]},"
                  f" {info['frames']}f @ {info['frame_interval_ms']} ms (from {info['original_frames']}f)")
            packed += 1
            continue
        name = f"{key}.lwfa"
        for folder in (DIST, CARD):
            folder.mkdir(parents=True, exist_ok=True)
            (folder / name).write_bytes(blob)
        entry["status"] = "packed"
        entry["packed_bytes"] = len(blob)
        entry["dimensions"] = info["dimensions"]
        entry["frame_interval_ms"] = info["frame_interval_ms"]
        entry["original_frames"] = info["original_frames"]
        entry["element"] = element
        LEDGER.write_text(json.dumps(ledger, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"  wrote weather/{name}: {len(blob)} B, {info['dimensions'][0]}x{info['dimensions'][1]},"
              f" {info['frames']}f @ {info['frame_interval_ms']} ms")
        packed += 1
    print(f"\n{packed} packed, {failed} failed")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
