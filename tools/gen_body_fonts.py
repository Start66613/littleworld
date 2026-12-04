#!/usr/bin/env python3
"""Regenerate the 18/22/28 px WenKai fonts used by the native UI."""
import argparse
import hashlib
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT_DIR = ROOT / "firmware/components/lw_ui/fonts"
SOURCES = ("firmware/components/lw_ui", "firmware/components/lw_core", "firmware/main", "host", "rpg")
SIZES = (18, 22, 28)
FONT_SHA = "cd1a6fa39c4ea42fd8f4e289945789b0e510cf7016435640f8893cdad9b220f3"
C_STRING = re.compile(r'"(?:[^"\\]|\\.)*"')
GLYPH = re.compile(r"/\* U\+([0-9A-Fa-f]+)")


def glyphs(text):
    return {chr(int(code, 16)) for code in GLYPH.findall(text)}


def repository_chars():
    chars = set()
    for directory in SOURCES:
        for source in (ROOT / directory).rglob("*"):
            if source.suffix not in (".c", ".h") or "fonts" in source.parts:
                continue
            # The IME dictionary uses the separate card typing font.
            if source.name == "lw_v51_pinyin_dict.c":
                continue
            for literal in C_STRING.findall(source.read_text(encoding="utf-8-sig")):
                chars.update(char for char in literal if 0x7F <= ord(char) <= 0xFFFF)
    return chars


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", type=Path, required=True)
    parser.add_argument("--converter", type=Path,
                        default=ROOT / "tools/fonts/node_modules/lv_font_conv/lib/cli.js")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if hashlib.sha256(args.font.read_bytes()).hexdigest() != FONT_SHA:
        parser.error("expected the pinned LXGWWenKaiScreen v1.522 TTF")
    chars = repository_chars()
    outputs = [FONT_DIR / f"lw_font_{size}.c" for size in SIZES]
    previous = [path.read_text(encoding="utf-8") for path in outputs]
    for output in previous:
        chars.update(char for char in glyphs(output) if ord(char) >= 0x7F)

    stale = []
    with tempfile.TemporaryDirectory(prefix="littleworld-fonts-") as scratch:
        scratch = Path(scratch)
        charset = scratch / "charset.txt"
        charset.write_text("".join(sorted(chars)), encoding="utf-8")
        for size, path, old in zip(SIZES, outputs, previous):
            draft = scratch / path.name
            subprocess.run(["node", str(ROOT / "tools/gen_fonts.js"), "--font", str(args.font.resolve()),
                            "--size", str(size), "--charset", str(charset), "--output", str(draft),
                            "--converter", str(args.converter.resolve())], check=True)
            generated = draft.read_text(encoding="utf-8")
            generated = re.sub(r" \* Opts: .*", f" * Source: LXGWWenKaiScreen.ttf, {size}px.",
                               generated, count=1).rstrip() + "\n"
            missing = chars - glyphs(generated)
            if missing:
                parser.error(f"{path.name} missing glyphs {''.join(sorted(missing))}")
            if generated != old:
                stale.append(path.name)
                if not args.check:
                    path.write_text(generated, encoding="utf-8", newline="\n")
    if args.check and stale:
        parser.error(f"stale generated fonts: {', '.join(stale)}")


if __name__ == "__main__":
    main()
