#!/usr/bin/env python3
"""Split the Meowa retarget grid into original-timed, independently bounded sprites."""
# SPDX-License-Identifier: MIT
from argparse import ArgumentParser
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import label
from build_v52_lounge_idle import prepare

LAYOUTS={
    "female": (4, 2, 84, 106, 42, 96, (
        "down", "down_left", "left", "up_left", "up", "up_right", "right", "down_right")),
    "male": (2, 2, 96, 116, 48, 104, ("down", "left", "up", "right")),
}

def split(src, role, dest, proof):
    cols,rows,w,h,ax,ay,names = LAYOUTS[role]
    im=Image.open(src)
    if im.size != (cols*w,rows*h) or im.n_frames != 8:
        raise ValueError("expected the reviewed eight 100 ms cels without spatial resizing")
    groom=[]
    for i in range(im.n_frames):
        im.seek(i)
        im.load()
        if im.info.get("duration") != 100:
            raise ValueError(f"frame {i+1} did not retain its 100 ms walk timing")
        row=[]
        for k,d in enumerate(names):
            x,y=(k%cols)*w,(k//cols)*h
            try:
                arr=prepare(im.crop((x,y,x+w,y+h)).convert("RGB"), False, 0.12)
                alpha=arr[:,:,3]>=160
                ays,axs=np.where(alpha)
                if min(ays.min(),axs.min(),w-1-axs.max(),h-1-ays.max())<2:
                    raise ValueError("sprite or hat within two pixels of the tile edge")
                if not (h//2<ays.max()<=ay+7 and ays.min()<h//3):
                    raise ValueError("unexpected head and foot placement")
                l,n=label(alpha)
                sizes=np.bincount(l.ravel())[1:]
                if not n or sizes.max() < .80*alpha.sum():
                    raise ValueError("split subject or extra detached material")
            except ValueError as e:
                raise ValueError(f"{d}, frame {i+1}: {e}") from e
            row.append(Image.fromarray(arr))
        groom.append(row)
    dest.mkdir(parents=True,exist_ok=True)
    for k,name in enumerate(names):
        out=dest/f"walk_{name}"
        out.mkdir(exist_ok=True)
        for i,frame in enumerate(groom):
            frame[k].save(out/f"{i:02d}.png")
    (dest/"manifest.json").write_text(json.dumps({
        "role":role,"outfit":"chef_lounge","source_sha256":hashlib.sha256(src.read_bytes()).hexdigest(),
        "directions":names,"frame_ms":[100]*8,"tile":[w,h],"foot_anchor":[ax,ay]},
        indent=2)+"\n",encoding="utf-8")
    if proof:
        grids=[]
        for row in groom:
            grid=Image.new("RGB",(cols*w,rows*h),"#3e3630")
            for k,im in enumerate(row):
                grid.paste(im,((k%cols)*w,(k//cols)*h),im.getchannel("A"))
            grids.append(grid)
        grids[0].save(proof,save_all=True,append_images=grids[1:],duration=100,lossless=True,loop=0)

if __name__ == "__main__":
    p=ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("role",choices=LAYOUTS)
    p.add_argument("output",type=Path)
    p.add_argument("--proof",type=Path)
    a=p.parse_args()
    split(a.source,a.role,a.output,a.proof)
