#!/usr/bin/env python3
"""Pack a reviewed Meowa dual-resident lounge idle into the room LW16 format."""
# SPDX-License-Identifier: MIT
from argparse import ArgumentParser
import hashlib
from pathlib import Path
import struct

import numpy as np
from PIL import Image
from scipy.ndimage import binary_propagation, label


def prepare(rgb, want_chefs=True, min_coverage=0.30):
    # Infer the flat matte separately per frame; block any unapproved plate.
    pixels = np.asarray(rgb, dtype=np.float32)
    edge = np.concatenate([pixels[:4, :].reshape(-1, 3),
                           pixels[-4:, :].reshape(-1, 3),
                           pixels[:, :4].reshape(-1, 3),
                           pixels[:, -4:].reshape(-1, 3)], axis=0)
    key = np.median(edge, axis=0)
    if not (key[0] > 110 and key[1] < 110 and
            min(key[0], key[2]) - key[1] > 55):
        raise ValueError("refused a plate without the expected magenta matte")
    pink = np.minimum(pixels[:, :, 0], pixels[:, :, 2]) - pixels[:, :, 1]
    delta = np.max(abs(pixels-key), axis=2)
    candidate = (delta < 58) & (pink > 42)
    seeds = np.zeros_like(candidate)
    seeds[0, :], seeds[-1, :] = candidate[0, :], candidate[-1, :]
    seeds[:, 0], seeds[:, -1] = candidate[:, 0], candidate[:, -1]
    background = binary_propagation(seeds, mask=candidate)
    # Separate enclosed wrist/ankle holes from deliberately retained interior
    # colors. The original wardrobe has no saturated magenta material.
    background |= (delta <= 13) & (pink > 55)
    opacity = np.ones_like(pink)
    opacity[background] = 0
    bleed = ~background & (pink > 31) & (delta < 120)
    opacity[bleed] = np.clip((delta[bleed]-45.0)/66.0, 0, 1)
    aa = np.maximum(opacity, 0.04)[:, :, None]
    unmatted = np.clip((pixels - (1.0-aa)*key)/aa, 0, 255)
    out = np.dstack((np.rint(unmatted), np.rint(255*opacity))).astype(np.uint8)
    out[out[:,:,3]==0] = 0
    return check(out, want_chefs, min_coverage)


def check(out, want_chefs, min_coverage):
    data=out[:,:,3] >= 127
    h,w=data.shape
    if np.any(data[[0,-1],:]) or np.any(data[:,[0,-1]]):
        raise ValueError("matte/actor intersects the frame edge")
    if not min_coverage < data.mean() < 0.82:
        raise ValueError("unexpected foreground coverage")
    if want_chefs:
        for lo,hi in ((0,w//2),(w//2,w)):
            left=out[:h//4,lo:hi]
            solid=left[:,:,3]>=190
            y=np.where(solid)[0]
            if y.size==0:
                raise ValueError("missing one resident's head")
            near=left[y.min():y.min()+24,:,:3].astype(np.int32)
            white=((near.min(axis=2)>157) & ((near.max(axis=2)-near.min(axis=2))<52)
                   & solid[y.min():y.min()+24])
            cl,count=label(white)
            if count==0 or np.bincount(cl.ravel())[1:].max()<24:
                raise ValueError("one chef hat is missing from this frame")
    return out


REVIEWED_SHA = "8cc558230794d9fb70127da42160539258bfbd4df3dbed3769c3687bc8adbe20"
# This exact vendor take has a wink in two otherwise usable cels. Restore
# both eyes with a matching original open-eye cel; keep body & hood motion.
# The single exaggerated mouth cel also receives its neutral expression.
FACE_PATCHES = [(11,12,55,76,30,11),(13,12,160,80,41,19),(4,1,161,100,15,9)]


def clean_faces(frames):
    yy,xx=np.indices(frames[0].shape[:2])
    for dest, source, x, y, rx, ry in FACE_PATCHES:
        target, donor=frames[dest],frames[source]
        dist=((xx-x)/rx)**2+((yy-y)/ry)**2
        weight=np.clip((1.13-dist)/0.27,0,1)[...,None]
        weight *= ((target[:,:,3] == 255) & (donor[:,:,3] == 255))[...,None]
        target[:,:,:3]=np.rint(target[:,:,:3]*(1-weight)+donor[:,:,:3]*weight).astype(np.uint8)


def pack(src, dst, x, y, proof, allow_preapproval):
    clip=Image.open(src)
    w,h=clip.size
    if (w%2 or not 0<w<=256 or not 0<h<=240 or not 0<=x<=1024-w or not 0<=y<=600-h
            or clip.n_frames != 16):
        raise ValueError("unexpected authored clip geometry")
    chunks=[]
    frames=[]
    for i in range(clip.n_frames):
        clip.seek(i)
        clip.load()
        if clip.info.get("duration") != 125:
            raise ValueError(f"frame {i+1} no longer uses source timing")
        try:
            frame=prepare(clip.convert("RGB"), not allow_preapproval)
        except ValueError as e:
            raise ValueError(f"frame {i+1}: {e}") from e
        frames.append(frame)
    if hashlib.sha256(src.read_bytes()).hexdigest() == REVIEWED_SHA:
        clean_faces(frames)
    for frame in frames:
        r,g,b=frame[:,:,:3].astype(np.uint16).transpose(2,0,1)
        rgb=((r>>3)<<11)|((g>>2)<<5)|(b>>3)
        chunks.append(rgb.astype("<u2").tobytes()+frame[:,:,3].tobytes())
    dst.parent.mkdir(parents=True,exist_ok=True)
    dst.write_bytes(struct.pack("<4s6H",b"LW16",w,h,x,y,16,0)+b"".join(chunks))
    if proof:
        images=[Image.fromarray(frame) for frame in frames]
        images[0].save(proof,save_all=True,append_images=images[1:],duration=125,
                       lossless=True,loop=0)


if __name__=="__main__":
    p=ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--x",type=int,default=404)
    p.add_argument("--y",type=int,default=134)
    p.add_argument("--proof",type=Path)
    p.add_argument("--inspect-unapproved",action="store_true",
                   help="inspect mask behavior using an older prototype without the chef hats")
    a=p.parse_args()
    pack(a.source,a.output,a.x,a.y,a.proof,a.inspect_unapproved)
