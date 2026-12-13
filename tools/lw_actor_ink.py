#!/usr/bin/env python3
"""Little World • two hand-pixel idle loops; private L6A1 stays local.

Artwork in this file is laid out on the exact, already clipped production
canvases. No inferred anchor, no dynamic scale, no changes to simulation code.
"""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import zlib

import numpy as np
from PIL import Image, ImageDraw

BASE = "151894fc7de57682021936324a2fbe8c0425b2ec621403d429e3e7c51aa8dfa8"
IDLES = (
    "9d8955ad3a85bb6cac29165439fb9b4119b990c28b483319764bd4938dc64306",
    "813fd447371447974800f8f32381a5f2a7b3d09330fcd05aac7e39e6994b5cb8",
)
DESC = struct.Struct("<BBHHhhHHIIH")
HEADER = struct.Struct("<4sHHII")
MAX_BYTES = 5*1024*1024
# Relaxed exhale, no change to full height or plant at the loop seam.
BREATH = (0,0,0,1,1,1,1,2,2,2,2,2,2,1,1,1,1,1,0,0,0,0)

def sha(data):
    return hashlib.sha256(data).hexdigest()

def verify(test, message):
    if not test:
        raise ValueError(message)

def un565(data,w,h):
    rgb = np.frombuffer(data,"<u2",count=w*h)
    a = np.frombuffer(data,"u1",count=w*h,offset=2*w*h)
    p = np.stack(((rgb>>11)<<3, ((rgb>>5)&63)<<2, (rgb&31)<<3, a),axis=-1)
    return Image.fromarray(p.astype("u1").reshape(h,w,4))

def packed(im):
    p=np.array(im,dtype=np.uint16)
    c=((p[...,0]>>3)<<11)|((p[...,1]>>2)<<5)|(p[...,2]>>3)
    c[p[...,3]==0]=0
    return c.astype("<u2").tobytes()+p[...,3].astype("u1").tobytes()

def ink(s):
    return tuple(bytes.fromhex(s))+(255,)

def brush(im):
    d=ImageDraw.Draw(im)
    def curve(color,*pts):
        d.line(pts,fill=ink(color))
    def fleck(color,*pts):
        d.point(pts,fill=ink(color))
    def fill(color,*pts):
        d.polygon(pts,fill=ink(color))
    return curve,fleck,fill

def foundation(src,actor):
    # Hand-bound ramps. Retain the ink shape and stair steps. Avoid noise on
    # flat fabrics and leave skin/eyes distinct from cool hair shadows.
    arr=np.asarray(src)
    out=np.array(arr)
    mask=arr[...,3]>0
    y,x=np.indices(mask.shape)
    keys=(arr[...,0].astype('uint32')<<16)|(arr[...,1].astype('uint32')<<8)|arr[...,2]
    def dye(rgb,dst,region=True):
        out[(keys==int(rgb,16))&mask&region]=ink(dst)
    if actor==0:
        dye('080800','211b27')
        dye('202018','302837')
        dye('303430','35353f')
        dye('303430','403b43',y<37)
        dye('303430','413f45',(y<24)&(x<62))
        dye('484c48','595463',y<70)
        dye('f8f0e8','fcf3e8',y>=90)
        dye('e0d0c8','dbcaca',y>=90)
        dye('303430','393846',y>144)
        dye('202018','292632',y>146)
    else:
        dye('080808','281e2a')
        dye('202018','302632')
        dye('383830','40393c')
        dye('383830','463e42',y<33)
        dye('504c48','63525b',y<50)
        dye('f0b0b0','efa7a6',y>74)
        dye('e09090','d67d86',y>74)
        dye('f8f4f0','fff7ec',y>74)
        dye('e0d8d0','e5d1ce',y>74)
    return Image.fromarray(out)

