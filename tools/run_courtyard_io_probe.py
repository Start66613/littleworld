#!/usr/bin/env python3
"""Run a deterministic slow-card/cancellation probe using the Linux LVGL build.

Configure the host build with Unix Makefiles; this probe links the already
built simulator objects with GNU ld test wrappers, leaving the normal
simulator and firmware unchanged. No board is touched.
"""
# SPDX-License-Identifier: MIT
import pathlib
import shlex
import subprocess
import sys
import tempfile


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: run_courtyard_io_probe.py LINUX_HOST_BUILD_DIR", file=sys.stderr)
        return 2
    build = pathlib.Path(sys.argv[1]).resolve()
    source = pathlib.Path(__file__).resolve().parent.parent
    target = build / "CMakeFiles" / "LittleWorldAnniversary.dir"
    link = shlex.split((target / "link.txt").read_text())
    flags = []
    for line in (target / "flags.make").read_text().splitlines():
        if line.startswith(("C_DEFINES = ", "C_INCLUDES = ", "C_FLAGS = ")):
            flags.extend(shlex.split(line.split(" = ", 1)[1]))
    with tempfile.TemporaryDirectory(prefix="lw-io-") as tmp:
        tmp = pathlib.Path(tmp)
        obj, exe = tmp / "probe.o", tmp / "simulator"
        subprocess.run(
            [link[0], *flags, "-c", str(source / "tests/host/probe_courtyard_io.c"), "-o", str(obj)],
            cwd=build, check=True,
        )
        link[link.index("-o") + 1] = str(exe)
        link[1:1] = ["-Wl,--wrap=fread,--wrap=read,--wrap=v51_host_perf", str(obj)]
        subprocess.run(link, cwd=build, check=True)
        return subprocess.run(
            [str(exe), "--home-perf", str(source / "dist/littleworld-v51-sd/littleworld"), str(tmp / "capture")],
            cwd=build,
        ).returncode


if __name__ == "__main__":
    raise SystemExit(main())
