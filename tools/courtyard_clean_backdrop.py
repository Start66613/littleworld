"""Erase the painted pets from the courtyard backdrops.

The painting has the puppy, the kitten and the slime lying on the paving, and the
sprite clips were drawn on top of exactly those spots - fine while the sprites
never moved. Now that they wander, the painting would be left holding three
ghosts.

Each painted pet is covered with paving taken from directly above it, where the
cobbles are clear, and the seam is feathered over a few pixels. Blending happens
in 8 bit RGB: doing it in RGB565 with one mask per channel is how the first
attempt ended up painting magenta frames.
"""
import numpy as np

DAY = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard-day.lwr'
NIGHT = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard-night.lwr'
WIDTH, HEIGHT = 1024, 600

# x0, y0, x1, y1 of the painted pet, and how far up to borrow clean paving.
PATCHES = [
    (226, 366, 348, 458, -96, 0),    # puppy: paving above
    (734, 374, 818, 458, -92, 0),    # kitten: paving above
    (596, 448, 706, 512, 0, 150),    # slime: paving to the right, the bench leg is above it
]
FEATHER = 10


def to_rgb(values):
    r = ((values >> 11) & 0x1F).astype(np.int32)
    g = ((values >> 5) & 0x3F).astype(np.int32)
    b = (values & 0x1F).astype(np.int32)
    return r * 255 // 31, g * 255 // 63, b * 255 // 31


def to_565(rgb):
    r, g, b = rgb
    return (((r * 31 // 255) & 0x1F) << 11) | (((g * 63 // 255) & 0x3F) << 5) | ((b * 31 // 255) & 0x1F)


def erase(path):
    raw = open(path, 'rb').read()
    header = raw[:16]
    values = np.frombuffer(raw, dtype='<u2', count=WIDTH * HEIGHT, offset=16).reshape(HEIGHT, WIDTH).copy()
    red, green, blue = to_rgb(values)

    for x0, y0, x1, y1, dy, dx in PATCHES:
        for y in range(y0, y1):
            for x in range(x0, x1):
                sy = y + dy
                sx = x + dx
                if sy < 0 or sy >= HEIGHT or sx < 0 or sx >= WIDTH:
                    continue
                edge = min(x - x0, x1 - 1 - x, y - y0, y1 - 1 - y)
                if edge < 0:
                    continue
                weight = 1.0 if edge >= FEATHER else edge / FEATHER
                if weight <= 0.0:
                    continue
                blend = (int(red[y, x] * (1 - weight) + red[sy, sx] * weight),
                         int(green[y, x] * (1 - weight) + green[sy, sx] * weight),
                         int(blue[y, x] * (1 - weight) + blue[sy, sx] * weight))
                values[y, x] = to_565(blend)

    out = bytearray(header)
    out += values.astype('<u2').tobytes()
    open(path, 'wb').write(bytes(out))
    print(f'cleaned {path}')


def main():
    for path in (DAY, NIGHT):
        erase(path)


if __name__ == '__main__':
    main()