def boy(base):
    im=foundation(base,0)
    c,p,f=brush(im)
    # The left window catches the fringe in three broken bands. Cool ends
    # are deliberately darker than the cream specular in the eyes.
    c('736773',(13,24),(17,23),(23,17),(28,14),(31,12))
    c('8b797a',(18,22),(20,20))
    c('776a76',(24,17),(28,14))
    c('594f62',(33,11),(40,9),(43,8))
    c('534a5b',(63,7),(71,7),(76,9))
    f('665d70',(15,28),(19,28),(22,30),(21,32),(18,31),(17,33),(15,32))
    c('82747f',(16,30),(18,30),(19,31))
    c('655d70',(22,34),(24,32),(25,35),(26,36))
    c('756978',(25,35),(27,37),(28,37))
    c('655769',(30,36),(33,37),(32,39),(30,39))
    p('786877',(32,37),(41,39),(42,39),(14,29))
    c('594f60',(43,38),(45,41),(48,41))
    c('534858',(66,36),(68,35),(69,34))
    c('635563',(73,34),(75,33),(78,33))
    p('776677',(75,33),(77,33),(84,28))
    c('655669',(8,45),(6,48),(6,50))
    c('594f5b',(12,56),(12,61),(13,63))
    # Peach marks below the pupils and soft reflected amber.
    c('efa794',(30,77),(31,76))
    c('efa794',(33,77),(34,76))
    c('e99e8d',(65,75),(66,74))
    c('e99e8d',(68,75),(69,74))
    p('fff0d3',(35,76),(69,73))
    # Jersey: ribbed collar, thickness at sleeve seams, diffuse lower folds.
    c('555068',(45,95),(48,97),(56,98),(60,97),(62,96))
    c('dfcdd1',(45,98),(52,100),(59,99))
    c('ffeece',(38,98),(35,101),(34,104))
    c('dfcdd1',(22,118),(25,120),(30,121))
    c('dfcdd1',(75,121),(81,120),(85,118))
    c('c5aeb3',(24,123),(29,125))
    c('c5aeb3',(76,125),(82,123))
    f('eee2dd',(35,107),(35,117),(38,123),(41,126),(36,124),(35,121))
    f('ecdedc',(69,113),(68,128),(62,135),(67,133),(69,128))
    c('e4d2ce',(32,145),(42,147),(55,147),(64,144))
    c('ede2dc',(49,138),(52,141),(58,142))
    # The shorts have two turn-ups, not a single block of black.
    c('534c5c',(33,154),(40,155),(44,157))
    c('534c5c',(62,154),(68,153),(72,152))
    c('514957',(31,163),(40,164),(46,164))
    c('514957',(58,164),(70,164),(75,163))
    c('d9c6ca',(38,181),(46,181))
    c('d9c6ca',(64,181),(73,180))
    c('ac8271',(35,197),(41,198))
    c('be9682',(36,195),(41,196))
    c('ac8271',(68,196),(75,196))
    c('bf9883',(69,194),(74,194))
    p('fff4da',(30,201),(31,201),(69,201),(70,201))
    return im

