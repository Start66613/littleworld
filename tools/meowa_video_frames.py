"""Pull the channel's videos down and keep a contact sheet per video.

There is no transcript to read, so the next best thing is the footage itself: one
frame every ten seconds, tiled into a sheet, which is enough to read the menus,
the parameter panels and the price labels that the tutorials point at.
"""
import json
import os
import subprocess
import urllib.request

from PIL import Image

UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
FFMPEG = r'C:\Users\ASUS\.codex\skills\video-use\bin\ffmpeg.exe'
ROOT = r'build\meowa-videos'
VIDEOS = os.path.join(ROOT, 'videos.json')


def fetch(url, path):
    request = urllib.request.Request(url, headers={'User-Agent': UA, 'Referer': 'https://www.bilibili.com/'})
    with urllib.request.urlopen(request, timeout=60) as response, open(path, 'wb') as handle:
        handle.write(response.read())


def api(url):
    request = urllib.request.Request(url, headers={'User-Agent': UA, 'Referer': 'https://www.bilibili.com/'})
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.loads(response.read().decode('utf-8'))


def sheet(frames, out, cols=3):
    if not frames:
        return False
    tiles = [Image.open(path).convert('RGB').resize((640, 360)) for path in frames]
    rows = (len(tiles) + cols - 1) // cols
    canvas = Image.new('RGB', (640 * cols, 360 * rows), (20, 20, 24))
    for index, tile in enumerate(tiles):
        canvas.paste(tile, ((index % cols) * 640, (index // cols) * 360))
    canvas.save(out, quality=90)
    return True


def main():
    videos = json.load(open(VIDEOS, encoding='utf-8'))
    wanted = [v for v in videos if v.get('title', '').startswith('【Meowa')]
    print(f'{len(wanted)} meowa videos')
    for index, video in enumerate(wanted, 1):
        bvid = video['bvid']
        folder = os.path.join(ROOT, bvid)
        os.makedirs(folder, exist_ok=True)
        movie = os.path.join(folder, 'video.mp4')
        contact = os.path.join(folder, 'sheet.jpg')
        if os.path.isfile(contact):
            continue
        try:
            view = api(f'https://api.bilibili.com/x/web-interface/view?bvid={bvid}')['data']
            cid = view['pages'][0]['cid']
            play = api(f'https://api.bilibili.com/x/player/playurl?avid={view["aid"]}&cid={cid}'
                       '&qn=16&fnval=0&fourk=0')['data']
            fetch(play['durl'][0]['url'], movie)
            subprocess.run([FFMPEG, '-loglevel', 'error', '-y', '-i', movie,
                            '-vf', 'fps=1/10', os.path.join(folder, 'f%03d.jpg')],
                           check=True, timeout=600)
            frames = sorted(os.path.join(folder, name) for name in os.listdir(folder)
                            if name.startswith('f') and name.endswith('.jpg'))
            ok = sheet(frames[:9], contact)
            os.remove(movie)
            print(f'{index:2d}/{len(wanted)} {bvid} {len(frames)} frames {"ok" if ok else "empty"} '
                  f'{video["title"][:34]}')
        except Exception as error:  # noqa: BLE001 - network and codecs both fail
            print(f'{index:2d}/{len(wanted)} {bvid} FAILED {error}')


if __name__ == '__main__':
    main()
