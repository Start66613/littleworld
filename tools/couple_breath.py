"""Bake the couple's breathing out of the painting they are painted into.

They are not a sprite - they are part of courtyard-day.lwr - so there is nothing
to animate without repainting the scene. Instead the couple's own rectangle is
cut out of the backdrop and re-pasted at the same place as a clip, which is
pixel-identical to the painting behind it. Inside that rectangle the chest and
shoulders are lifted by one or two pixels with a soft vertical ramp, and the
result is four frames: rest, inhale, full, exhale.

Because the patch covers exactly what it replaces, nothing else in the scene can
shift; the seam is not a seam at all.
"""
import io
import struct

from PIL import Image

DAY = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard-day.lwr'
SOURCE = r'build\courtyard-gen\actors\couple-crop.png'
OUT = r'build\courtyard-gen\breath'
BOX = (430, 120, 700, 470)      # must match COUPLE_BOX in the export tool
LIFT = (0, 1, 2, 1)
CLIP = (0, 0, 270, 200)         # only the part that moves: chest, shoulders, heads
CHEST = 130                     # rows above this line move, rows below stay
FEATHER = 60                    # rows over which the movement fades in


def breath_frames(base):
    width, height = base.size
    frames = []
    for lift in LIFT:
        frame = base.copy()
        for y in range(height):
            if y >= CHEST:
                continue
            ramp = min(1.0, (CHEST - y) / FEATHER)
            shift = int(round(lift * ramp))
            if not shift:
                continue
            for x in range(width):
                source_y = y + shift
                if source_y >= height:
                    continue
                frame.putpixel((x, y), base.getpixel((x, source_y)))
        frames.append(frame)
    return frames


def main():
    base = Image.open(SOURCE).convert('RGBA').crop(CLIP)
    frames = breath_frames(base)
    import os
    os.makedirs(OUT, exist_ok=True)
    for i, frame in enumerate(frames):
        frame.save(os.path.join(OUT, f'breath-{i}.png'))
    width, height = base.size
    print(f'{len(frames)} frames of {width}x{height} -> {OUT}')


if __name__ == '__main__':
    main()
