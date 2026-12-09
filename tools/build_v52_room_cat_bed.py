#!/usr/bin/env python3
"""Prepare the two reviewed Meowa cat-bed cels and matching offline normals."""
# SPDX-License-Identifier: MIT
from argparse import ArgumentParser
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image
from scipy.ndimage import binary_closing, binary_fill_holes, gaussian_filter, label

ENTRY_X = [44,44,48,54,66,75,87,91,96,100,103,105,105,105,105,105]
ENTRY_Y = [83,83,81,79,77,74,73,73,73,72,72,73,73,73,73,73]

def extract(clip_path, base, origin, shape, idle):
    clip = Image.open(clip_path)
    if clip.n_frames != 16 or clip.size != shape:
        raise ValueError("expected the reviewed 16-frame Meowa primary clip and ROI")
    width,height=shape
    sx,sy=origin
    bg=np.asarray(base.crop((sx,sy,sx+width,sy+height)),dtype=np.int16)
    Y,X=np.indices((height,width))
    rgba=[]
    for i in range(16):
        clip.seek(i)
        rgb=np.asarray(clip.convert("RGB"),dtype=np.int16)
        delta=np.max(np.abs(rgb-bg),axis=2)
        cx,cy=(54,40) if idle else (ENTRY_X[i],ENTRY_Y[i])
        dx,dy=X-cx,Y-cy
        loose=(dx/(43 if idle else 42))**2+(dy/(34 if idle else 26 if i>=9 else 38))**2<1
        strict=(dx/(35 if idle else 34))**2+(dy/(29 if idle else 22 if i>=9 else 34))**2<1
        strong=binary_closing((delta>36)&loose,iterations=2)&loose
        field,n=label(strong)
        score=np.bincount(field[strict].ravel(),minlength=n+1);score[0]=0
        if not np.any(score):
            raise ValueError(f"no cat found in frame {i+1}")
        core=binary_fill_holes(field==np.argmax(score))
        if not 450 <= int(core.sum()) <= 3500:
            raise ValueError(f"unexpected cat mask area at frame {i+1}")
        alpha=np.rint(np.clip(gaussian_filter(core.astype(float),.57)*1.20,0,1)*255).astype(np.uint8)
        out=np.dstack((rgb.astype(np.uint8),alpha))
        out[alpha==0]=0
        rgba.append(out)
    active=np.any(np.stack([f[:,:,3] > 6 for f in rgba]),axis=0)
    ys,xs=np.where(active)
    x0=max(0,int(xs.min())-2);x1=min(width,int(xs.max())+3)
    y0=max(0,int(ys.min())-2);y1=min(height,int(ys.max())+3)
    if (x1-x0)%2:
        if x1<width: x1+=1
        else: x0-=1
    w,h=x1-x0,y1-y0
    if w>128 or h>104:
        raise ValueError("cat clip exceeds the device patch budget")
    return [f[y0:y1,x0:x1].copy() for f in rgba], (sx+x0,sy+y0), (w,h)

def build(frames, origin, shape, path, script):
    w,h=shape
    payload=bytearray(struct.pack("<4s6H",b"LCB1",w,h,*origin,16,125))
    with TemporaryDirectory(prefix="lw-bed-normals-") as temp:
        assets=Path(temp)/"sprites"; assets.mkdir()
        normals=Path(temp)/"normals"
        for i,f in enumerate(frames):
            Image.fromarray(f).save(assets/f"{i:02d}.png")
        subprocess.run([sys.executable,str(script.resolve()),str(assets),"--output",str(normals)],
                       check=True,capture_output=True,text=True)
        for i,f in enumerate(frames):
            n=Image.open(normals/f"{i:02d}.png").convert("RGBA")
            if n.size!=(w,h) or not np.array_equal(np.asarray(n)[:,:,3],np.where(f[:,:,3]>7,f[:,:,3],0)):
                raise ValueError("normal map no longer matches the cat frame")
            r,g,b=f[:,:,:3].astype(np.uint16).transpose(2,0,1)
            rgb=((r>>3)<<11)|((g>>2)<<5)|(b>>3)
            payload += rgb.astype("<u2").tobytes()+f[:,:,3].tobytes()+n.convert("RGB").tobytes()
    path.write_bytes(payload)
    print(path.name, f"{w}x{h}", origin, len(payload))

def main():
    p=ArgumentParser(description=__doc__)
    p.add_argument("entry",type=Path)
    p.add_argument("idle",type=Path)
    p.add_argument("room",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--meowa-script",type=Path,required=True)
    a=p.parse_args()
    base=Image.open(a.room).convert("RGB")
    if base.size!=(1024,600):
        p.error("use the original 1024×600 room plate")
    a.output.mkdir(parents=True,exist_ok=True)
    for clip,origin,shape,name in [
        (a.entry,(833,338),(164,136),"entry"),(a.idle,(884,363),(108,78),"idle")]:
        frames,pt,size=extract(clip,base,origin,shape,name=="idle")
        build(frames,pt,size,a.output/f"room-cat-bed-{name}.lwbm",a.meowa_script)

if __name__=="__main__":
    main()