def girl(base):
    im=foundation(base,1)
    c,p,f=brush(im)
    c('81707a',(14,18),(17,15),(23,10),(29,7),(33,6))
    c('9c817e',(19,14),(21,12))
    c('725c65',(38,4),(45,3),(48,3))
    c('705f70',(54,3),(60,4),(65,6),(69,8))
    f('77616b',(14,26),(17,25),(17,27),(21,29),(21,32),(17,30),(16,32),(15,30))
    c('8c7479',(15,28),(17,27),(18,29))
    c('7f6974',(23,32),(25,33),(28,33))
    c('695866',(38,35),(40,36),(43,36))
    c('735f69',(48,35),(50,35),(51,34))
    c('79616e',(60,33),(63,32),(65,31))
    c('7a656e',(69,30),(71,29),(71,27))
    c('7d646d',(76,24),(78,22),(78,21))
    p('9d7e80',(16,27),(24,32),(62,32),(70,28))
    # A cheek highlight and the T-shaped nose on the tiny white clip.
    c('ed9e91',(27,72),(28,71))
    c('ed9e91',(30,73),(31,72))
    c('ed9e91',(60,72),(61,71))
    c('ed9e91',(63,71),(64,70))
    p('fff1db',(33,72),(63,69))
    c('835354',(85,65),(85,66))
    c('835354',(93,65),(93,66))
    p('df9698',(89,67),(90,67),(89,68),(83,67),(84,67),(94,67),(95,67))
    c('76545e',(87,69),(88,69),(89,68),(90,69),(91,69))
    c('f0b3ae',(85,58),(86,57),(87,59))
    c('efa2a9',(95,60),(96,59),(97,61))
    c('65525e',(76,81),(79,83),(83,84))
    c('785e69',(81,91),(84,92),(86,91))
    c('63505c',(86,105),(90,104),(92,102))
    # Rose: fold, shadows, curled petal tips, serrated leaf.
    f('ca6670',(21,91),(24,90),(26,92),(29,91),(31,90),(30,94),(26,95),(23,94))
    c('823f50',(19,92),(23,95),(26,95),(29,94))
    c('ef8992',(19,88),(20,86),(23,84),(27,84),(30,87),(30,89))
    c('ffe4ce',(19,87),(21,85),(23,85))
    c('fcafa1',(25,85),(27,86),(28,88),(26,90),(23,89),(23,87),(25,87))
    c('aa4f60',(26,87),(26,88),(25,89),(23,88))
    c('fba6a0',(18,89),(20,91),(23,92))
    c('fbcdc0',(28,92),(30,90))
    p('ffefda',(21,86),(25,86),(20,90),(29,91))
    c('bfd28a',(22,99),(24,100),(26,100))
    c('b1ba79',(28,101),(31,98),(33,98))
    # Ribbon edge piping and folded soft-pink silk.
    c('fff3db',(34,103),(38,103),(41,105))
    c('f9d6be',(56,105),(60,103),(61,103))
    c('f6c2bb',(34,106),(36,107),(41,107))
    f('d67881',(38,113),(43,110),(44,111),(40,115),(35,116))
    f('d67c83',(52,111),(56,113),(60,114),(61,116),(56,115))
    c('ad5364',(44,105),(46,103),(49,103),(51,105))
    f('d9727b',(45,105),(50,105),(50,110),(46,111),(44,109))
    c('f7ac9d',(46,105),(49,105),(50,107))
    p('ffdec3',(46,106),(47,106),(60,104),(35,104))
    c('edbaba',(38,134),(38,143),(39,149))
    c('eedbd8',(56,133),(58,141),(59,149))
    c('f7c3bf',(22,142),(27,144),(31,145))
    c('fae2dc',(33,176),(42,176))
    c('ad7a69',(37,190),(43,190))
    p('ffecca',(39,190),(40,190),(55,184),(56,184))
    return im

def eyes(im,actor,phase):
    c,p,f=brush(im)
    # Explicitly traced eye apertures; hair above the parting is not replaced.
    if not actor:
        data=[(27,62,41,74,36,65),(59,60,76,72,66,63)]
        skin='f8dcc8'
    else:
        data=[(23,58,38,71,33,61),(54,55,71,68,62,59)]
        skin='f8e0d0'
    for i,(x,t,r,b,hx,hy) in enumerate(data):
        if phase==0:
            c('ae735f',(hx-2,b-3),(hx,b-2),(hx+2,b-3))
            p('d59472',(hx-1,b-2),(hx,b-2))
            c('fff6e8',(hx,hy),(hx+1,hy),(hx+1,hy+1))
            p('fff3e2',(hx,hy+1),(hx-4,hy+3))
            p('f5c7ac',(hx+2,b-4))
        else:
            # Look down with a short arc; the lash line rises at the tips.
            if actor==0:
                outline=[[(26,64),(30,62),(38,62),(42,64),(42,72),(40,75),(32,75),(26,71)],
                         [(58,62),(62,60),(69,60),(75,62),(76,64),(76,69),(70,72),(62,72),(58,69)]][i]
            else:
                outline=[[(22,64),(25,60),(29,58),(36,58),(39,60),(39,69),(36,72),(29,72),(23,68)],
                         [(54,58),(57,55),(64,55),(69,57),(71,60),(71,64),(66,69),(58,69),(54,65)]][i]
            f(skin,*outline)
            y=t+5
            if phase==2:
                f('744448',(x+2,y),(x+4,y+3),(r-4,y+3),(r-2,y))
                c('331d27',(x+1,y-1),(r-2,y-1))
                p('e9b489',(hx,y+2))
            else:
                c('d99d91',(x+2,y+2),(x+5,y+3),(r-5,y+3),(r-2,y+2))
            off=int(phase==2)*-2
            c('351e26',(x,y+off),(x+3,y+2+off),(r-4,y+2+off),(r-1,y+off))
            c('502d32',(x+2,y+off),(x+4,y+1+off),(r-5,y+1+off),(r-3,y+off))
            if actor:p('542e3b',(x-1 if not i else r,y-1+off))

