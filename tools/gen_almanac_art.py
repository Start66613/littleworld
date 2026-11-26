#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Paint Little World's overlook and bake unscaled LVGL RGB565 images.

The artwork is composed in a single 300×165 pixel grid. The emitter duplicates
each column and row at compile time to keep the renderer on the direct path.
Pillow is used only by this offline tool.
"""

import argparse
from itertools import groupby
import math
from pathlib import Path
from random import Random

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "firmware/components/lw_ui/src/lw_almanac_art_data.inc"
WIDTH, HEIGHT = 300, 165
HORIZON = 90

PALETTES = {
    "day": {
        "sky": ("#566e92", "#849bab", "#b7c6c8", "#e7c6ae", "#ead2b3"),
        "cloud": ("#d9b7a8", "#efd0b1", "#f9e0bf"),
        "mountain": ("#a1a7b3", "#7f8da3", "#647b8f", "#536c7a"),
        "mountain_lit": ("#b9bbc0", "#96a6ae", "#829ca6", "#607d83"),
        "lake": ("#a0b6bb", "#789ba3", "#476d80", "#345267"),
        "sun": ("#fff0ce", "#f7d6aa"),
        "reflection": "#d2b9a7",
        "shore": ("#496770", "#648187", "#819a91"),
        "grass": ("#243e4a", "#36545b", "#4a6963", "#6b8270", "#95a180"),
        "pine": ("#213843", "#304b50", "#426057", "#58766a"),
        "path": ("#616a62", "#7e8872", "#a0a489"),
        "wood": ("#313d4a", "#4c4b51", "#777067", "#a89578"),
        "flower": ("#9e6882", "#d0919b", "#e4baaa", "#f2d2a4"),
        "lamp": ("#985e4a", "#d99561", "#ffdb9a", "#fff2c4"),
        "roof": ("#575769", "#796676", "#9a7a7d"),
    },
    "night": {
        "sky": ("#151c36", "#242943", "#363652", "#594663", "#826475"),
        "cloud": ("#48405b", "#61506a", "#8f6a78"),
        "mountain": ("#64586d", "#4d4a65", "#383d58", "#29384e"),
        "mountain_lit": ("#867283", "#625e78", "#50536e", "#40516b"),
        "lake": ("#5a6078", "#42536d", "#314867", "#263751"),
        "sun": ("#f8dfbc", "#a67d91"),
        "reflection": "#b396a3",
        "shore": ("#263950", "#37495e", "#526071"),
        "grass": ("#152b3a", "#203b49", "#305059", "#47676b", "#718780"),
        "pine": ("#131f32", "#1d3042", "#2b4352", "#3b5864"),
        "path": ("#484956", "#62626a", "#837685"),
        "wood": ("#28263b", "#443b4c", "#6c5260", "#94706f"),
        "flower": ("#805879", "#b77993", "#d49ba1", "#e6bd9b"),
        "lamp": ("#925966", "#ca8269", "#facc91", "#fff0bf"),
        "roof": ("#36354c", "#55435d", "#705369"),
    },
}


def rgb(value):
    return tuple(bytes.fromhex(value[1:]))


def mix(a, b, t):
    t = max(0, min(1, t))
    return tuple(round(left + (right - left) * t) for left, right in zip(a, b))


def ramp(palette, positions, value):
    for i, high in enumerate(positions[1:]):
        if value <= high:
            weight = (value - positions[i]) / (high - positions[i])
            return mix(rgb(palette[i]), rgb(palette[i + 1]), weight)
    return rgb(palette[-1])


def ridge(points, rng, amplitude):
    result = []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        for x in range(x0, x1):
            t = (x - x0) / (x1 - x0)
            speckle = rng.choice((-1, 0, 0, 0, 1))
            ripple = math.sin(x * 0.52) * amplitude + math.sin(x * 0.12) * amplitude
            result.append((x, round(y0 + (y1 - y0) * t + ripple + speckle)))
    result.append(points[-1])
    return result


def pines(draw, x, y, size, colors, rng, highlighted=False):
    """A narrow spruce with staggered branch lengths and a broken lit edge."""
    top = y - size
    draw.line((x, top + 1, x, y), fill=colors[0], width=max(1, size // 19))
    for offset in range(4, size - 2, 3 if size < 35 else 4):
        spread = max(1, round(offset * 0.31))
        left = spread + rng.randrange(-1, 2)
        right = spread + rng.randrange(-1, 2)
        bough = top + offset
        draw.polygon(
            [(x, bough - 5), (x - left, bough + 2), (x - left + 2, bough + 3),
             (x - 2, bough + 2), (x, bough + 4), (x + 2, bough + 2),
             (x + right - 2, bough + 3), (x + right, bough + 2)],
            fill=colors[1],
        )
        draw.line((x - left + 2, bough + 1, x - 1, bough - 2), fill=colors[2])
        if highlighted and offset % 3 != 0:
            draw.point((x - left + 2, bough + 1), fill=colors[3])


def cloud(draw, x, y, length, depth, colors, rng):
    """Long broken pixel clusters with softly lit lower edges."""
    for i in range(4):
        start = x + round(length * i * 0.08) + rng.randrange(-2, 3)
        end = x + length - round(length * abs(i - 2) * 0.07)
        row = y + round(depth * i / 3)
        draw.line((start, row, end, row), fill=colors[min(i, 2)])
    for i in range(1, 4):
        top = y - rng.randrange(1, depth + 2)
        center = x + round(length * (i + 0.25) / 5)
        reach = max(2, round(length / (4.5 + i)))
        draw.polygon(
            [(center - reach, y + 1), (center - reach // 2, top + 1),
             (center, top), (center + reach // 2, top + 1),
             (center + reach, y + 1)],
            fill=colors[0],
        )
    draw.line((x - 4, y + depth + 2, x + length // 3, y + depth + 2), fill=colors[1])
    draw.line((x + length // 2, y + depth + 3, x + length + 4, y + depth + 3),
              fill=colors[0])


def cottage(draw, x, y, width, p, lit=True):
    wall_h = width // 2 + 1
    draw.rectangle((x, y - wall_h, x + width, y), fill=p["wood"][1])
    draw.rectangle((x + width // 2, y - wall_h, x + width, y), fill=p["wood"][2])
    roof = y - wall_h
    draw.polygon(((x - 2, roof), (x + width // 2 - 1, roof - width // 2),
                  (x + width // 2 + 3, roof - width // 2),
                  (x + width + 2, roof), (x + width + 2, roof + 1),
                  (x - 2, roof + 1)), fill=p["roof"][0])
    draw.line((x - 2, roof, x + width // 2 - 1, roof - width // 2), fill=p["roof"][2])
    draw.line((x + width // 2 + 3, roof - width // 2, x + width + 2, roof), fill=p["roof"][1])
    draw.rectangle((x + width - 3, roof - 4, x + width - 2, roof - 1), fill=p["wood"][0])
    if lit:
        draw.rectangle((x + 2, y - 4, x + 3, y - 3), fill=p["lamp"][2])
        draw.point((x + 3, y - 4), fill=p["lamp"][3])
    draw.rectangle((x + width - 4, y - 4, x + width - 2, y), fill=p["wood"][0])


def lantern(draw, x, y, post_height, p):
    draw.line((x, y, x, y - post_height), fill=p["wood"][0], width=2)
    draw.line((x, y - 2, x, y - post_height), fill=p["wood"][2])
    top = y - post_height - 5
    draw.rectangle((x - 2, top, x + 2, top + 4), fill=p["lamp"][1])
    draw.rectangle((x - 1, top, x + 1, top + 3), fill=p["lamp"][2])
    draw.point((x, top + 1), fill=p["lamp"][3])
    draw.line((x - 2, top - 1, x + 2, top - 1), fill=p["wood"][0])
    draw.point((x, top - 2), fill=p["wood"][0])


def paint(phase):
    p = PALETTES[phase]
    night = phase == "night"
    rng = Random(2725)
    image = Image.new("RGB", (WIDTH, HEIGHT))
    draw = ImageDraw.Draw(image)
    colors = {name: tuple(rgb(color) for color in palette)
              for name, palette in p.items() if isinstance(palette, tuple)}
    sun_x, sun_y = (107, 33) if not night else (107, 31)

    # Sky has a highlighted center and restrained, ordered pixel dithering.
    matrix = ((0, 2), (3, 1))
    for y in range(HORIZON + 1):
        base = ramp(p["sky"], (0, 20, 43, 69, HORIZON), y)
        for x in range(WIDTH):
            dx, dy = (x - sun_x) / 77, (y - sun_y) / 38
            warmth = max(0.0, 1 - math.hypot(dx, dy)) ** 1.5
            tone = mix(base, colors["sun"][1], warmth * (0.19 if night else 0.37))
            dither = matrix[y % 2][x % 2] - 1
            draw.point((x, y), fill=tuple(min(255, max(0, v + dither)) for v in tone))

    if night:
        stars = Random(197)
        for _ in range(55):
            x, y = stars.randrange(10, WIDTH - 10), stars.randrange(3, 67)
            if math.hypot(x - sun_x, y - sun_y) > 19:
                sky = image.getpixel((x, y))
                draw.point((x, y), fill=mix(sky, colors["sun"][0], stars.uniform(0.18, 0.65)))
        for x, y in ((41, 17), (149, 29), (194, 11), (239, 35), (275, 16)):
            star = mix(image.getpixel((x, y)), colors["sun"][0], 0.70)
            draw.line((x - 1, y, x + 1, y), fill=star)
            draw.line((x, y - 1, x, y + 1), fill=star)
            draw.point((x, y), fill=colors["sun"][0])

    # Both lighting variants paint an original celestial body on the same sightline.
    radius = 10 if not night else 8
    draw.ellipse((sun_x - radius, sun_y - radius, sun_x + radius, sun_y + radius),
                 fill=colors["sun"][0])
    if night:
        for sx, sy, w in ((-4, -2, 2), (0, 4, 3), (2, -5, 2), (-2, 1, 2)):
            draw.line((sun_x + sx, sun_y + sy, sun_x + sx + w, sun_y + sy),
                      fill=mix(colors["sun"][0], colors["sun"][1], 0.38))

    for x, y, w, h in ((-4, 36, 61, 3), (27, 51, 49, 4), (92, 54, 42, 2),
                       (142, 41, 74, 4), (217, 25, 67, 3), (257, 51, 59, 3),
                       (183, 64, 75, 2)):
        sky = image.getpixel((max(0, x), y))
        cloud(draw, x, y, w, h, tuple(mix(sky, c, 0.61 if night else 0.72)
                                     for c in colors["cloud"]), rng)

    # Distant layers fall away into a saddle. Each face is cut at visible crags.
    formations = [
        ([(0, 73), (17, 65), (39, 51), (50, 58), (68, 48), (81, 59), (95, 63),
          (115, 73), (129, 69), (149, 65), (166, 49), (177, 54), (191, 45),
          (214, 64), (234, 62), (254, 51), (273, 56), (290, 47), (299, 52)], 0.65),
        ([(0, 75), (20, 68), (38, 64), (64, 68), (85, 72), (100, 77),
          (121, 80), (143, 77), (164, 65), (180, 61), (196, 66), (216, 75),
          (241, 72), (259, 61), (274, 68), (299, 62)], 0.75),
        ([(0, 74), (14, 72), (38, 76), (62, 80), (90, 86), (120, 91),
          (147, 85), (165, 81), (182, 74), (211, 79), (232, 74),
          (250, 76), (271, 69), (291, 72), (299, 70)], 0.65),
    ]
    faces = (
        [(39, 51, -17), (68, 48, -16), (166, 49, -16), (191, 45, -16),
         (254, 51, -12), (290, 47, -15)],
        [(38, 64, 22), (180, 61, 23), (259, 61, -20)],
        [(14, 72, 13), (182, 74, -17), (232, 74, -12), (271, 69, -15)],
    )
    for layer, ((points, fuzz), peaks) in enumerate(zip(formations, faces)):
        line = ridge(points, rng, fuzz)
        draw.polygon(line + [(WIDTH - 1, HORIZON + 3), (0, HORIZON + 3)],
                     fill=colors["mountain"][layer])
        for peak_x, peak_y, lead in peaks:
            anchor_x, anchor_y = line[peak_x]
            end_x = anchor_x + lead
            draw.polygon(
                [(anchor_x, max(anchor_y, peak_y)), (end_x // 2 + anchor_x // 2, anchor_y + 6),
                 (end_x, anchor_y + 14), (end_x + lead // 2, anchor_y + 17),
                 (anchor_x + lead // 3, anchor_y + 14), (anchor_x + lead // 4, anchor_y + 8)],
                fill=colors["mountain_lit"][layer],
            )
        if layer == 0:
            for x, y, lead in peaks:
                draw.line((x + min(0, lead // 4), y + 4, x + max(0, lead // 6), y + 4),
                          fill=mix(colors["mountain_lit"][0], colors["sun"][1], 0.29))

    for y in range(HORIZON, HEIGHT):
        draw.line((0, y, WIDTH - 1, y),
                  fill=ramp(p["lake"], (HORIZON, 108, 139, HEIGHT - 1), y))
    draw.line((0, HORIZON, WIDTH - 1, HORIZON), fill=colors["shore"][1])

    # Water's depth is expressed with long, low-contrast horizontal reflections.
    for y in range(HORIZON + 1, HEIGHT):
        count = 9 if y < 127 else 5
        for _ in range(count):
            x = rng.randrange(WIDTH)
            base = image.getpixel((x, y))
            target = colors["shore"][0] if rng.randrange(2) else rgb(p["reflection"])
            length = rng.randint(2, 7 + (y - HORIZON) // 4)
            draw.line((x, y, x + length, y), fill=mix(base, target, rng.uniform(0.15, 0.39)))
        if y < 143:
            width = 8 + (y - HORIZON) // 2
            x = sun_x + rng.randint(-width, width)
            base = image.getpixel((x, y))
            strength = rng.uniform(0.25, 0.78) * (1 - (y - HORIZON) / 73)
            draw.line((x, y, x + rng.randint(2, width // 2 + 2), y),
                      fill=mix(base, rgb(p["reflection"]), strength))

    # Small peninsula, a late-window village, and a dock reaching into the lake.
    draw.polygon([(0, 89), (19, 86), (43, 87), (56, 91), (66, 94), (78, 95),
                  (66, 99), (47, 99), (38, 100), (20, 99), (0, 105)], fill=colors["shore"][0])
    draw.line((3, 96, 33, 93, 62, 95, 75, 95), fill=colors["shore"][1])
    for x, y, size in ((2, 98, 18), (8, 97, 14), (14, 94, 15), (23, 94, 10),
                       (46, 93, 11), (54, 94, 12), (60, 95, 10), (66, 96, 9)):
        pines(draw, x, y, size, colors["pine"], rng)
    cottage(draw, 19, 94, 12, colors)
    cottage(draw, 35, 95, 9, colors)
    draw.line((40, 97, 47, 99, 58, 105, 64, 105), fill=colors["wood"][2], width=2)
    for x, y in ((46, 99), (55, 103), (62, 105)):
        draw.line((x, y, x, y + 2), fill=colors["wood"][0])
    if night:
        for x, y in ((21, 101), (37, 102), (63, 110)):
            for dy in range(0, 7, 2):
                base = image.getpixel((x, y + dy))
                draw.line((x - dy // 2, y + dy, x + 2 + dy // 2, y + dy),
                          fill=mix(base, colors["lamp"][1], 0.44 - dy * 0.05))

    # Paper boat and its silver wake.
    draw.line((146, 119, 153, 119), fill=colors["shore"][2])
    draw.polygon([(149, 117), (155, 116), (161, 117), (159, 119), (151, 119)],
                 fill=colors["wood"][1])
    draw.polygon([(153, 116), (156, 113), (158, 116)], fill=colors["sun"][0])
    draw.line((152, 120, 160, 120), fill=colors["shore"][1])

    # Foreground shelves curve around the viewpoint on the right.
    contours = [
        ([(0, 123), (14, 126), (30, 134), (47, 137), (61, 142), (85, 147),
          (98, 150), (121, 149), (141, 145), (163, 136), (178, 127), (197, 125),
          (216, 117), (230, 114), (253, 113), (278, 110), (299, 107)], 2),
        ([(0, 129), (12, 131), (28, 137), (44, 142), (67, 148), (82, 151),
          (106, 155), (132, 153), (152, 147), (178, 137), (196, 134),
          (224, 123), (245, 121), (271, 117), (299, 114)], 1),
        ([(0, 144), (19, 144), (41, 150), (64, 158), (113, 163), (151, 158),
          (184, 147), (208, 147), (232, 140), (251, 135), (271, 127), (299, 125)], 0),
    ]
    shoreline = []
    for points, tone in contours:
        line = ridge(points, rng, 0.9)
        shoreline = shoreline or line
        draw.polygon(line + [(WIDTH - 1, HEIGHT - 1), (0, HEIGHT - 1)], fill=colors["grass"][tone])
        if tone > 0:
            for x in range(2, WIDTH, 3):
                _, y = line[x]
                if rng.random() < 0.56:
                    draw.line((x, y, x + rng.randint(1, 4), y), fill=colors["grass"][tone + 1])

    path = [(174, 165), (187, 157), (208, 148), (223, 142), (234, 138),
            (245, 131), (262, 129), (275, 125), (293, 124), (299, 121),
            (299, 129), (282, 134), (265, 136), (251, 142), (241, 148),
            (229, 155), (222, 161), (218, 165)]
    draw.polygon(path, fill=colors["path"][1])
    draw.line(path[:10], fill=colors["path"][2], width=1)
    draw.line(path[10:], fill=colors["path"][0], width=2)

    for _ in range(420):
        x, y = rng.randrange(WIDTH), rng.randrange(110, HEIGHT)
        if y < shoreline[x][1] + 1:
            continue
        base = image.getpixel((x, y))
        if base in colors["path"]:
            draw.point((x, y), fill=mix(base, colors["path"][2], 0.56))
            continue
        shade = colors["grass"][rng.choice((1, 2, 3, 3, 4))]
        stem = rng.choice((0, 0, 1, 2, 3))
        draw.line((x, y, x + 1, y - stem), fill=mix(base, shade, 0.75))
    for x, y, count in ((21, 143, 8), (55, 153, 11), (94, 158, 8), (161, 150, 5),
                        (173, 155, 10), (246, 154, 11), (264, 142, 8), (279, 146, 8)):
        for _ in range(count):
            pt_x, pt_y = x + rng.randrange(-6, 7), y + rng.randrange(-4, 5)
            draw.line((pt_x, pt_y, pt_x - 1, pt_y + 3), fill=colors["grass"][3])
            flower = colors["flower"][rng.randrange(4)]
            draw.point((pt_x, pt_y), fill=flower)
            if rng.randrange(3) == 0:
                draw.point((pt_x + 1, pt_y), fill=flower)

    # Signature silhouette: a bench for two at the shared overlook.
    bx, by = 222, 130
    draw.line((bx, by + 9, bx + 20, by + 7), fill=colors["grass"][0], width=2)
    draw.line((bx + 2, by + 2, bx + 1, by + 8), fill=colors["wood"][0], width=2)
    draw.line((bx + 16, by + 1, bx + 17, by + 7), fill=colors["wood"][0], width=2)
    draw.line((bx + 3, by - 5, bx + 3, by + 2), fill=colors["wood"][0], width=2)
    draw.line((bx + 17, by - 6, bx + 17, by + 1), fill=colors["wood"][0], width=2)
    draw.line((bx + 1, by - 5, bx + 17, by - 7), fill=colors["wood"][2], width=2)
    draw.line((bx + 2, by - 5, bx + 17, by - 7), fill=colors["wood"][3])
    draw.line((bx + 1, by - 2, bx + 17, by - 4), fill=colors["wood"][2], width=2)
    draw.polygon([(bx + 1, by), (bx + 17, by - 2), (bx + 19, by), (bx + 1, by + 3)],
                 fill=colors["wood"][3])
    draw.line((bx + 1, by + 3, bx + 19, by), fill=colors["wood"][1], width=2)
    lantern(draw, 209, 137, 12, colors)
    lantern(draw, 249, 124, 9, colors)
    lantern(draw, 278, 128, 7, colors)

    # Foreground spruce clusters frame the viewer's approach.
    for x, y, size in ((7, 139, 52), (23, 132, 36), (35, 136, 28), (3, 150, 39),
                       (288, 131, 54), (299, 137, 43), (281, 122, 32)):
        pines(draw, x, y, size, colors["pine"], rng, highlighted=True)
    for x, y in ((16, 139), (33, 149), (70, 152), (198, 138), (269, 134), (283, 141)):
        if night:
            glow = mix(image.getpixel((x, y)), colors["lamp"][2], 0.87)
            draw.point((x, y), fill=glow)
    return image


def rgb565(color):
    r, g, b = color
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def emit(images):
    lines = [
        "/* Generated by tools/gen_almanac_art.py. Edit the generator. */",
        "#define PX1(color) color, color",
    ]
    # These macros compact runs in the C source, keeping the compiled bytes raw.
    limit = WIDTH.bit_length()
    for power in range(1, limit):
        run, half = 1 << power, 1 << (power - 1)
        lines.append(f"#define PX{run}(color) PX{half}(color), PX{half}(color)")
    lines.append("")
    for phase, image in images:
        # Horizontally duplicate every source pixel, then reuse
        # the scanline macro twice to duplicate vertically.
        names = []
        for y in range(HEIGHT):
            name = f"ALMANAC_{phase.upper()}_{y:03d}"
            names.append(name)
            lines.append(f"#define {name} \\")
            entries = []
            pixels = (rgb565(image.getpixel((x, y))) for x in range(WIDTH))
            for color, group in groupby(pixels):
                count = sum(1 for _ in group)
                for power in reversed(range(count.bit_length())):
                    run = 1 << power
                    if count & run:
                        entries.append(f"PX{run}(0x{color:04x})")
            for x in range(0, len(entries), 12):
                suffix = ", \\" if x + 12 < len(entries) else ""
                lines.append("    " + ", ".join(entries[x:x + 12]) + suffix)
        lines.extend(("", f"_Alignas(LV_DRAW_BUF_ALIGN) static const uint16_t s_{phase}_pixels[] = {{"))
        lines.extend(f"    {name}, {name}," for name in names)
        lines.extend(("};", ""))
        lines.extend(f"#undef {name}" for name in names)
        lines.append("")
    lines.extend(f"#undef PX{1 << power}" for power in range(limit))
    lines.append("")
    return "\n".join(lines)


def save_preview(image, destination):
    # Preview the same color precision and nearest-neighbor scale as the asset.
    canvas = Image.new("RGB", image.size)
    for y in range(HEIGHT):
        for x in range(WIDTH):
            value = rgb565(image.getpixel((x, y)))
            r, g, b = value >> 11, (value >> 5) & 63, value & 31
            canvas.putpixel((x, y), ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
    canvas.resize((WIDTH * 2, HEIGHT * 2), Image.Resampling.NEAREST).save(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify the checked-in asset matches")
    parser.add_argument("--preview", type=Path, help="export RGB565-accurate PNGs to this directory")
    args = parser.parse_args()

    images = [(phase, paint(phase)) for phase in PALETTES]
    output = emit(images)
    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding="ascii") != output:
            parser.exit(1, f"{OUTPUT.relative_to(ROOT)} is out of date. Regenerate it.\n")
    else:
        OUTPUT.write_text(output, encoding="ascii", newline="\n")
    if args.preview:
        args.preview.mkdir(parents=True, exist_ok=True)
        for phase, image in images:
            save_preview(image, args.preview / f"almanac-{phase}.png")
    print(f"{len(images)} × {WIDTH * 2}×{HEIGHT * 2} RGB565, "
          f"{len(images) * WIDTH * HEIGHT * 8:,} bytes of pixels")


if __name__ == "__main__":
    main()
