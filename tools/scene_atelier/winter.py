#!/usr/bin/env python3
"""Additive, exact-source winter review. Builds outside both input trees.

A V6 empty bench is not a legacy portrait. Only a paired, hand-bounded
snow mask is borrowed from the two authored seasonal references. No static
occupant, bench, seat, shared window, porch lamp or pet footprint can enter
the V6 foreground. The normal weather and wet-layout files are never edited.
"""
import argparse
import json
from pathlib import Path
import struct
import tempfile
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from brushes import Layer, SIZE
from stage import unpack, sha, light_profile, read_art, recolor

PARTS=('day','night')
SEASONAL={
    'weather/courtyard-snow-day.lwr':'309ad459fcff466822bf2aafe7baa690e35ca1849e4c9a2e24f7c4f55eba7b7f',
    'weather/courtyard-snow-night.lwr':'94d25853363df272f0333270deed7f89812478a42b8ad20eb97c37d89415a83d',
    'weather/room-snow-day.lwr':'da107ed06231510cda0f4866b0bce69ed140d7bdc382dcd13ceaa3e408efe2ec',
    'weather/room-snow-night.lwr':'4b9e18e615bc1f7554d9f3e602651fb2de565c88c41e78be0367bc68e5279464',
}
EMPTY={
    'weather/courtyard-bench-empty-day.lwr':'478b615e4f31eae3dd63b90ceac32722395899d497ffd2cf7b2eb461fec0aae1',
    'weather/courtyard-bench-empty-night.lwr':'82c23e87cd1a803f6702949093c4c89e439f53ba4126c2a45febbcc599b3eb0a',
}
RESERVED={
    'same window': (0,0,296,260), 'lamp': (747,20,814,141),
    'occupied bench': (336,132,749,449),
    'contacts and walking area': (162,360,872,557),
    'return button': (25,520,177,588),
}


def exact(root,name,hashes):
    p=root/name
    if not p.resolve().is_relative_to(root) or not p.is_file() or p.stat().st_size!=1228816:
        raise ValueError('Reviewed 1024x600 seasonal source required: '+name)
    raw=p.read_bytes()
    if sha(raw)!=hashes[name] or raw[:16]!=struct.pack('<8sHHI',b'LWSR0001',1024,600,0):
        raise ValueError('Unexpected seasonal geometry or encoding: '+name)
    return raw


def plane(raw):
    return np.frombuffer(raw,'<u2',offset=16).reshape(600,1024)


def quant(rgb):
    v=(rgb.astype(np.uint32)*np.array([31,63,31],dtype=np.uint32)+127)//255
    return ((v[...,0]<<11)|(v[...,1]<<5)|v[...,2]).astype('<u2')


def freeze_sites():
    # Explicit polygons follow flower heads, eave leaves, far hedge and
    # foreground joints. A missing or changed original cannot shift the cut.
    mask=Image.new('L',SIZE)
    draw=ImageDraw.Draw(mask)
    zones=[
        [(297,0),(472,0),(472,55),(419,95),(443,143),(393,183),(341,178),(326,251),(299,278)],
        [(236,269),(303,261),(350,270),(350,362),(214,366)],
        [(0,259),(129,260),(208,328),(189,352),(153,377),(0,403)],
        [(815,0),(923,0),(914,60),(953,105),(928,175),(874,221),(785,211),(807,152)],
        [(909,118),(1023,115),(1023,237),(992,215),(953,207),(923,183)],
        [(752,201),(922,194),(945,228),(945,315),(960,361),(926,412),(851,415),(752,342)],
        [(989,244),(1023,223),(1023,600),(868,600),(876,437),(897,400),(958,377)],
        [(0,372),(146,389),(165,416),(162,481),(145,500),(0,505)],
        [(310,567),(528,557),(712,558),(876,568),(871,599),(295,599)],
    ]
    for pts in zones: draw.polygon(pts,fill=255)
    sites=np.asarray(mask).copy()!=0
    for x1,y1,x2,y2 in RESERVED.values():sites[y1:y2,x1:x2]=False
    sites[215:310,946:1007]=False
    return sites


