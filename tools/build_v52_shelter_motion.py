#!/usr/bin/env python3
"""Pack two audited Meowa 464x169 bench loops for the baked wet yard.

Usage: build_v52_shelter_motion.py DAY.webp NIGHT.webp OUTPUT_DIRECTORY
Input origin is (308,288) on the V5.1 rain/storm yard plate. Only the
pet areas below the bench are visible in the result. This does no generation.
"""
from argparse import ArgumentParser
from pathlib import Path
from struct import pack
from PIL import Image

SOURCE = (308, 288)
CROP = (350, 325, 740, 429)
WIDTH, HEIGHT = CROP[2] - CROP[0], CROP[3] - CROP[1]
PETS = ((397, 374, 49, 42), (546, 396, 32, 25), (685, 376, 54, 46))
FRAMES, FRAME_MS = 6, 270


def alpha_mask():
    alpha = bytearray()
    for y in range(CROP[1], CROP[3]):
        for x in range(CROP[0], CROP[2]):
            distance = min(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
                           for cx, cy, rx, ry in PETS)
            feather = min(1.0, max(0.0, (1.0 - distance) * 3.0))
            alpha.append(round(255 * feather * feather * (3 - 2 * feather)))
    return alpha


def clip(path: Path, alpha: bytearray) -> bytes:
    crop = tuple(value - SOURCE[i % 2] for i, value in enumerate(CROP))
    out = bytearray()
    with Image.open(path) as image:
        if image.size != (464, 169) or image.n_frames != 39:
            raise ValueError(f"{path}: expected an audited 464x169, 39-frame Meowa bench loop")
        for frame in range(FRAMES):
            image.seek(frame * image.n_frames // FRAMES)
            rgb = image.convert("RGB").crop(crop)
            plane = bytearray()
            for r, g, b in rgb.getdata():
                c = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
                plane.extend((c & 255, c >> 8))
            out.extend(plane)
            out.extend(alpha)
    return bytes(out)


def main():
    cli = ArgumentParser(description=__doc__)
    for name in ("day", "night", "output"):
        cli.add_argument(name, type=Path)
    a = cli.parse_args()
    alpha = alpha_mask()
    a.output.mkdir(parents=True, exist_ok=True)
    for phase, source in (("day", a.day), ("night", a.night)):
        key = b"shelter.D" if phase == "day" else b"shelter.N"
        frames = clip(source, alpha)
        start = 16 + 32
        header = pack("<8sHHI", b"LWFA0001", 1, 1, start + len(frames))
        record = pack("<12s8HI", key, FRAMES, WIDTH, HEIGHT, 0, 0, 0, FRAME_MS, 0, start)
        (a.output / f"shelter-{phase}.lwfa").write_bytes(header + record + frames)


if __name__ == "__main__":
    main()
