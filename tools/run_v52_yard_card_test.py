#!/usr/bin/env python3
"""Exercise the native courtyard with the complete public V5.2 TF overlay."""
# SPDX-License-Identifier: MIT
from pathlib import Path
import subprocess
import sys
import tempfile


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: run_v52_yard_card_test.py SIMULATOR OUTPUT_DIRECTORY", file=sys.stderr)
        return 2
    executable = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2]).resolve()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".card-", dir=output) as temp:
        public_card = Path(temp) / "example"
        pack = Path(__file__).resolve().with_name("package_v52_weather.py")
        subprocess.run([sys.executable, str(pack), str(public_card)], check=True)
        # Keep the test state and framebuffer snapshots isolated and temporary.
        capture = Path(temp) / "frames"
        return subprocess.run([str(executable), "--home-test", str(public_card / "littleworld"), str(capture)]).returncode


if __name__ == "__main__":
    raise SystemExit(main())