def snow_mask(clear,winter):
    # Day and night must both see the same cool bright cap. The two native
    # references are a pair; accidental sky, petals and warm metal highlights
    # do not qualify. Only the support mask is expanded by one pixel, never
    # the artwork itself.
    cd,cn=[unpack(raw).astype(np.int16) for raw in clear]
    sd,sn=[unpack(raw).astype(np.int16) for raw in winter]
    dd=sd[...,2]-cd[...,2]
    dn=sn[...,2]-cn[...,2]
    day=(sd[...,2]>=143)&(sd[...,2]>=sd[...,0]-55)&(sd[...,1]>122)&(dd>=33)
    night=(sn[...,2]>73)&(sn[...,2]>sn[...,1]+12)&(dn>=24)
    def expand(mask):
        return np.asarray(Image.fromarray(mask.astype(np.uint8)).filter(ImageFilter.MaxFilter(3)))>0
    sites=freeze_sites()
    support=sites&((day&expand(night)) | (night&expand(day)&(dd>13)))
    # Suppress single-pixel dust while keeping the hand-drawn stepped ends.
    padded=np.pad(support.astype(np.uint8),1)
    neighbours=sum(padded[i:i+600,j:j+1024] for i in range(3) for j in range(3))
    support&=neighbours>=3
    # Sparse 2px steps make an organic end at a protection boundary;
    # never cut a leaf/cap into a ruler-straight edge at a HUD corner.
    strength=np.zeros(sites.shape,dtype=np.uint16)
    erosion=Image.fromarray(sites.astype(np.uint8))
    for i in range(5):
        erosion=erosion.filter(ImageFilter.MinFilter(5))
        strength+=np.asarray(erosion,dtype=np.uint16)
    amount=np.where(support,np.clip(dd*2+dn+12,48,255),0)
    return (amount.astype(np.uint16)*strength+2)//5


def frost(night):
    # Individual low snow shelves bend with the hand-drawn arch, and cling
    # to the grapevine at the gate. No snow sheet across the bench or floor.
    f=Layer()
    shade,body,rim=('273962','3d59a0','788cc6') if night else ('b5a2ab','e6d9e5','fff3f0')
    def cap(x,y,heights):
        for j,h in enumerate(heights):
            if h<=0:continue
            # Drips are offset from the crest; don't make straight icicles.
            k=y+(1 if (j+x)%5==1 else 0)
            f.flat(x+j,k-h+1,1,h+1,shade,195)
            f.flat(x+j,k-h,1,h,body,243)
            f.flat(x+j,k-h,1,1 if h<4 else 2,rim,239)
    for x,y,h in (
        (484,14,'01233444445332210'),(508,9,'0123334554432110'),
        (532,7,'012344334554332210'),(558,12,'012234443210'),
        (581,8,'012344433343210'),(608,12,'01234333210'),
        (631,14,'01234444434433210'),(651,13,'0123433443210'),
        (671,8,'01233454333210'),(691,12,'012334443310'),
        (710,19,'01234333210'),(724,34,'012333433210'),
        (689,43,'0123334210'),(716,54,'01234333210'),
        (642,28,'012333210'),(469,36,'012332210'),
        (956,244,'01223333210'),(970,241,'01233443210'),
        (981,246,'0123433210'),(952,258,'012332210'),(987,265,'012333210')):
        cap(x,y,[int(c) for c in h])
    return np.asarray(f.image)


def decorate(raw,night,source=None,mask=None):
    out=plane(raw).copy()
    rgb=unpack(raw).astype(np.uint32)
    if source is not None:
        winter=unpack(source).astype(np.uint32)
        weight=mask[...,None].astype(np.uint32)
        mixed=(rgb*(255-weight)+winter*weight+127)//255
        choose=mask!=0
        out[choose]=quant(mixed[choose])
    rgba=frost(night)
    active=rgba[...,3]!=0
    ink=rgba[active].astype(np.uint32)
    rgb=(rgb[active]*(255-ink[:,3:4])+ink[:,:3]*ink[:,3:4]+127)//255
    out[active]=quant(rgb)
    return raw[:16]+out.astype('<u2',copy=False).tobytes()


