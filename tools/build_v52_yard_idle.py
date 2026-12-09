#!/usr/bin/env python3
"""Turn the reviewed Meowa snow-courtyard local clip into bounded RGB565+A8 frames."""
# SPDX-License-Identifier: MIT
import argparse
from pathlib import Path
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SOURCE = (390, 142, 655, 347)  # fixed 265x205 Meowa ROI including 8px pad
CROP = (16, 4, 256, 184)
W, H = (CROP[2]-CROP[0], CROP[3]-CROP[1])
BOY = [(42,53),(46,32),(66,19),(89,9),(116,13),(137,30),(144,54),
       (141,79),(133,92),(122,105),(135,121),(140,154),(132,173),
       (98,175),(60,170),(27,166),(28,154),(46,139),(57,119),
       (69,104),(59,96),(48,84)]
GIRL = [(149,56),(157,37),(177,21),(205,16),(231,27),(243,47),
        (249,74),(244,95),(243,113),(251,135),(242,145),(233,148),
        (240,173),(213,176),(182,176),(155,175),(154,153),(157,131),
        (167,116),(167,104),(155,91),(148,78)]

def base_plane(path):
    im = Image.open(path).convert("RGB")
    if im.size != (1024, 600):
        raise ValueError("must use the approved complete 1024x600 winter paint")
    return np.asarray(im.crop(SOURCE).crop(CROP), dtype=np.int16)

def pack(path, frames, alpha):
    data = bytearray(struct.pack("<4s6H",b"LWY1",W,H,SOURCE[0]+CROP[0],SOURCE[1]+CROP[1],16,125))
    for im in frames:
        c = im.astype(np.uint16)
        rgb = ((c[:,:,0] >> 3) << 11) | ((c[:,:,1] >> 2) << 5) | (c[:,:,2] >> 3)
        data.extend(rgb.astype("<u2").tobytes())
        data.extend(alpha.tobytes())
    path.write_bytes(data)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("clip",type=Path)
    p.add_argument("day_paint",type=Path)
    p.add_argument("night_paint",type=Path)
    p.add_argument("out",type=Path)
    a=p.parse_args()
    clip=Image.open(a.clip)
    if clip.size != (265,205) or clip.n_frames != 16:
        raise ValueError("expected sixteen frames in the actual Meowa local-region export")
    crop=Image.new("L",clip.size)
    mask=ImageDraw.Draw(crop)
    for actor in (BOY,GIRL):
        mask.polygon(actor,fill=255)
    alpha=np.asarray(crop.filter(ImageFilter.GaussianBlur(3)).crop(CROP),dtype=np.uint8)
    day=base_plane(a.day_paint); night=base_plane(a.night_paint)
    frames=[]
    for i in range(16):
        clip.seek(i)
        frames.append(np.asarray(clip.convert("RGB").crop(CROP),dtype=np.int16))
    # The vendor returns ~102ms frames. Preserve all sixteen, normalize
    # to the approved two-second loop. The alternate blended export has
    # only fourteen frames and is not the production source.
    a.out.mkdir(parents=True,exist_ok=True)
    pack(a.out/"courtyard-snow-idle-day.lwy",frames,alpha)
    # Paint's low-frequency day/night ratio gives us moon vs lantern shading.
    # Do not add a delta to the unblurred night pixels: the original OPEN
    # eyes would ghost through the supplier's closed-eyelid frame.
    def blurred(im):
        return np.asarray(Image.fromarray(im.astype("uint8")).filter(ImageFilter.GaussianBlur(12)),
                          dtype=np.float32)
    ratio=np.clip((blurred(night)+9)/(blurred(day)+9),.31,.94)
    dark_frames=[np.clip(np.rint(im*ratio),0,255) for im in frames]
    pack(a.out/"courtyard-snow-idle-night.lwy",dark_frames,alpha)

if __name__=="__main__":
    main()
