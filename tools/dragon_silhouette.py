"""Build the courtyard dragon silhouette frames from the generated wing beat.

The animation service returns four frames on a flat backdrop. They are keyed
out, normalised to one body height and one baseline (a wing-up frame is taller
than a wing-down one, and scaling by width would make the body pulse), then
flattened to a single translucent value: this dragon is distant scenery above
the fence, not a sprite competing with the couple.

Colour comes from the tint applied at runtime, so the frames carry shape only.
"""
import glob
import os

from PIL import Image, ImageDraw

SHEET = sorted(glob.glob(r'build\courtyard-gen\dragon-anim-side\*\result_output_transparent_output_urls_png.png'))[-1]
OUT_DIR = r'build\courtyard-gen\silhouette-frames'
BODY_H = 104
CANVAS = (168, 132)
ALPHA = 168
TOLERANCE = 26


def key_backdrop(frame):
    frame = frame.convert('RGBA')
    backdrop = frame.getpixel((0, 0))
    pixels = frame.load()
    mask = Image.new('L', frame.size, 255)
    draw = ImageDraw.Draw(mask)
    for y in range(frame.height):
        for x in range(frame.width):
            r, g, b, _ = pixels[x, y]
            if (abs(r - backdrop[0]) <= TOLERANCE and abs(g - backdrop[1]) <= TOLERANCE and
                    abs(b - backdrop[2]) <= TOLERANCE):
                draw.point((x, y), fill=0)
    frame.putalpha(mask)
    return frame


def normalise(frame):
    frame = key_backdrop(frame)
    alpha = frame.getchannel('A')
    bbox = alpha.getbbox()
    if bbox is None:
        raise SystemExit('frame keyed away completely')
    frame = frame.crop(bbox)
    scale = BODY_H / frame.height
    width = max(1, round(frame.width * scale))
    alpha = frame.getchannel('A').resize((width, BODY_H), Image.LANCZOS)
    alpha = alpha.point(lambda v: min(ALPHA, v))
    canvas = Image.new('L', CANVAS, 0)
    canvas.paste(alpha, ((CANVAS[0] - width) // 2, CANVAS[1] - 10 - BODY_H))
    return canvas


def main():
    sheet = Image.open(SHEET).convert('RGBA')
    cell_w, cell_h = sheet.width // 2, sheet.height // 2
    frames = []
    for index in range(4):
        row, col = divmod(index, 2)
        cell = sheet.crop((col * cell_w, row * cell_h, (col + 1) * cell_w, (row + 1) * cell_h))
        frames.append(normalise(cell))

    os.makedirs(OUT_DIR, exist_ok=True)
    strip = Image.new('L', (CANVAS[0] * len(frames), CANVAS[1]), 0)
    for i, frame in enumerate(frames):
        strip.paste(frame, (i * CANVAS[0], 0))
        frame.save(os.path.join(OUT_DIR, f'dragon-{i}.png'))
    strip.save(os.path.join(OUT_DIR, 'dragon-strip.png'))
    print(f'{len(frames)} frames of {CANVAS[0]}x{CANVAS[1]} -> {OUT_DIR}')


if __name__ == '__main__':
    main()
