#!/usr/bin/env python3
"""Turn a Meowa `anim v2 --local-region` result into a fixed-anchor LVGL clip.

Local tool: no Meowa call, no credits. It only converts media already on disk.

What it does, in order:

1.  Read an animated WebP. Pillow does not expose per-frame durations for these
    files, so the durations come from the raw WebP ANMF chunks.
2.  Optionally subsample to a target frame count, keeping the total duration by
    merging the durations of the frames each kept frame stands for.
3.  Take ONE clip-wide rectangle: the union of the pixels that actually change,
    measured against the first frame. It is never recomputed per frame, so the
    anchor cannot drift.
4.  Optionally punch transparent holes where another animated object already
    lives, so this clip cannot cover it.
5.  Feather the alpha at the crop border and around the holes.
6.  Write RGB565 + A8 planes and an LWFA0001-compatible record, then read the
    pack back and re-check every constraint the firmware enforces.

Usage:
  ambient_clip_pack.py clip.webp --origin 240,0 --key vine.day \
      --out ./out --frames 16 --hole 180,145,292,176 --hole 296,150,336,176
"""
import argparse
import json
import pathlib
import struct
import sys

import numpy as np
from PIL import Image, ImageSequence

MAX_CLIP_W, MAX_CLIP_H = 512, 384
MAX_FRAMES = 32
MIN_FRAME_MS, MAX_FRAME_MS = 20, 2000
MAX_FRAME_BYTES = 1_250_000


def anmf_durations(path):
    """Per-frame durations in ms, read from the raw WebP ANMF chunks."""
    blob = pathlib.Path(path).read_bytes()
    if blob[:4] != b"RIFF" or blob[8:12] != b"WEBP":
        raise SystemExit(f"{path}: not a WebP file")
    out, i = [], 12
    while i + 8 <= len(blob):
        fourcc = blob[i:i + 4]
        size = struct.unpack_from("<I", blob, i + 4)[0]
        if fourcc == b"ANMF" and size >= 16:
            payload = blob[i + 8:i + 8 + size]
            out.append(payload[12] | (payload[13] << 8) | (payload[14] << 16))
        i += 8 + size + (size & 1)
    return out


def read_animation(path):
    image = Image.open(path)
    frames = [f.convert("RGBA").copy() for f in ImageSequence.Iterator(image)]
    if not frames:
        raise SystemExit(f"{path}: no frames decoded")
    size = frames[0].size
    for i, f in enumerate(frames):
        if f.size != size:
            raise SystemExit(f"{path}: frame {i} is {f.size}, expected {size}")
    durations = anmf_durations(path)
    if len(durations) != len(frames):
        raise SystemExit(f"{path}: {len(frames)} frames but {len(durations)} ANMF durations")
    return frames, durations, size


def subsample(frames, durations, target):
    """Keep `target` frames and merge the durations each one stands for."""
    n = len(frames)
    if target is None or target >= n:
        return frames, durations, list(range(n))
    keep, merged = [], []
    for k in range(target):
        start = k * n // target
        end = (k + 1) * n // target
        keep.append(start)
        merged.append(sum(durations[start:end]))
    return [frames[i] for i in keep], merged, keep


def to565(rgb):
    r = (rgb[..., 0].astype(np.uint16) >> 3) & 0x1F
    g = (rgb[..., 1].astype(np.uint16) >> 2) & 0x3F
    b = (rgb[..., 2].astype(np.uint16) >> 3) & 0x1F
    return ((r << 11) | (g << 5) | b).astype("<u2")


