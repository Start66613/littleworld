"""Exercise the actual desktop entry with/without synthetic residents, never on TF."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def pack(path):
    width, height = 8, 12
    header = b"LWM1" + bytes((2, 9, 0, 0))
    data = bytearray()
    for role in range(2):
        for slot in range(9):
            count = 4 if 1 <= slot <= 6 else 1
            ms = 140 if slot == 1 else 130 if slot == 2 else 100
            header += struct.pack("<5BHB", width, height, width // 2, height,
                                  count, ms, 0)
            for frame in range(count):
                rgb = 0x07e0 if role else 0xf800
                rgb += frame
                pixels = struct.pack("<H", rgb) * (width * height)
                data.extend(pixels + bytes([255]) * (width * height))
    path.write_bytes(header + data)


def book_pack(path):
    width, height = 8, 12
    header = b"LWB1" + bytes((4, 0, 0, 0))
    data = bytearray()
    for clip in range(4):
        count = 1 if clip == 0 else 4
        header += struct.pack("<5BHB", width, height, width // 2, height,
                              count, 100, 0)
        for frame in range(count):
            pixels = struct.pack("<H", 31 + frame + 32 * clip) * (width * height)
            data.extend(pixels + bytes([255]) * (width * height))
    path.write_bytes(header + data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("simulator", type=Path)
    parser.add_argument("--scratch", type=Path, help="existing temporary directory; on Windows use a D: directory")
    args = parser.parse_args()
    tools = Path(__file__).resolve().parents[2] / "tools"
    sys.path.insert(0, str(tools))
    from package_v52_weather import compose
    with tempfile.TemporaryDirectory(prefix="lw-resident-runtime-", dir=args.scratch) as name:
        out = Path(name)
        card = out / "card"
        compose(card)
        subprocess.run([str(args.simulator.resolve()), "--resident-test-without",
                        str(card), str(out / "without")], check=True)
        pack(card / "weather" / "room-residents-base.lwm")
        subprocess.run([str(args.simulator.resolve()), "--resident-test-with",
                        str(card), str(out / "with")], check=True)
        book = card / "weather" / "room-resident-book.lwb"
        book_pack(book)
        subprocess.run([str(args.simulator.resolve()), "--resident-test-book",
                        str(card), str(out / "book")], check=True)
        book.write_bytes(book.read_bytes()[:75])
        subprocess.run([str(args.simulator.resolve()), "--resident-test-with",
                        str(card), str(out / "corrupt-book")], check=True)
        # Truncation must never hide the supported paired artwork.
        p = card / "weather" / "room-residents-base.lwm"
        p.write_bytes(p.read_bytes()[:160])
        subprocess.run([str(args.simulator.resolve()), "--resident-test-without",
                        str(card), str(out / "corrupt")], check=True)


if __name__ == "__main__":
    main()
