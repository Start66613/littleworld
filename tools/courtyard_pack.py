"""Rebuild the courtyard actor pack with a distant silhouette dragon.

The old dragon was one 308x144 sprite that crossed the whole scene in 6.7 s.
That reads as an event rather than as scenery, and it is too big to sit in the
sky gap above the fence. The new clip is six smaller frames of the same dragon,
flattened to a single plum colour and baked to about 55% alpha, so it can glide
slowly along the far sky and stay in the background where it belongs.

Pack format (see find_clip in lw_v51_courtyard.c):
  0  "LWFA0001"
  8  u16 version = 1
 10  u16 records
 12  u32 total size
 16  record[records], 32 bytes each:
       key[12], u16 frames, u16 w, u16 h, u16 anchor_x, u16 anchor_y,
       u16 reserved, u16 frame_ms, u16 reserved2, u32 offset
     pixel payload: frames of w*h RGB565 then w*h A8, all frames back to back.

The silhouettes are written as A8 alpha so LVGL blends them in its fast path -
no recolor, no scaling, no per-frame style changes.
"""
import glob
import os
import struct

from PIL import Image

PACK = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard.lwfa'
OUT_PACK = PACK
FRAME_DIR = r'build\courtyard-gen\silhouette-frames'
SILHOUETTE = (52, 38, 58)      # plum, close to the sky's shadow tone
ALPHA = 168                    # ~55%: present, but clearly far away
FRAME_MS = 220


def rgb565(r, g, b):
    value = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    return struct.pack('<H', value)


def frames_from_sheet():
    """The normalised silhouettes: keyed, scaled to one body height, one baseline."""
    paths = sorted(glob.glob(os.path.join(FRAME_DIR, 'dragon-[0-9].png')))
    if not paths:
        raise SystemExit('run tools/dragon_silhouette.py first')
    frames = [Image.open(path).convert('L') for path in paths]
    width, height = frames[0].size
    for frame in frames:
        if frame.size != (width, height):
            raise SystemExit('silhouette frames disagree on size')
    return frames, width, height


def encode(clip_frames, w, h):
    out = bytearray()
    colour = rgb565(*SILHOUETTE)
    for alpha in clip_frames:
        out += colour * (w * h)
        out += alpha.tobytes()
    return bytes(out)


def main():
    pack = open(PACK, 'rb').read()
    version, records = struct.unpack_from('<HH', pack, 8)
    assert pack[:8] == b'LWFA0001' and version == 1, 'unexpected pack header'
    total_size = struct.unpack_from('<I', pack, 12)[0]
    assert total_size == len(pack), 'pack size mismatch'

    entries = []
    for i in range(records):
        o = 16 + i * 32
        key = pack[o:o + 12].split(b'\x00')[0].decode()
        frames, w, h, ax, ay = struct.unpack_from('<HHHHH', pack, o + 12)
        frame_ms = struct.unpack_from('<H', pack, o + 24)[0]
        offset = struct.unpack_from('<I', pack, o + 28)[0]
        size = w * h * 3 * frames
        entries.append({'key': key, 'frames': frames, 'w': w, 'h': h, 'ax': ax, 'ay': ay,
                        'ms': frame_ms, 'data': pack[offset:offset + size]})

    frames, w, h = frames_from_sheet()

    for entry in entries:
        if entry['key'] != 'dragon':
            continue
        entry.update({'frames': len(frames), 'w': w, 'h': h, 'ax': w // 2, 'ay': h // 2,
                      'ms': FRAME_MS, 'data': encode(frames, w, h)})

    table = 16 + len(entries) * 32
    offset = table
    records_bytes = bytearray()
    payload = bytearray()
    for entry in entries:
        key = entry['key'].encode()[:12].ljust(12, b'\x00')
        records_bytes += key
        records_bytes += struct.pack('<HHHHHHHHI', entry['frames'], entry['w'], entry['h'],
                                     entry['ax'], entry['ay'], 0, entry['ms'], 0, offset)
        payload += entry['data']
        offset += len(entry['data'])

    size = table + len(payload)
    header = b'LWFA0001' + struct.pack('<HHI', 1, len(entries), size)
    out = header + bytes(records_bytes) + bytes(payload)
    assert len(out) == size
    open(OUT_PACK, 'wb').write(out)
    print(f'dragon now {len(frames)} frames of {w}x{h}, pack {len(pack):,} -> {size:,} bytes')


if __name__ == '__main__':
    main()
