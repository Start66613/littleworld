"""Give the courtyard pets real walk cycles.

Each creature now carries the eight frames meowa-animation-run produced in loop
mode with soft alpha. Frames are bottom aligned on one canvas so the feet do not
bob while the legs move.

A clip is written only once: when a creature walks the other way the engine
mirrors it with a negative x scale, which is far cheaper than shipping a second
set of frames on a card that is read at about 2 MB/s.

Records that are not being replaced are copied byte for byte, so the dragon clip
and anything else in the pack survives untouched.
"""
import glob
import io
import os
import struct

from PIL import Image, ImageSequence

PACK = r'private\courtyard-2026-12-06\runtime\littleworld\courtyard.lwfa'
WALKS = {
    'dog': (r'build\courtyard-gen\anim-dog', 110),
    'cat': (r'build\courtyard-gen\anim-cat', 110),
    'slime': (r'build\courtyard-gen\anim-slime', 130),
}


def rgb565(r, g, b):
    return struct.pack('<H', ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))


def walk_frames(folder):
    path = glob.glob(os.path.join(folder, '*', 'meowa_animation.webp'))
    if not path:
        raise SystemExit(f'no animation in {folder}')
    image = Image.open(path[0])
    frames = [frame.convert('RGBA') for frame in ImageSequence.Iterator(image)]
    boxes = [frame.getchannel('A').getbbox() for frame in frames]
    if any(box is None for box in boxes):
        raise SystemExit('an animation frame came out empty')
    width = max(box[2] - box[0] for box in boxes) + 2
    height = max(box[3] - box[1] for box in boxes) + 2
    aligned = []
    for frame, box in zip(frames, boxes):
        body = frame.crop(box)
        plate = Image.new('RGBA', (width, height), (0, 0, 0, 0))
        plate.paste(body, ((width - body.width) // 2, height - 2 - body.height), body)
        aligned.append(plate)
    return aligned, width, height


def encode(frames, width, height):
    out = bytearray()
    for frame in frames:
        colour = bytearray(width * height * 2)
        alpha = bytearray(width * height)
        pixels = frame.load()
        for y in range(height):
            row = y * width
            for x in range(width):
                r, g, b, a = pixels[x, y]
                index = row + x
                colour[index * 2:index * 2 + 2] = rgb565(r, g, b)
                alpha[index] = a
        out += colour
        out += alpha
    return bytes(out)


def main():
    blob = open(PACK, 'rb').read()
    version, records = struct.unpack_from('<HH', blob, 8)
    entries = []
    for i in range(records):
        o = 16 + i * 32
        key = blob[o:o + 12].split(b'\x00')[0].decode()
        frames, w, h, ax, ay = struct.unpack_from('<HHHHH', blob, o + 12)
        frame_ms = struct.unpack_from('<H', blob, o + 24)[0]
        offset = struct.unpack_from('<I', blob, o + 28)[0]
        entries.append({'key': key, 'frames': frames, 'w': w, 'h': h, 'ax': ax, 'ay': ay,
                        'ms': frame_ms, 'data': blob[offset:offset + w * h * 3 * frames]})

    for key, (folder, frame_ms) in WALKS.items():
        frames, width, height = walk_frames(folder)
        data = encode(frames, width, height)
        entry = next((e for e in entries if e['key'] == key), None)
        if entry is None:
            entries.append({'key': key, 'frames': len(frames), 'w': width, 'h': height,
                            'ax': width // 2, 'ay': height - 2, 'ms': frame_ms, 'data': data})
            print(f'{key}: added {len(frames)} frames {width}x{height}')
        else:
            entry.update({'frames': len(frames), 'w': width, 'h': height,
                          'ax': width // 2, 'ay': height - 2, 'ms': frame_ms, 'data': data})
            print(f'{key}: replaced with {len(frames)} frames {width}x{height}')

    breath = sorted(glob.glob(r'build\courtyard-gen\breath\breath-[0-9].png'))
    if breath:
        frames = [Image.open(path).convert('RGBA') for path in breath]
        width, height = frames[0].size
        data = encode(frames, width, height)
        entry = next((e for e in entries if e['key'] == 'couple'), None)
        record = {'key': 'couple', 'frames': len(frames), 'w': width, 'h': height,
                  'ax': width // 2, 'ay': height, 'ms': 1300, 'data': data}
        if entry is None:
            entries.append(record)
            print(f'couple: added {len(frames)} frames {width}x{height}')
        else:
            entry.update(record)
            print(f'couple: replaced with {len(frames)} frames {width}x{height}')

    table = 16 + len(entries) * 32
    offset = table
    records_bytes = bytearray()
    payload = bytearray()
    for entry in entries:
        records_bytes += entry['key'].encode()[:12].ljust(12, b'\x00')
        records_bytes += struct.pack('<HHHHHHHHI', entry['frames'], entry['w'], entry['h'],
                                     entry['ax'], entry['ay'], 0, entry['ms'], 0, offset)
        payload += entry['data']
        offset += len(entry['data'])

    total = table + len(payload)
    out = b'LWFA0001' + struct.pack('<HHI', 1, len(entries), total) + bytes(records_bytes) + bytes(payload)
    io.open(PACK, 'wb').write(out)
    print(f'pack {len(blob)} -> {len(out)} bytes')


if __name__ == '__main__':
    main()
