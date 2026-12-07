"""Prepare the generated dragon for the animation call.

The animation engine takes the source canvas as the animation canvas, so the
dragon is trimmed, scaled down to a sprite-sized body and re-centred on a
slightly larger transparent canvas: the extra room is what the wings need to
beat without being clipped.
"""
import glob
import sys

from PIL import Image

SRC = glob.glob(r'build\courtyard-gen\dragon-still\*\result_images_0_url.png')[0]
OUT = r'build\courtyard-gen\dragon-prepared.png'

BODY_W = 116       # final on-canvas width of the creature
CANVAS = (168, 140)
PAD_TOP, PAD_BOTTOM, PAD_X = 14, 10, 8

image = Image.open(SRC).convert('RGBA')
bbox = image.getbbox()
print('source bbox', bbox)
body = image.crop(bbox)

scale = BODY_W / body.width
body = body.resize((BODY_W, max(1, round(body.height * scale))), Image.LANCZOS)
print('body', body.size)

canvas = Image.new('RGBA', CANVAS, (0, 0, 0, 0))
x = (CANVAS[0] - body.width) // 2
y = max(PAD_TOP, (CANVAS[1] - body.height) // 2)
if y + body.height > CANVAS[1] - PAD_BOTTOM:
    y = CANVAS[1] - PAD_BOTTOM - body.height
canvas.paste(body, (max(PAD_X, x), max(PAD_TOP, y)), body)
canvas.save(OUT)
print('wrote', OUT, canvas.size)
