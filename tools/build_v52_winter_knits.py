#!/usr/bin/env python3
"""Convert the LittleWorld paired knitwear donor into a bounded LWW1 clip.

The production input is the 254:226 seated-pose guide with the flat cyan matte.
The matte/geometry rules here are specific to the approved seated stock, not a
general portrait or image editor. The published TF add-on contains the result.
"""
# SPDX-License-Identifier: MIT
import argparse
import struct
from pathlib import Path

import numpy as np
from PIL import Image

DONOR_SIZE = (254, 226)
POSE_BOX = (12, 0, 244, 226)
WIDTH, HEIGHT = 232, 232
SCENE_X, SCENE_Y = 400, 144
MATTE = np.array([108, 164, 189], dtype=np.int32)
EYE_PATCHES = ((35, 51), (132, 51))
EYE_WIDTH, EYE_HEIGHT = 60, 28


def render(source):
    donor = (source if isinstance(source, Image.Image) else Image.open(source))
    donor = donor.convert("RGB").resize(DONOR_SIZE, Image.Resampling.NEAREST)
    pixels = np.asarray(donor.crop(POSE_BOX), dtype=np.int32)
    # The matte is a unique cool cyan; no cool cyan is used in the outfit.
    matte = ((np.abs(pixels - MATTE).max(axis=2) < 46) &
             (pixels[:, :, 2] - pixels[:, :, 0] > 43) &
             (pixels[:, :, 1] - pixels[:, :, 0] > 30))
    rgba = np.zeros((HEIGHT, WIDTH, 4), dtype=np.uint8)
    rgba[3:229, :, :3] = pixels
    rgba[3:229, :, 3] = np.where(matte, 0, 255)
    if not (0.3 < np.count_nonzero(rgba[:, :, 3]) / (WIDTH * HEIGHT) < 0.8):
        raise ValueError("unexpected foreground mask; inspect the render before packing")
    rgba[rgba[:, :, 3] == 0] = 0
    return rgba


def frames(rgba, inhale=None):
    y, x = np.indices((HEIGHT, WIDTH))
    # Quiet shoulder/chest rise. Neck, hands in laps and feet stay rooted;
    # the two torsos are intentionally a frame apart.
    centers = [(68, 112), (167, 113)]
    for a, b in ((0, 0), (2, 0), (0, 2)):
        dy = np.zeros_like(y)
        for (cx, cy), amplitude in zip(centers, (a, b)):
            lens = np.clip(1.17 - ((x - cx) / 52)**2 - ((y - cy + 4) / 45)**2, 0, 1)
            actor = (x < 110) if cx < 110 else (x >= 110)
            dy = np.maximum(dy, np.where(actor & (y < 85), amplitude // 2,
                                          np.rint(lens * amplitude).astype(int)))
        result = rgba[np.minimum(y + dy, HEIGHT - 1), x].copy()
        if inhale is not None:
            # The generated fabric folds can contribute a little texture; only
            # in the sweater interior, outside hair, hands and the silhouette.
            for (cx, cy), amplitude in zip(centers, (a, b)):
                soft = np.clip(1.0 - ((x-cx) / 26)**2 - ((y-cy) / 22)**2, 0, 1)
                mix = (soft * (0.30 if amplitude else 0) *
                       (inhale[:, :, 3] == 255) * (result[:, :, 3] == 255))[:, :, None]
                result[:, :, :3] = np.rint(result[:, :, :3] * (1-mix) +
                                            inhale[:, :, :3] * mix).astype(np.uint8)
        yield result


def packed(frame):
    c = frame[:, :, :3].astype(np.uint16)
    rgb = ((c[:, :, 0] >> 3) << 11) | ((c[:, :, 1] >> 2) << 5) | (c[:, :, 2] >> 3)
    return rgb.astype("<u2").tobytes() + frame[:, :, 3].tobytes()


def eye_patch(base, donor, role):
    # The GPT frames are registered to one seated pose; copy the eyelid
    # pixels only. Preserve the open frame's hair, expression and silhouette.
    x0, y0 = EYE_PATCHES[role]
    box = np.s_[y0:y0 + EYE_HEIGHT, x0:x0 + EYE_WIDTH]
    y, x = np.indices((EYE_HEIGHT, EYE_WIDTH))
    x, y = x+x0, y+y0
    centers = (((49, 63), (81, 60)), ((146, 65), (180, 61)))
    coverage = np.zeros(x.shape, dtype=float)
    for cx, cy in centers[role]:
        oval = ((x-cx)/12.5)**2 + ((y-cy)/12.8)**2
        coverage = np.maximum(coverage, np.clip((1.13 - oval) / 0.27, 0, 1))
    under = base[box]
    value = donor[box].copy()
    coverage *= (value[:, :, 3] == 255) & (under[:, :, 3] == 255)
    value[:, :, 3] = np.rint(coverage*255).astype(np.uint8)
    value[value[:, :, 3] == 0] = 0
    return value