def assert_protected(before,after,home,legacy):
    d=plane(before)!=plane(after)
    boxes={'same window':(0,0,297,272),'sofa':(438,128,620,380),
           'pet bed':(855,372,1024,465),'centre':(406,443,606,506)} if home else RESERVED
    for key,(x,y,r,b) in boxes.items():
        if d[y:b,x:r].any():raise ValueError('Protected art changed: '+key)
    if legacy and d[395:,:].any():raise ValueError('Legacy ground or contact changed')
    if int(d.sum()) not in range(400,75000):raise ValueError('Unexpected snow coverage')
    return int(d.sum())


def build(base,normal,out):
    base=base.resolve(strict=True);normal=normal.resolve(strict=True);out=out.resolve()
    if out.exists() or out.is_relative_to(base) or out.is_relative_to(normal):
        raise ValueError('Use a new output folder outside the source trees')
    source={n:exact(base,n,SEASONAL) for n in SEASONAL}
    bare=[read_art(base,f'weather/courtyard-bench-empty-{p}.lwr') for p in PARTS]
    if any(r is None for r in bare):raise ValueError('No original empty bench pair')
    empty=[exact(normal,n,EMPTY) for n in EMPTY]
    win=[source[f'weather/courtyard-snow-{p}.lwr'] for p in PARTS]
    mask=snow_mask(bare,win)
    ref_home=light_profile(unpack(read_art(base,'daily-room-day.lwr')))
    ref_garden=light_profile(unpack(read_art(base,'courtyard-day.lwr')))
    out.parent.mkdir(exist_ok=True,parents=True)
    rows=[]
    with tempfile.TemporaryDirectory(dir=out.parent,prefix='.winter-') as tmp:
        stage=Path(tmp)/'overlay'
        (stage/'weather').mkdir(parents=True)
        def write(name,kind,before,after):
            count=assert_protected(before,after,kind=='living',kind=='compat')
            (stage/name).write_bytes(after)
            if sha((stage/name).read_bytes())!=sha(after):raise ValueError(name+' short write')
            rows.append(dict(file=name,kind=kind,source=sha(before),result=sha(after),
                             changed_pixels=count,crc32=f'{zlib.crc32(after):08x}',bytes=len(after)))
        for i,p in enumerate(PARTS):
            n=f'weather/room-snow-{p}.lwr'
            new,_=recolor(n,source[n],'home',ref_home)
            write(n,'living',source[n],new)
            n=f'weather/courtyard-snow-{p}.lwr'
            new,_=recolor(n,source[n],'garden',ref_garden)
            # Legacy actors are baked in, including their feet. Keep the
            # entire lower plate, stone joints and existing snow untouched.
            buf=plane(source[n]).copy()
            buf[:114,451:746]=plane(new)[:114,451:746]
            buf[211:314,947:1015]=plane(new)[211:314,947:1015]
            new=decorate(source[n][:16]+buf.astype('<u2',copy=False).tobytes(),bool(i))
            write(n,'compat',source[n],new)
            n=f'weather/courtyard-bench-snow-{p}.lwr'
            new=decorate(empty[i],bool(i),win[i],mask)
            write(n,'native-empty',empty[i],new)
        receipt=dict(edition='tea-house-winter-02',files=rows,added_bytes=2*1228816,
                     source_frost_pixels=int(np.count_nonzero(mask)),protected=RESERVED)
        (stage/'winter-review.json').write_text(json.dumps(receipt,indent=2)+'\n','utf8')
        stage.rename(out)
    return receipt


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for param in ('base','normal','out'):parser.add_argument(param,type=Path)
    a=parser.parse_args()
    try:
        report=build(a.base,a.normal,a.out)
        print('paired frost support:',report['source_frost_pixels'])
        for item in report['files']:
            print(item['file'],item['changed_pixels'],item['crc32'],item['result'][:14])
    except (OSError,ValueError) as exc:parser.error(str(exc))
