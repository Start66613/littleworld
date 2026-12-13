#!/usr/bin/env python3
"""Little World / The Camellia House. Offline RGB565 plate finisher.

Read only allowlisted artwork. Never edit an original file, save, card or photo.
The output directory must not exist. '--public-fallback' should point at
dist/littleworld-v4-sd/littleworld when rendering the public demo fixture.
"""
from __future__ import annotations

import argparse
import functools
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import zlib

import numpy as np
from PIL import Image, ImageFilter
from brushes import Layer, SIZE
import home
import garden
import kitchen

HERE=Path(__file__).resolve().parent
REVIEWED=json.loads((HERE/'reviewed.json').read_text(encoding='utf-8'))
WET=[f'weather/courtyard-{sky}-{time}.lwr' for sky in ('rain','storm') for time in ('day','night')]
WET_INDEX='weather/wet-layout.bin'
REF={'home':'daily-room-day.lwr','garden':'courtyard-day.lwr'}
VERSION='camellia-07'
KITCHEN_REF='rooms/kitchen-day.lwrm'


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def unpack(raw):
    if len(raw)!=1228816:
        raise ValueError('Source must be a 1024x600 plate')
    if raw[:4]==b'LRM1':
        expected=struct.pack('<4sHHII',b'LRM1',*SIZE,1228800,zlib.crc32(raw[16:]))
        if raw[:16]!=expected: raise ValueError('Invalid LRM1 header or CRC')
    elif raw[:12]!=struct.pack('<8sHH',b'LWSR0001',*SIZE):
        raise ValueError('Unknown plate header')
    bits=np.frombuffer(raw,'<u2',offset=16).reshape(600,1024)
    rgb=np.stack((bits>>11,(bits>>5)&63,bits&31),axis=2)
    return ((rgb*255+np.array([15,31,15]))//np.array([31,63,31])).astype(np.uint8)


def light_profile(rgb):
    # Gather *lighting context* from the original plate. No colour transform
    # is ever run on a non-painted pixel; the low-resolution map is not art.
    return np.asarray(Image.fromarray(rgb).resize((64,38),Image.Resampling.BOX)
             .filter(ImageFilter.GaussianBlur(1.15))
             .resize(SIZE,Image.Resampling.BILINEAR),dtype=np.float32)


@functools.lru_cache(maxsize=6)
def painted(scene,wet,night):
    layers=(home.layers() if scene=='home' else kitchen.layers() if scene=='kitchen' else garden.layers(wet,night))
    drawing=Layer(); bounds={}
    for name,layer in layers.items():
        drawing.merge(layer)
        bounds[name]=layer.image.getbbox()
    rgba=np.asarray(drawing.image)
    return rgba, bounds


def recolor(name,raw,scene,reference):
    wet=any(t in name for t in ('-rain-','-storm-'))
    night='-night.' in name
    rgb=unpack(raw)
    rgba, bounds=painted(scene,wet if scene=='garden' else False,night if scene=='garden' else False)
    mask=rgba[...,3]!=0
    cx=np.nonzero(mask)
    pixels=rgb[cx].astype(np.float32)
    before=reference[cx]
    local=light_profile(rgb)[cx] if name!=REF.get(scene,KITCHEN_REF) else before
    # Green leaves retain their colour under amber practicals. In blue shade
    # use mostly native chroma, picking up an ambient floor from nearby stone.
    illum=np.clip((local+7)/(before+7),.09,1.45)
    mean=illum.mean(axis=1,keepdims=True)
    ink=rgba[cx][:,:3].astype(np.float32)
    dark=np.clip(1-mean,0,1)
    tint=(ink*(1-dark*.19)+before*dark*.19)*illum
    if scene=='garden':
        # Do not apply wood's blue/red response to the cream petals of the
        # gate wreath. Read the direct/shade *amount* from that wall, with a
        # minority of its temperature. A dab of stone-coloured shadow keeps
        # the tiny ground sprays from reading as isolated black strokes.
        x,y=cx[1],cx[0]
        gate=((x>930)&(y<310))[:,None]
        rose=(y<100)[:,None]
        fleck=(y>389)[:,None]
        value=((local*np.array([.27,.60,.13])).sum(axis=1,keepdims=True)+6)/(
              (before*np.array([.27,.60,.13])).sum(axis=1,keepdims=True)+6)
        gate_gain=.67*value+.33*illum
        glaze=((1-.11*dark)*ink+.11*dark*before)*gate_gain
        glaze_strength=.69 if wet else .86
        tint=np.where(gate,glaze_strength*glaze+(1-glaze_strength)*local,tint)
        tint=np.where(rose,.91*tint+.09*local,tint)
        tint=np.where(fleck,.77*tint+.23*local,tint)
    if scene=='kitchen':
        # Keep neutral linen from turning orange twice in the lamp hotspot.
        # Let the darkest corner pick up the room's evening blue wash.
        tint=.82*tint+.18*(ink*mean)
        tint=tint*(1-dark*.12)+local*dark*.12
    if scene=='home':
        # Expose fibres and existing cast shadow variations through the weave.
        x,y=cx[1],cx[0]
        pile=((x>235)&(x<775)&(y>393))[:,None]
        tex=np.clip((pixels+35)/(local+35),.82,1.12)
        tint=np.where(pile,tint*tex,tint)
    alpha=rgba[cx][:,3:4].astype(np.float32)/255
    mixed=np.clip(pixels*(1-alpha)+np.clip(tint,0,255)*alpha,0,255)
    q=np.rint(mixed*np.float32([31,63,31])/255).astype(np.uint16)
    bits=(q[:,0]<<11)|(q[:,1]<<5)|q[:,2]
    out=np.frombuffer(raw,'<u2',offset=16).reshape(600,1024).copy()
    count=int(np.count_nonzero(out[cx]!=bits));out[cx]=bits
    if not 100<count<58000: raise ValueError(f'Unexpected paint coverage: {name}: {count}')
    data=out.astype('<u2',copy=False).tobytes()
    header=raw[:16]
    if scene=='kitchen':
        header=raw[:12]+struct.pack('<I',zlib.crc32(data))
    after=header+data
    return after,{'file':name,'scene':scene,'changed_pixels':count,
                  'source':sha(raw),'result':sha(after),'crc32':f'{zlib.crc32(after):08x}',
                  'bytes':len(after),'bounds_half_open':bounds}


def read_art(base,name):
    p=base/name
    if not p.is_file(): return None
    if not p.resolve().is_relative_to(base) or p.stat().st_size!=1228816:
        raise ValueError(f'Not an expected art file: {name}')
    raw=p.read_bytes()
    if sha(raw) not in REVIEWED[name]:
        raise ValueError(f'Unreviewed paint: {name}. No files were installed.')
    return raw


def build(base,output,fallback=None):
    base=base.resolve(strict=True);output=output.resolve()
    if fallback: fallback=fallback.resolve(strict=True)
    if output.exists() or output.is_relative_to(base) or (fallback and output.is_relative_to(fallback)):
        raise ValueError('Use a new output directory outside all source trees')
    output.parent.mkdir(parents=True,exist_ok=True)
    def read(name):
        raw=read_art(base,name)
        if raw is None and fallback and name.startswith('daily-room'):
            raw=read_art(fallback,name)
        return raw
    refs={}
    for scene,name in REF.items():
        raw=read(name)
        if raw is None: raise ValueError(f'Missing reference: {name}. Set --public-fallback for the public fixture.')
        refs[scene]=light_profile(unpack(raw))
    kitchen_source=read(KITCHEN_REF)
    if kitchen_source is not None:
        refs['kitchen']=light_profile(unpack(kitchen_source))
    rows=[];wet_crcs={}
    with tempfile.TemporaryDirectory(dir=output.parent,prefix='.camellia-') as d:
        stage=Path(d)/'overlay';stage.mkdir()
        for name in sorted(REVIEWED):
            raw=read(name)
            if raw is None: continue
            scene='kitchen' if name.startswith('rooms/kitchen-') else 'garden' if 'courtyard' in name else 'home'
            if scene not in refs: raise ValueError(f'No lighting reference for {name}')
            after,row=recolor(name,raw,scene,refs[scene])
            dest=stage/name;dest.parent.mkdir(exist_ok=True,parents=True)
            dest.write_bytes(after)
            if sha(dest.read_bytes())!=row['result']: raise ValueError(f'Short write: {name}')
            if name in WET: wet_crcs[name]=(zlib.crc32(raw),zlib.crc32(after))
            rows.append(row)
        if wet_crcs:
            index=base/WET_INDEX
            if set(wet_crcs)!=set(WET) or not index.is_file() or index.stat().st_size!=40 or not index.resolve().is_relative_to(base):
                raise ValueError('Wet layout validation requires all four reviewed wet files and their LWWP index')
            old=index.read_bytes()
            if old[:8]!=b'LWWP0001': raise ValueError('Invalid wet plate index')
            updated=bytearray(old)
            for i,name in enumerate(WET):
                crc,mode=struct.unpack_from('<IB',old,8+i*8)
                if crc!=wet_crcs[name][0] or mode!=(1 if i<2 else 3) or old[8+i*8+5:8+i*8+8]!=bytes(3):
                    raise ValueError(f'Original wet pet layout does not match: {name}')
                struct.pack_into('<I',updated,8+i*8,wet_crcs[name][1])
            (stage/WET_INDEX).write_bytes(updated)
            rows.append({'file':WET_INDEX,'source':sha(old),'result':sha(updated),
                         'crc32':f'{zlib.crc32(updated):08x}','bytes':len(updated)})
        audit={'version':VERSION,'format':'LWSR0001 / LRM1, RGB565-LE','canvas':list(SIZE),
               'bytes_delta':0,'resources':rows}
        (stage/'scene-art.json').write_text(json.dumps(audit,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
        stage.rename(output)
    return rows


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--public-fallback',type=Path)
    args=parser.parse_args()
    try:
        rows=build(args.base,args.output,args.public_fallback)
        for row in rows:
            print(f"{row['file']} {row.get('changed_pixels','index')} {row['result'][:12]}")
    except (OSError,ValueError) as exc:
        parser.error(str(exc))


if __name__=='__main__':
    main()
