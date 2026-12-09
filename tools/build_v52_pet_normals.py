#!/usr/bin/env python3
"""Pack exact public LWFA pet frames processed by Meowa's offline normal tool."""
# SPDX-License-Identifier: MIT
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

NAMES = ("cat.walk", "cat.left", "dog.walk", "dog.left", "slime.walk")


def read_tracks(source):
    if len(source) < 16 or source[:8] != b"LWFA0001":
        raise ValueError("source is not LWFA v1")
    version, count, size = struct.unpack_from("<HHI", source, 8)
    end = 16 + count * 32
    if version != 1 or size != len(source) or count > 48 or end > size:
        raise ValueError("invalid LWFA directory")
    for i in range(count):
        pos = 16 + i * 32
        name = source[pos:pos+12].rstrip(b"\0").decode("ascii")
        if name not in NAMES:
            continue
        frames, width, height = struct.unpack_from("<HHH", source, pos + 12)
        start, = struct.unpack_from("<I", source, pos + 28)
        length = width * height * 3 * frames
        if not (1 <= width <= 512 and 1 <= height <= 512 and 1 <= frames <= 32
                and end <= start and start + length <= size):
            raise ValueError(f"bad frame span for {name}")
        yield name, frames, width, height, source[start:start + length]


def unpack_frame(frame, w, h):
    count = w * h
    packed = np.frombuffer(frame, dtype="<u2", count=count).astype(np.uint32)
    rgba = np.stack(((packed >> 11) * 255 // 31,
                     ((packed >> 5) & 63) * 255 // 63,
                     (packed & 31) * 255 // 31,
                     np.frombuffer(frame, dtype="u1", count=count, offset=count*2)), axis=-1)
    return Image.fromarray(rgba.astype("u1").reshape((h, w, 4)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="published courtyard.lwfa")
    parser.add_argument("output", type=Path, help="new or empty lighting directory")
    parser.add_argument("--meowa-script", type=Path, required=True, help="official Meowa scripts/normal-map.py")
    args = parser.parse_args()
    if args.output.exists() and (not args.output.is_dir() or any(args.output.iterdir())):
        parser.error("output directory must be new or empty")
    records = list(read_tracks(args.source.read_bytes()))
    if sorted(row[0] for row in records) != sorted(NAMES):
        parser.error("the public pack must contain all five named walk clips")
    args.output.mkdir(parents=True, exist_ok=True)
    for name, frames, w, h, payload in records:
        stride = w * h * 3
        with tempfile.TemporaryDirectory(prefix="lw-meowa-") as workspace:
            original = Path(workspace) / "original"
            output = Path(workspace) / "normal"
            original.mkdir()
            images = []
            for i in range(frames):
                image = unpack_frame(payload[i*stride:(i+1)*stride], w, h)
                image.save(original / f"{i:02d}.png")
                images.append(image)
            process = subprocess.run([sys.executable, str(args.meowa_script.resolve()), str(original),
                                      "--output", str(output)], check=True, capture_output=True, text=True)
            if not output.is_dir():
                raise ValueError(process.stdout)
            data = bytearray(struct.pack("<8sHHHH", b"LWNM0001", w, h, frames, 0))
            for i, image in enumerate(images):
                rgba = Image.open(output / f"{i:02d}.png").convert("RGBA")
                if rgba.size != image.size:
                    raise ValueError(f"Meowa changed dimensions for {name} frame {i}")
                expected = np.asarray(image.getchannel("A"))
                # The official offline tool flattens the faint <=3% alpha
                # fringe. The sidecar discards its A; the original sprite
                # alpha is still the only silhouette used by the engine.
                if not np.array_equal(np.asarray(rgba.getchannel("A")),
                                      np.where(expected > 7, expected, 0)):
                    raise ValueError(f"Meowa changed the opaque silhouette for {name} frame {i}")
                data.extend(rgba.convert("RGB").tobytes())
            (args.output / f"{name}.lwn").write_bytes(data)
            print(f"{name}: {w}×{h} × {frames} frames, {len(data)} B")


if __name__ == "__main__":
    main()