def animate_idle(actor,cell):
    base=(boy,girl)[actor](cell)
    alpha=np.asarray(cell)[...,3]
    # No new silhouette can spill outside the authored artwork.
    base.putalpha(cell.getchannel('A'))
    frames=[]
    for i,breath in enumerate(BREATH):
        pose=base.copy()
        blink=(16,6)[actor]
        phase=1 if i==blink else (2 if i==blink+1 else 0)
        eyes(pose,actor,phase)
        a=np.asarray(pose).copy()
        a[...,3]=alpha
        # Ship a layer map in native pixels. Elasticity is confined to cloth;
        # neither head, skirt hem, feet, nor face is resampled or recentred.
        y,x=np.indices(alpha.shape)
        stop=(142,143)[actor]
        offset=((y<stop-4)&(breath>=1)).astype(int)+((y<stop-11)&(breath>=2)).astype(int)
        if actor:
            # A tiny delayed swing confined to the loose end below the bow.
            swing=((y>=99)&(y<=120)&(x>=82)&(i in (7,8,9,10,11,12,13))).astype(int)
        else:
            # Extend the flick above his central part one pixel, then release.
            swing=((y<=6)&(x>35)&(x<56)&(i in (10,11,12,13,14))).astype(int)
        yy=y-offset
        out=a[yy.clip(0,a.shape[0]-1),(x-swing).clip(0,a.shape[1]-1)]
        out[(yy<0)|(out[...,3]==0)]=0
        frames.append(Image.fromarray(out))
    return frames



def inspect(blob):
    magic,version,n,size,crc = HEADER.unpack_from(blob)
    verify(magic==b"L6A1" and version==1 and 0<n<=30 and size==len(blob)<=MAX_BYTES
            and crc==zlib.crc32(blob[16:]),"Invalid bank header/CRC")
    records={}
    next_at=16+n*24
    for i in range(n):
        a,k,w,h,ax,ay,count,ms,off,length,pad=DESC.unpack_from(blob,16+i*24)
        verify(0<=a<=1 and k<15 and (a,k) not in records and not pad and off==next_at and
               2<=w<=224 and w%2==0 and 0<h<=240 and 0<=ax<w and 0<=ay<=h and
               1<=count<=32 and 32<=ms<=500 and (count+1)*4<length<=len(blob)-off,"Invalid bank entry")
        block=blob[off:off+length]
        loc=struct.unpack_from(f"<{count+1}I",block)
        verify(loc[0]==4*(count+1) and loc[-1]==length and all(a<b for a,b in zip(loc,loc[1:])),"Invalid offsets")
        records[(a,k)]=((w,h,ax,ay,count,ms),block)
        next_at+=length
    verify(next_at==size and len(records)==24,"Unexpected set of clips")
    return records

def unpacked(meta,block):
    import lz4.block
    w,h,_,_,n,_=meta
    loc=struct.unpack_from(f"<{n+1}I",block)
    raw=[lz4.block.decompress(block[i:j],uncompressed_size=w*h*3) for i,j in zip(loc,loc[1:])]
    verify(all(len(b)==w*h*3 for b in raw),"Short frame")
    return raw

