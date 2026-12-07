"""Submit one recoverable Meowa job for each requested courtyard action."""
from __future__ import annotations

import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent
MEOWA_ROOT = Path("D:/LittleWorld-Meowa")
PYTHON = "D:/Espressif/LittleWorld/python/python.exe"
CLI = "D:/LittleWorld-Meowa/tools/meowa-skills-current/skills/game-assets/meowa.py"
INPUT = ROOT / "inputs"
LEDGER = ROOT / "jobs.json"

ACTIONS = [
    ("dog-rise", "dog-rest", "dog-stand", 24, "The same puppy slowly rises from lying on its belly into the final standing pose, pushing up on its front paws, then straightening its hind legs. Fixed camera."),
    ("dog-stand-idle", "dog-stand", None, 16, "The standing puppy breathes gently and wags its tail slowly. Its paws remain in place and the camera stays still."),
    ("cat-stand-idle", "cat-stand", None, 16, "The standing orange kitten breathes softly, blinks and sways its tail, with paws in place and a fixed camera."),
    ("cat-lie-down", "cat-stand", None, 24, "The orange kitten slowly bends its legs and settles down onto its belly with paws in front, then holds that lying pose. Fixed camera."),
    ("dog-jump", "dog-stand", "dog-stand", 16, "The puppy crouches, pushes off with its hind legs, tucks its paws while airborne and extends its paws to land gently in the final pose. Fixed camera."),
    ("cat-jump", "cat-stand", "cat-stand", 16, "The orange kitten crouches, springs upward, tucks its paws in midair and extends them for a soft landing in the final pose. Fixed camera."),
    ("slime-idle", "slime", None, 16, "The small round green slime gently squishes, breathes and blinks in place, returning to its original shape. Fixed camera."),
    ("dragon-flap", "dragon", None, 16, "The same green and gold dragon glides left while slowly beating its wings up and down in a continuous loop. Keep its body in place and the camera fixed."),
]


def run():
    rows = [{
        "name": "dog-rest-idle",
        "job_id": "job_51899eeac93743429fe84122eddfb596",
        "cost": 25,
    }]
    for name, first, last, frames, prompt in ACTIONS:
        args = [
            PYTHON, CLI, "anim", "v2",
            "--first-frame", str(INPUT / f"{first}.png"),
            "--prompt", prompt, "--style-mode", "hd", "--quality", "medium",
            "--frames", str(frames), "--alpha-mode", "soft", "--auto-scale-to-input",
            "--remove-bg", "standard", "--remove-bg-batch-size", "8",
            "--no-optimize-prompt", "--output-dir", str(ROOT / name), "--json",
        ]
        if last is not None:
            args.extend(["--last-frame", str(INPUT / f"{last}.png")])
        else:
            args.extend(["--animation-mode", "non_loop" if name == "cat-lie-down" else "loop"])
        quote = subprocess.run(args + ["--quote"], cwd=MEOWA_ROOT, capture_output=True, text=True, encoding="utf-8")
        if quote.returncode:
            print(f"{name}: quote failed: {quote.stderr.strip()[-500:]}", flush=True)
            break
        estimate = json.loads(quote.stdout)["estimated_credits"]
        result = subprocess.run(
            args + ["--max-credits", str(estimate), "--idempotency-key",
                    f"littleworld-20261206-{name}-v1", "--no-wait"],
            cwd=MEOWA_ROOT, capture_output=True, text=True, encoding="utf-8"
        )
        if result.returncode:
            print(f"{name}: submission failed: {result.stderr.strip()[-500:]}", flush=True)
            break
        receipt = json.loads(result.stdout)
        rows.append({"name": name, "job_id": receipt["job_id"], "cost": receipt["credit_cost"]})
        LEDGER.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"{name}: {receipt['job_id']} ({receipt['credit_cost']} credits)", flush=True)
    print(f"Submitted {len(rows)} jobs; recorded cost {sum(row['cost'] for row in rows)} credits.", flush=True)


if __name__ == "__main__":
    run()