def feather_mask(h, w, holes, feather):
    """1.0 inside, 0.0 in the holes and outside, with a soft ramp."""
    mask = np.ones((h, w), dtype=np.float32)
    if feather > 0:
        edge_x = np.minimum(np.arange(w), np.arange(w)[::-1])
        edge_y = np.minimum(np.arange(h), np.arange(h)[::-1])
        ramp = np.minimum(np.minimum(edge_x[None, :], edge_y[:, None]), feather) / float(feather)
        mask *= ramp
    for x0, y0, x1, y1 in holes:
        hole = np.zeros((h, w), dtype=np.float32)
        hole[max(0, y0):min(h, y1), max(0, x0):min(w, x1)] = 1.0
        if feather > 0:
            # Soften the hole border by a box blur of the binary mask.
            pad = feather
            grown = np.zeros((h, w), dtype=np.float32)
            grown[max(0, y0 - pad):min(h, y1 + pad), max(0, x0 - pad):min(w, x1 + pad)] = 1.0
            acc = np.zeros((h, w), dtype=np.float32)
            count = 0
            for dy in range(-pad, pad + 1):
                for dx in range(-pad, pad + 1):
                    acc += np.roll(np.roll(grown, dy, axis=0), dx, axis=1)
                    count += 1
            hole = np.maximum(hole, acc / count)
        mask *= (1.0 - hole)
    return np.clip(mask, 0.0, 1.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("clip")
    ap.add_argument("--origin", required=True, help="scene x,y of the patch's top-left pixel")
    ap.add_argument("--key", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--frames", type=int, default=0, help="target frame count; 0 keeps every frame")
    ap.add_argument("--threshold", type=int, default=12)
    ap.add_argument("--hole", action="append", default=[],
                    help="x0,y0,x1,y1 in patch coordinates to keep transparent")
    ap.add_argument("--feather", type=int, default=6)
    ap.add_argument("--anchor", default="top-left", choices=("top-left", "bottom-center", "center"))
    ap.add_argument("--pad", type=int, default=0, help="extra pixels around the union box")
    ap.add_argument("--crop", default="",
                    help="x0,y0,x1,y1 in patch coordinates. Overrides the measured union box; "
                         "use it when a neighbouring animated object must not be covered")
    a = ap.parse_args()

    origin = tuple(int(v) for v in a.origin.split(","))
    holes = [tuple(int(v) for v in h.split(",")) for h in a.hole]

    # The LWFA record key field is 12 bytes and the firmware compares it with
    # strcmp, so a longer key would be silently truncated and the clip would
    # never be found at run time.
    if len(a.key.encode("ascii")) > 12:
        raise SystemExit(f"key {a.key!r} is {len(a.key)} characters; the LWFA record "
                         f"field holds at most 12")

    frames, durations, (pw, ph) = read_animation(a.clip)
    total_source_ms = sum(durations)
    frames, durations, kept = subsample(frames, durations, a.frames or None)
    n = len(frames)
    if n > MAX_FRAMES:
        raise SystemExit(f"{n} frames exceeds the {MAX_FRAMES}-frame clip limit")
    for i, ms in enumerate(durations):
        if not (MIN_FRAME_MS <= ms <= MAX_FRAME_MS):
            raise SystemExit(f"frame {i} duration {ms} ms is outside {MIN_FRAME_MS}..{MAX_FRAME_MS}")

    base = np.asarray(frames[0]).astype(np.int16)
    hole_mask = np.zeros((ph, pw), dtype=bool)
    for x0, y0, x1, y1 in holes:
        hole_mask[max(0, y0):min(ph, y1), max(0, x0):min(pw, x1)] = True

    union = None
    for i in range(1, n):
        diff = np.abs(np.asarray(frames[i]).astype(np.int16) - base).max(axis=-1) > a.threshold
        diff &= ~hole_mask
        ys, xs = np.nonzero(diff)
        if len(xs) == 0:
            continue
        box = (int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1)
        union = box if union is None else (min(union[0], box[0]), min(union[1], box[1]),
                                            max(union[2], box[2]), max(union[3], box[3]))
    if union is None and not a.crop:
        raise SystemExit("no frame differs from the first frame: nothing to animate")

    if a.crop:
        cx0, cy0, cx1, cy1 = [int(v) for v in a.crop.split(",")]
        ux0, uy0, ux1, uy1 = cx0, cy0, cx1, cy1
        measured_union = union
    else:
        ux0 = max(0, union[0] - a.pad); uy0 = max(0, union[1] - a.pad)
        ux1 = min(pw, union[2] + a.pad); uy1 = min(ph, union[3] + a.pad)
        measured_union = union
    if not (0 <= ux0 < ux1 <= pw and 0 <= uy0 < uy1 <= ph):
        raise SystemExit(f"crop {ux0},{uy0},{ux1},{uy1} is outside the {pw}x{ph} patch")
    cw, ch = ux1 - ux0, uy1 - uy0
    if cw > MAX_CLIP_W or ch > MAX_CLIP_H:
        raise SystemExit(f"clip {cw}x{ch} exceeds the {MAX_CLIP_W}x{MAX_CLIP_H} limit")
    if cw * ch & 1:
        raise SystemExit(f"clip {cw}x{ch} has an odd pixel count; find_clip rejects it")

    if a.anchor == "bottom-center":
        ax, ay = cw // 2, ch
    elif a.anchor == "center":
        ax, ay = cw // 2, ch // 2
    else:
        ax, ay = 0, 0

    local_holes = [(x0 - ux0, y0 - uy0, x1 - ux0, y1 - uy0) for x0, y0, x1, y1 in holes]
    mask = feather_mask(ch, cw, local_holes, a.feather)

    payload = bytearray()
    for f in frames:
        crop = np.asarray(f)[uy0:uy1, ux0:ux1]
        payload += to565(crop[..., :3]).tobytes()
        payload += (crop[..., 3].astype(np.float32) * mask).astype(np.uint8).tobytes()

    frame_bytes = cw * ch * 3
    if frame_bytes > MAX_FRAME_BYTES:
        raise SystemExit(f"frame is {frame_bytes} B, over the {MAX_FRAME_BYTES} B asset limit")

    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    table = 16 + 32
    header = b"LWFA0001" + struct.pack("<HHI", 1, 1, table + len(payload))
    record = a.key.encode()[:12].ljust(12, b"\x00") + struct.pack(
        "<HHHHHHHHI", n, cw, ch, ax, ay, 0, durations[0], 0, table)
    blob = header + record + bytes(payload)
    (out / f"{a.key}.lwfa").write_bytes(blob)

    # Read the pack back and re-check what the firmware checks.
    magic, version, count, length = struct.unpack_from("<8sHHI", blob, 0)
    _, rframes, rw, rh, rax, ray, _, rms, _, roff = struct.unpack_from("<12sHHHHHHHHI", blob, 16)
    problems = []
    if magic != b"LWFA0001" or version != 1 or length != len(blob): problems.append("header")
    if not (1 <= rframes <= MAX_FRAMES): problems.append("frames")
    if not (0 < rw <= MAX_CLIP_W and 0 < rh <= MAX_CLIP_H): problems.append("size")
    if not (rax <= rw and ray <= rh): problems.append("anchor")
    if rms < MIN_FRAME_MS: problems.append("frame_ms")
    if roff % 2 or roff < table: problems.append("offset")
    if rframes > 1 and (rw * rh) % 2: problems.append("alignment")
    if rw * rh * 3 * rframes > len(blob) - roff: problems.append("payload")
    if problems:
        raise SystemExit(f"pack readback failed: {problems}")

    manifest = {
        "key": a.key,
        "source_clip": str(a.clip),
        "source_canvas": [pw, ph],
        "scene_origin": list(origin),
        "scene_position": [origin[0] + ux0, origin[1] + uy0],
        "crop_box_in_patch": [ux0, uy0, ux1, uy1],
        "crop_is_explicit": bool(a.crop),
        "measured_union_change_box_in_patch": list(measured_union) if measured_union else None,
        "clip_size": [cw, ch],
        "frames": n,
        "kept_source_frames": kept,
        "source_frames": len(read_animation(a.clip)[0]),
        "frame_durations_ms": durations,
        "total_duration_ms": sum(durations),
        "source_total_duration_ms": total_source_ms,
        "anchor": [ax, ay],
        "anchor_mode": a.anchor,
        "holes_in_patch": [list(h) for h in holes],
        "feather_px": a.feather,
        "frame_bytes_rgb565a8": frame_bytes,
        "clip_bytes_rgb565a8": frame_bytes * n,
        "pack_file_bytes": len(blob),
        "threshold": a.threshold,
    }
    (out / f"{a.key}.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2))

    print(f"key={a.key} frames={n} clip={cw}x{ch} anchor=({ax},{ay}) "
          f"scene_pos=({origin[0]+ux0},{origin[1]+uy0})")
    print(f"durations={durations} total={sum(durations)} ms (source {total_source_ms} ms)")
    print(f"frame={frame_bytes} B  clip={frame_bytes*n} B  pack={len(blob)} B")
    print("pack readback: OK")


if __name__ == "__main__":
    main()
