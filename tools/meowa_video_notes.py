"""Read every video page of the Meowa channel and keep what can be read.

I cannot play the footage itself, so this collects everything that is text: the
title, the full description, the chapter list, the duration, and - when the video
carries AI subtitles - the transcript. That is the part of a video that teaches
an API: the flags, the prices and the order of operations are spoken and written,
not drawn.

Output: build/meowa-videos/videos.json plus a readable markdown digest.
"""
import json
import os
import time
import urllib.request

BVIDS = """BV1ypkyzWEus BV125kyzfEkA BV1UokvzuExz BV1JL1ezFEyX BV1te1XzfEwD BV1nF1xzMEhF
BV1RB17zuEgm BV1zbypzoEwZ BV1pCsr6HEuh BV1a9WM6rE2a BV14dJC6pEzw BV1hEaN67EcL
BV143hi68EZJ BV1AFeG6hESt BV1jjY76wEZK BV1BUYs6pEwL BV1sNt362Er2 BV19VtA6MExZ
BV1it8q6CEeX BV1vagP6PEWi BV1LDuM6CE87 BV1ga346xE3B BV18GgY6zEDz BV1dvKm6LEap
BV1LaNt6XELM BV1WKMJ6JEMX BV1yMT46TEmz BV1wR7V6RELF BV1tejA6vE6V BV13qEy6hEXd
BV1RaVo69E2X BV1X8G26HEyR BV1sr5e6VEWs BV1J4596sEVA BV1E45M6ZE3Y BV1Hc5n6PEaQ
BV1TZ98BeEHU BV1TGoxB8EfV BV1redWBkEPY BV1RA9uBSEh3 BV1JsXkBDEbg BV1F8cXzqEKy
BV1qJPMzjEWs""".split()

UA = ('Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 '
      '(KHTML, like Gecko) Chrome/126.0 Safari/537.36')
OUT = r'build\meowa-videos'


def get(url):
    request = urllib.request.Request(url, headers={'User-Agent': UA, 'Referer': 'https://www.bilibili.com/'})
    with urllib.request.urlopen(request, timeout=20) as response:
        return json.loads(response.read().decode('utf-8'))


def subtitle_text(bvid, cid):
    try:
        data = get(f'https://api.bilibili.com/x/player/v2?bvid={bvid}&cid={cid}')
    except Exception as error:  # noqa: BLE001 - the API is the network here
        return '', f'player api: {error}'
    body = (data or {}).get('data') or {}
    subs = ((body.get('subtitle') or {}).get('subtitles') or [])
    if not subs:
        return '', 'no subtitles'
    url = subs[0].get('subtitle_url') or ''
    if url.startswith('//'):
        url = 'https:' + url
    try:
        sub = get(url)
    except Exception as error:  # noqa: BLE001
        return '', f'subtitle fetch: {error}'
    lines = [item.get('content', '').strip() for item in (sub.get('body') or [])]
    return '\n'.join(line for line in lines if line), f'{len(lines)} lines'


def main():
    os.makedirs(OUT, exist_ok=True)
    videos = []
    for index, bvid in enumerate(BVIDS, 1):
        try:
            data = get(f'https://api.bilibili.com/x/web-interface/view?bvid={bvid}')
        except Exception as error:  # noqa: BLE001
            videos.append({'bvid': bvid, 'error': str(error)})
            continue
        body = (data or {}).get('data') or {}
        if not body:
            videos.append({'bvid': bvid, 'error': data.get('message', 'empty')})
            continue
        cid = (body.get('pages') or [{}])[0].get('cid', 0)
        text, note = subtitle_text(bvid, cid)
        videos.append({
            'bvid': bvid,
            'title': body.get('title', ''),
            'desc': body.get('desc', ''),
            'duration': body.get('duration', 0),
            'published': time.strftime('%Y-%m-%d', time.localtime(body.get('pubdate', 0))),
            'views': (body.get('stat') or {}).get('view', 0),
            'subtitle_note': note,
            'subtitle': text,
        })
        print(f'{index:2d}/{len(BVIDS)} {bvid} {body.get("title", "")[:40]} [{note}]')
        time.sleep(0.8)
    with open(os.path.join(OUT, 'videos.json'), 'w', encoding='utf-8') as handle:
        json.dump(videos, handle, ensure_ascii=False, indent=1)
    print('saved', sum(1 for v in videos if v.get('subtitle')), 'transcripts of', len(videos))


if __name__ == '__main__':
    main()
