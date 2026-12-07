"""Collect Codex's courtyard builds into the repo, small enough to push.

The build folders hold raw BMP screenshots (86 of them, 151 MB) that no one will
clone 150 MB for, so they are re-encoded as JPEG for review. The firmware images
and the card bundles are copied as they are: those are the things that have to be
byte exact.
"""
import glob
import io
import os
import shutil

from PIL import Image

BUILDS = [
    ('build\\v51-motion-20261206', 'releases\\v51-motion-20261206', True),
    ('build\\v51-courtyard-repair-20261206', 'releases\\v51-courtyard-repair-20261206', False),
    ('build\\v51-courtyard-20261206', 'releases\\v51-courtyard-20261206', False),
]

COPY = ['little_world.bin', 'courtyard-tf-assets.zip', 'courtyard-pets-preview.webp',
        'courtyard-dragon-preview.webp', 'inspect-pets.png', 'inspect-dragon.png',
        'inspect-slime-compact.png', 'courtyard-pristine.c', 'build-wifi.log']


def main():
    total = 0
    for source, target, whole in BUILDS:
        if not os.path.isdir(source):
            print(f'missing {source}')
            continue
        os.makedirs(target, exist_ok=True)
        for name in COPY:
            path = os.path.join(source, name)
            if os.path.isfile(path):
                shutil.copy2(path, os.path.join(target, name))
                total += os.path.getsize(path)
        shots = os.path.join(target, 'screenshots')
        os.makedirs(shots, exist_ok=True)
        keep = 60 if whole else 12
        for bmp in sorted(glob.glob(os.path.join(source, 'acceptance', '*.bmp')))[:keep]:
            image = Image.open(bmp).convert('RGB')
            out = os.path.join(shots, os.path.splitext(os.path.basename(bmp))[0] + '.jpg')
            image.save(out, quality=88, optimize=True)
            total += os.path.getsize(out)
        for png in sorted(glob.glob(os.path.join(source, 'acceptance', '*.png'))):
            shutil.copy2(png, os.path.join(shots, os.path.basename(png)))
            total += os.path.getsize(png)
        print(f'{target}: {len(os.listdir(shots))} screenshots')
    print(f'total {total / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