def blink_sidecar(base, half, closed):
    header = struct.pack("<4s2H", b"LWB1", WIDTH, HEIGHT)
    for x, y in EYE_PATCHES:
        header += struct.pack("<4H", x, y, EYE_WIDTH, EYE_HEIGHT)
    return header + b"".join(packed(eye_patch(base, frame, role))
                            for role in range(2) for frame in (half, closed))


def authored_frames(sheets):
    """Slice two exactly registered GPT sheets. Do not synthesize in-betweens."""
    for path in sheets:
        guide = Image.open(path).convert("RGB")
        if not 1.08 < guide.width / guide.height < 1.16:
            raise ValueError("expected the matching 2x2 animation sheet")
        guide = guide.resize((1040, 928), Image.Resampling.NEAREST)
        for y in (5, 469):
            for x in (5, 525):
                yield render(guide.crop((x, y, x+510, y+454)))


def meowa_frames(path):
    """Load the verified cutout of Meowa's reskin, at the original timing."""
    clip = Image.open(path)
    if clip.size != (224, 240) or getattr(clip, "n_frames", 0) != 16:
        raise ValueError("expected 224×240 with sixteen Meowa frames")
    for i in range(16):
        clip.seek(i)
        clip.load()
        if clip.info.get("duration") != 125:
            raise ValueError("expected the original 125 ms frame timing")
        frame = np.asarray(clip.convert("RGBA")).copy()
        occupancy = np.count_nonzero(frame[:, :, 3]) / (224*240)
        if not 0.30 < occupancy < 0.75:
            raise ValueError("Meowa clip needs a verified transparent background")
        frame[frame[:, :, 3] == 0] = 0
        yield frame


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("clip", type=Path)
    p.add_argument("--preview", type=Path)
    p.add_argument("--inhale", type=Path)
    p.add_argument("--half", type=Path)
    p.add_argument("--closed", type=Path)
    p.add_argument("--blink-out", type=Path)
    p.add_argument("--sheets", nargs=2, type=Path, help="use two complete GPT 2x2 sheets, in playback order")
    p.add_argument("--meowa", type=Path, help="pack a cleaned original-size 16-frame Meowa reskin")
    p.add_argument("--drop-meowa-frame", type=int, metavar="ONE_BASED", help="exclude one reviewed bad Meowa frame")
    args = p.parse_args()
    if any((args.half, args.closed, args.blink_out)) and not all((args.half, args.closed, args.blink_out)):
        p.error("--half, --closed and --blink-out must be supplied together")
    base = render(args.source)
    if args.sheets and any((args.inhale, args.half, args.closed, args.blink_out)):
        p.error("--sheets uses only individually drawn complete frames")
    if args.meowa:
        if any((args.sheets, args.inhale, args.half, args.closed, args.blink_out)):
            p.error("--meowa uses only the supplier's sixteen frames")
        sprites = list(meowa_frames(args.meowa))
        if args.drop_meowa_frame is not None:
            if not 1 <= args.drop_meowa_frame <= len(sprites):
                p.error("--drop-meowa-frame must be in 1..16")
            del sprites[args.drop_meowa_frame - 1]
        # Crop comes from (48,40) in the original seated pack's 320×320 canvas.
        args.clip.write_bytes(struct.pack("<4s6H", b"LW16", 224, 240, 404, 134, len(sprites), 0)
                              + b"".join(map(packed, sprites)))
        return
    if args.drop_meowa_frame is not None:
        p.error("--drop-meowa-frame is only for --meowa")
    rendered = (list(authored_frames(args.sheets)) if args.sheets else
                list(frames(base, render(args.inhale) if args.inhale else None)))
    magic = b"LWW8" if args.sheets else b"LWW1"
    args.clip.write_bytes(struct.pack("<4s6H", magic, WIDTH, HEIGHT, SCENE_X, SCENE_Y, len(rendered), 0)
                          + b"".join(map(packed, rendered)))
    if args.preview:
        Image.fromarray(rendered[0], mode="RGBA").save(args.preview)
    if args.blink_out:
        args.blink_out.write_bytes(blink_sidecar(base, render(args.half), render(args.closed)))


if __name__ == "__main__":
    main()