def reblock(meta,frames):
    import lz4.block
    w,h,ax,ay,n,ms=meta
    out=bytearray(4*(len(frames)+1))
    for i,im in enumerate(frames):
        verify(im.size==(w,h),"Canvas changed")
        raw=packed(im)
        data=lz4.block.compress(raw,store_size=False,mode="high_compression",compression=10)
        verify(lz4.block.decompress(data,uncompressed_size=len(raw))==raw,"LZ4 mismatch")
        struct.pack_into("<I",out,4*i,len(out))
        out.extend(data)
    struct.pack_into("<I",out,len(frames)*4,len(out))
    return (w,h,ax,ay,len(frames),ms),bytes(out)

def repack(records):
    pos=16+len(records)*24
    buf=bytearray()
    for key,(meta,block) in records.items():
        buf.extend(DESC.pack(*key,*meta,pos,len(block),0))
        pos+=len(block)
    for _,block in records.values():buf.extend(block)
    return HEADER.pack(b"L6A1",1,len(records),pos,zlib.crc32(buf))+buf

def transform(blob):
    verify(sha(blob)==BASE,"Unknown actors.lwa6; refusing to alter non-reviewed artwork")
    records=inspect(blob)
    revised=records.copy()
    report={"source":BASE,"before":len(blob),"changed":[]}
    for a in range(2):
        meta,block=records[a,0]
        w,h,ax,ay,n,ms=meta
        raw=unpacked(meta,block)
        verify(sha(b"".join(raw))==IDLES[a],"Unrecognized idle")
        src=un565(raw[0],w,h)
        frames=animate_idle(a,src)
        verify(all(f.crop((0,h-44,w,h)).tobytes()==frames[0].crop((0,h-44,w,h)).tobytes() for f in frames),
               "Idle feet moved")
        verify(frames[0].tobytes()==frames[-1].tobytes(),"Loop seam")
        verify(all(f.getbbox() and f.getbbox()[3]==ay for f in frames),"Contact changed")
        revised[a,0]=reblock(meta,frames)
        before=[un565(r,w,h) for r in raw]
        after=[un565(r,w,h) for r in unpacked(*revised[a,0])]
        def travel(seq):
            top=[f.getbbox()[1] for f in seq]
            return max(top)-min(top)
        def sole_drift(seq):
            low=[f.getbbox()[3]-ay for f in seq]
            return max(abs(y) for y in low)
        metrics=(travel(before),travel(after),sole_drift(after),
            int((np.asarray(after[0])!=np.asarray(after[-1])).any(axis=2).sum()))
        verify(metrics[1]<=2 and metrics[2]==metrics[3]==0, "Re-decoded contact/seam failed")
        report["changed"].append({"actor":a,"clip":"idle","frames":[n,len(frames)],
                 "ms":ms,"original_bytes":len(block),"bytes":len(revised[a,0][1]),
                 "anchor":[ax,ay],"shape":[w,h],"head_travel_px":list(metrics[:2]),
                 "shoe_drift_px":metrics[2],"seam_pixels":metrics[3]})
    out=repack(revised)
    verify(inspect(out)==revised,"Bank readback failed")
    report.update(after=len(out),delta=len(out)-len(blob),crc32=f"{zlib.crc32(out[16:]):08x}",
                  sha256=sha(out),untouched=sum(revised[k]==v for k,v in records.items()))
    return out,report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path,help="Original approved actors.lwa6 (read-only)")
    p.add_argument("output",type=Path,help="Separate new file e.g. preview/life/actors.lwa6")
    args=p.parse_args()
    if args.output.exists() or args.output.is_symlink():
        p.error("Output must be a new path. No bank will be overwritten.")
    out,report=transform(args.source.read_bytes())
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with args.output.open("xb") as f:f.write(out)
    verify(args.output.read_bytes()==out,"Output readback failed")
    print(json.dumps(report,indent=2))

if __name__=="__main__":
    main()
