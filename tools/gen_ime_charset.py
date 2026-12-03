"""Write the characters the Chinese input method may produce.

One file decides both the 22 px font subset and the pinyin dictionary, so a
candidate can never be a character the font cannot draw.

Selection matters: taking the first N characters of GB2312 would walk the
alphabet and then stop, leaving everything past "l" untypeable. Instead the
characters are picked round-robin across every pinyin syllable, so each of the
~400 syllables can produce at least a few candidates.

Source: GB2312 level 1 (the 3,755 characters a Chinese keyboard must cover)
crossed with mozillazg/pinyin-data for the syllables.

Run: python tools/gen_ime_charset.py [per-syllable]
"""
import io
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'tools', 'charset_ime.txt')
PINYIN = os.path.join(ROOT, 'build', 'pinyin', 'pinyin.txt')

# Characters the product needs even though they may fall past the cut.
EXTRA = '倩曦萌妞咖薯岭甸霄'

TONE_MAP = str.maketrans(
    'āáǎàēéěèīíǐìōóǒòūúǔùǖǘǚǜüńňǹḿ',
    'aaaaeeeeiiiioooouuuuüüüüunnn m'.replace(' ', ''))


def gb2312_ok(ch):
    try:
        ch.encode('gb2312')
        return True
    except UnicodeEncodeError:
        return False


def main():
    per_syllable = int(sys.argv[1]) if len(sys.argv) > 1 else 6
    if not os.path.exists(PINYIN):
        sys.exit('missing %s' % PINYIN)
    buckets = {}
    with io.open(PINYIN, encoding='utf-8') as handle:
        for line in handle:
            match = re.match(r'U\+([0-9A-Fa-f]{4,6}):\s*([^#]+)', line.strip())
            if not match:
                continue
            ch = chr(int(match.group(1), 16))
            if not gb2312_ok(ch) or not ('\u4e00' <= ch <= '\u9fff'):
                continue
            key = match.group(2).split(',')[0].strip().translate(TONE_MAP).lower()
            if not key.isalpha():
                continue
            buckets.setdefault(key, []).append(ch)
    order = sorted(buckets)
    picked = []
    for rank in range(per_syllable):
        for key in order:
            chars = buckets[key]
            if rank < len(chars):
                ch = chars[rank]
                if ch not in picked:
                    picked.append(ch)
    picked += [c for c in EXTRA if c not in picked]
    io.open(OUT, 'w', encoding='utf-8', newline='\n').write(''.join(picked))
    print('charset: %d syllables, %d characters -> %s' % (len(order), len(picked), OUT))


if __name__ == '__main__':
    main()
