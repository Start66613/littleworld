"""Regression for staged Camellia House art. No screenshots synthesised."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import zlib

import numpy as np
from stage import build, sha, WET, WET_INDEX, REVIEWED, REF, read_art


def check(cond,note):
    if not cond: raise ValueError(note)


def verify(base,overlay,fallback=None):
    rpt=json.loads((overlay/'scene-art.json').read_text(encoding='utf-8'))
    rows=rpt['resources'];count=0; total=0
    for row in rows:
        n=row['file']
        if n==WET_INDEX:continue
        check(n in REVIEWED,f'unrecognised {n}')
        raw=read_art(base,n)
        if raw is None and fallback and n.startswith('daily-room'):
            raw=read_art(fallback,n)
        after=(overlay/n).read_bytes()
        check(raw is not None and sha(raw)==row['source'] and sha(after)==row['result'],n+' signature')
        check(len(raw)==len(after)==row['bytes']==1228816,n+' size')
        if n.endswith('.lwrm'):
            for data in (raw,after):
                expected=struct.pack('<4sHHII',b'LRM1',1024,600,1228800,zlib.crc32(data[16:]))
                check(data[:16]==expected,n+' LRM1 header/CRC')
        else: check(after[:16]==raw[:16],n+' header')
        check(f'{zlib.crc32(after):08x}'==row['crc32'],n+' CRC')
        def plane(b):return np.frombuffer(b,'<u2',offset=16).reshape(600,1024)
        diff=plane(raw)!=plane(after)
        check(diff.sum()==row['changed_pixels'],n+' coverage')
        if row['scene']=='kitchen':
            # Exact renderer coverage. Everything else (windows, doors, lamp,
            # counters, chairs, floor and activities) must be identical.
            allowed=np.zeros_like(diff)
            for y in range(441,490):
                lo,hi=((579-(y-441)*19//34,826+(y-441)*27//34) if y<475 else
                       (560,853) if y<484 else (571,839))
                allowed[y,lo:hi+1]=True
            allowed[348:389,230:273]=True
            allowed[240:285,720:780]=True
            check(not np.any(diff&~allowed),n+' outside table, oven rail, fridge note')
            protected={'oven-dials':(189,321,289,350),'handle':(695,250,724,328)}
        elif row['scene']=='home':
            protected={'complete animated window':(0,0,297,272),
                       'seated actors':(438,128,620,380),'pet bed':(855,372,1024,465),
                       'interaction frame':(406,47,529,155),'central rug':(406,443,606,506)}
        else:
            protected={'outside of same window':(0,0,296,260),
                       'lantern':(747,20,814,141),'bench occupants':(340,139,745,426),
                       'ivy atlas':(248,0,427,387),'flower atlas':(703,173,947,392)}
        for area,(x1,y1,x2,y2) in protected.items():
            check(not diff[y1:y2,x1:x2].any(),n+': '+area+' changed')
        total+=int(diff.sum());count+=1
        print(n, int(diff.sum()),'changed; exact source and output, protected zones PASS')
    if (overlay/WET_INDEX).is_file():
        before=(base/WET_INDEX).read_bytes();after=(overlay/WET_INDEX).read_bytes()
        check(len(after)==40 and before[:8]==after[:8]==b'LWWP0001','wet format')
        for i,n in enumerate(WET):
            at=8+i*8
            check(after[at+4:at+8]==before[at+4:at+8],n+' layout changed')
            check(zlib.crc32((overlay/n).read_bytes())==struct.unpack_from('<I',after,at)[0],n+' index CRC')
        print('Four wet-layout CRCs verified; baked/live-aligned modes unchanged.')
    check(count>=2,'missing art')
    print(f'{count} plates; {total} total changed pixels; byte delta 0.')


def refuse(root,case):
    try:case()
    except ValueError: return
    raise ValueError('Unsafe overwrite or unverified source accepted: '+str(root))


def safety(base,overlay,fallback):
    with tempfile.TemporaryDirectory() as d:
        src=Path(d)/'src';dst=Path(d)/'out'
        src.mkdir()
        for n in REF.values():
            p=base/n
            if not p.exists(): p=fallback/n
            (src/n).write_bytes(p.read_bytes())
        refuse(overlay,lambda:build(src,overlay))
        refuse(src,lambda:build(src,src/'child'))
        (src/'ignored-save.txt').write_text('not art')
        build(src,dst)
        check(not (dst/'ignored-save.txt').exists(),'Non-art file read')
        bad=bytearray((src/'courtyard-day.lwr').read_bytes());bad[35]^=1
        (src/'courtyard-day.lwr').write_bytes(bad)
        refuse(src,lambda:build(src,Path(d)/'out2'))
        check(not (Path(d)/'out2').exists(),'Partial output')
        print('Existing output, nested output, unknown plate blocked; non-art file omitted.')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('base',type=Path);p.add_argument('overlay',type=Path)
    p.add_argument('--public-fallback',type=Path)
    a=p.parse_args();b=a.base.resolve();o=a.overlay.resolve()
    f=a.public_fallback.resolve() if a.public_fallback else None
    verify(b,o,f);safety(b,o,f)
