"""Convert Meowa's CC0 library SFX to the device format the card uses.

The card plays 22050 Hz mono 16-bit PCM (see weather/rain.wav), so every clip is
resampled and downmixed here rather than on the ESP32. Ambient beds are cut to
three seconds; one-shots keep their natural tail.
"""
import os
import subprocess
import wave

FFMPEG = r'C:\Users\ASUS\.codex\skills\video-use\bin\ffmpeg.exe'
SOURCE = r'build\sfx'
CARD = r'build\v52-card\littleworld'
DIST = r'dist\littleworld-v52-weather\littleworld'

# (source id, output folder, output name, seconds or None to keep)
JOBS = [
    ('pf_windLoop', 'weather', 'wind', 3.0),
    ('pf_rainLoop', 'weather', 'rain', 3.0),
    ('pf_thunderCrack', 'weather', 'thunder', 3.0),
    ('pf_birdChirp', 'weather', 'birds', None),
    ('pf_doorOpen', 'sfx', 'door-open', None),
    ('pf_doorClose', 'sfx', 'door-close', None),
    ('pf_stepWater', 'sfx', 'step-water', None),
    ('pf_splash', 'sfx', 'splash', None),
    ('pf_waterDrop', 'sfx', 'water-drop', None),
    ('pf_rainDrop', 'sfx', 'rain-drop', None),
    ('pf_click', 'sfx', 'click', None),
    ('pf_notify', 'sfx', 'notify', None),
    ('pf_dogBark', 'sfx', 'dog-bark', None),
    ('pf_catMeow', 'sfx', 'cat-meow', None),
    ('pf_magicMissile', 'sfx', 'slime-hop', None),
]


def convert(source_path, target_path, seconds):
    args = [FFMPEG, '-y', '-loglevel', 'error', '-i', source_path]
    if seconds is not None:
        args += ['-t', f'{seconds:.3f}']
    args += ['-ac', '1', '-ar', '22050', '-c:a', 'pcm_s16le', target_path]
    subprocess.run(args, check=True)


def main():
    rows = []
    for sfx_id, folder, name, seconds in JOBS:
        source_path = os.path.join(SOURCE, sfx_id + '.wav')
        if not os.path.exists(source_path):
            print('missing', source_path)
            continue
        target_name = name + '.wav'
        for root in (CARD, DIST):
            target_dir = os.path.join(root, folder)
            os.makedirs(target_dir, exist_ok=True)
            target_path = os.path.join(target_dir, target_name)
            convert(source_path, target_path, seconds)
        written = os.path.join(CARD, folder, target_name)
        with wave.open(written) as w:
            length = w.getnframes() / w.getframerate()
        rows.append((folder + '/' + target_name, os.path.getsize(written), round(length, 2)))
    total = sum(row[1] for row in rows)
    for name, size, length in rows:
        print(f'{name:24s} {size:7d} B {length:5.2f} s')
    print(f'{len(rows)} clips, {total} bytes, 0 credits (CC0 offline library)')


if __name__ == '__main__':
    main()
