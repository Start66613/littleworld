#!/usr/bin/env python3
"""Re-ink the reviewed native LWFA courtyard pet tracks. No runtime changes.

The constrained, hand-authored palette, glints, ear tufts and soles are
applied on the embedded canvases. Contact correction lives in the lower leg
only, never the skull or spine. Existing walk normals move with the same UV.
"""
import argparse,hashlib,json,struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from lw_actor_ink import packed, un565, verify, sha, brush

STOCK="28da911be6e0f241134d6a80cba68ee291ee2e84a907c1fc3dd5ab8051cf807f"
TABLE=struct.Struct("<12s8HI")
NORMALS={
    "cat.left":"f4bef9a01ef3a92c12362b5168725f5f23b26b2fa47a143f8c1eef1332580140",
    "cat.walk":"494452caa06d379f7b7420fd8995fc868e2a3f895375d8a3e3543dd8e163bc09",
    "dog.left":"507dcda76be6165919e232c400c461bb223df0681a06adc3d22d482a2a9e6b03",
    "dog.walk":"00dd641ba78b4a64e0a755bfba5630ff1c3eb63eea5cdf9454ba374b447091ed",
}
# Sample and output columns. Detail comes from the original value shapes,
# not stochastic dithering. Cocoa shadows, apricot fur, warm milk whites,
# muted nose and rose tones, moss greens and slate-black pupil inks.
RAMPS="""
070401 211923
1d0e04 301e28
331806 472531
4b2609 5a3031
66350c 743d32
86450d 8c4834
9e5717 a85839
b0621b b8663e
c57025 cb7444
d88232 da864d
e69341 e89455
f2a34d efa45f
feb967 f9b76e
ffca87 ffc98a
5c3e28 694141
775334 815341
92653e 9c644a
a87749 b07853
bf8c60 c68e63
d39c6d d99d71
e5ad7e e9b17d
f0bd90 f3be91
facb9e f7cba1
f9d4af fad5af
ffdfbf ffe1c2
ffe6cf ffeace
fff1e3 fff0dc
ffffff fff5e7
f8865f f58a74
ff9582 f49383
f66e48 e96560
d4543b ca5356
9b3024 973842
bc9485 b98f79
efd4c9 edc9b3
3c4312 404620
5a6722 597035
97a943 90a84b
b7bb73 b6c878
4c4641 4d3f42
2f2922 38303b
"""
def make_lookup():
    source,target=map(lambda seq:np.array([tuple(bytes.fromhex(s)) for s in seq],np.int32),
                      zip(*(s.split() for s in RAMPS.strip().splitlines())))
    table=np.empty((65536,3),np.uint8)
    for start in range(0,65536,4096):
        pix=np.arange(start,start+4096,dtype=np.uint32)
        rgb=np.stack(((pix>>11)*255//31,((pix>>5)&63)*255//63,(pix&31)*255//31),axis=1).astype(np.int32)
        diff=rgb[:,None,:]-source[None,:,:]
        score=(diff*diff)@np.array([2,4,2],np.int32)
        table[start:start+4096]=target[score.argmin(axis=1)]
    return table

def directory(data):
    magic,version,count,size=struct.unpack_from("<8sHHI",data)
    verify(magic==b"LWFA0001" and version==1 and 0<count<=48 and size==len(data),"bad LWFA header")
    out={}
    expected=16+count*32
    for i in range(count):
        name,n,w,h,ax,ay,flags,ms,pad,off=TABLE.unpack_from(data,16+i*32)
        key=name.rstrip(b"\0").decode("ascii")
        verify(off==expected and key not in out and 1<=n<=32 and 0<w<=512 and 0<h<=384 and
               ax<=w and ay<=h and 20<=ms<=2000 and off%2==0 and not pad,"invalid clip")
        out[key]=(n,w,h,ax,ay,off)
        expected+=3*n*w*h
    verify(expected==size,"unaccounted data")
    return out

def readframes(data,entries,key):
    n,w,h,ax,ay,off=entries[key]
    for i in range(n):
        start=off+i*w*h*3
        yield un565(data[start:start+w*h*3],w,h)

def paw_map(kind,i,h):
    # Authored contact: frame 3/4 of the puppy trot sank into the ground,
    # but the ears were already right. Preserve the swing of the other paws.
    # Settle a single-pixel gap at passing on the kitten.
    change=(0,1,1,1)[i] if kind=="cat" else (0,1,0,-4,-3)[i]
    y=np.arange(h)
    lo,hi=(57,69) if kind=="cat" else (53,75)
    sample=y-np.rint(change*np.clip((y-lo)/(hi-lo),0,1)).astype(int)
    return sample.clip(0,h-1)

def palette(im,key,i,table):
    src=np.array(im)
    a=src[...,3]
    # Erase very faint export fringe. Keep the authored edge coverage at
    # eight alpha levels, except the walk's already pixel-hard silhouette.
    if key.endswith('.walk'):
        a=np.where(a>=128,255,0).astype('uint8')
    else:
        a=(np.round(a.astype(float)/255*7)*255/7+.5).astype('uint8')
    rgb=src[...,:3].astype(np.int32)
    warm=(rgb[...,0]-rgb[...,1]>25)&(rgb[...,1]-rgb[...,2]>25)&(a>=128)
    # Normalize relative to the resting key. Every input shares an actual
    # measured coat target, not a global hue rotation. Pink tongue excluded.
    if warm.any():
        aim=(213,149,99) if key.startswith("cat") else (201,140,87)
        bias=np.rint(aim-rgb[warm].mean(axis=0)).clip(-9,9).astype(int)
        rgb[warm]=np.clip(rgb[warm]+bias,0,255)
    v=((rgb[...,0]>>3)<<11)|((rgb[...,1]>>2)<<5)|(rgb[...,2]>>3)
    src[...,:3]=table[v]
    if key.endswith(".walk"):
        # Neutral matting on the original hard walk frames (not whiskers)
        # is particularly visible over dark stone. Peel only exterior pixels.
        solid=a>=128
        edge=(~np.roll(solid,1,0))|(~np.roll(solid,-1,0))|(~np.roll(solid,1,1))|(~np.roll(solid,-1,1))
        halo=edge & (rgb.max(2)-rgb.min(2)<34) & (rgb.min(2)>89) & solid
        a[halo]=0
    src[...,3]=a
    src[a==0]=0
    return Image.fromarray(src)

def detail_stand(im,name,i):
    c,p,f=brush(im)
    if name=="dog":
        # Breaks on the floppy ear and chest. One confident dark edge holds
        # against warm day stone without creating a glowing nighttime outline.
        c('f6b36b',(69,17),(72,14),(76,13))
        c('df925e',(65,21),(67,19))
        c('ad593d',(67,31),(70,35),(73,36))
        p('f9c183',(75,14),(71,16),(91,10))
        c('ffeacd',(72,47),(74,49),(76,49))
        c('edbb92',(76,55),(78,56),(80,56))
        c('f8cb94',(37,41),(40,39),(43,39))
        c('da864d',(34,45),(35,43))
        c('6b3f3c',(55,85),(62,85),(65,84))
        c('b07960',(59,82),(59,84))
        c('b07960',(64,81),(64,83))
        c('b07960',(93,81),(93,83))
        c('b07960',(97,81),(97,83))
        p('fff2d7',(56,78),(57,78),(91,79))
        if i not in (2,3):
            p('ffeed4',(89,27),(90,27),(89,28),(105,28))
            c('ad734f',(90,31),(92,31))
        p('ecb699',(103,37),(104,37))
    else:
        # These strokes are stationary by design: the neck turns but the
        # paw, shoulder and flank fur do not swim with the moving eye.
        c('a75736',(34,44),(35,47),(36,48))
        c('c97647',(39,43),(40,45))
        c('ffd397',(29,50),(30,48),(31,47))
        c('bb785b',(52,73),(52,74))
        c('bb785b',(56,73),(56,74))
        c('bb785b',(30,72),(30,73))
        p('fff0d6',(51,71),(52,71),(28,71))
        if i in (0,1,14,15):
            c('ffc59b',(50,16),(52,16),(55,19))
            p('fff5dc',(65,28),(66,28),(75,27))
            c('718c40',(64,31),(66,31))
            p('e76f68',(74,33),(75,33))
            p('b96951',(70,35),(68,36))
    return im

def statics(ims,name,action):
    # The same contour is held until an actual gesture starts. Remove
    # encoder sparkle on the belly and planted feet, not on the moving tail.
    base=np.asarray(ims[0])
    rows,cols=np.indices(base.shape[:2])
    if name=="dog":
        lock=(cols>45)|(rows>49)
        lock&=~((cols>=76)&(rows<51))
        if action=="rest":lock=(cols>59)&(rows>=52)
    else:
        lock=(rows>=57)&(cols>=24)
        if action=="rest":lock=(cols>35)&(rows>=45)
    out=[]
    for i,im in enumerate(ims):
        arr=np.asarray(im).copy()
        arr[lock]=base[lock]
        painted=Image.fromarray(arr)
        if action=="stand":
            painted=detail_stand(painted,name,i)
            painted.putalpha(Image.fromarray(arr[...,3]))
        out.append(painted)
    # First and last source keys are nominally the same. A hard cadence
    # discontinuity is avoided by not retaining codec speckles on the seam.
    out[-1]=out[0].copy()
    return out

def project(src,srcmeta,destmeta):
    _,w,h,ax,ay,_=destmeta
    image=Image.new("RGBA",(w,h))
    dx,dy=ax-srcmeta[3],ay-srcmeta[4]
    image.paste(src,(dx,dy))
    verify(np.count_nonzero(np.asarray(src)[...,3]>=128)==np.count_nonzero(np.asarray(image)[...,3]>=128),"clipped key")
    return image

def normals(root,key,ims,meta):
    n,w,h,ax,ay,_=meta
    b=(root/"lighting"/(key+".lwn")).read_bytes()
    verify(sha(b)==NORMALS[key],"Unknown normal field for "+key)
    verify(struct.unpack_from("<8s4H",b)==(b"LWNM0001",w,h,n,0) and len(b)==16+n*w*h*3,"bad normal")
    field=np.frombuffer(b,np.uint8,offset=16).reshape(n,h,w,3)
    out=bytearray(b[:16])
    for i,im in enumerate(ims):
        normal=field[i,paw_map(key.split('.')[0],i,h)].copy()
        normal[np.asarray(im)[...,3]==0]=(128,128,255)
        out+=normal.tobytes()
    return bytes(out)

def paint(root):
    b=(root/"courtyard.lwfa").read_bytes()
    verify(sha(b)==STOCK,"Unknown stock art; no replacement on custom packs")
    entries=directory(b)
    out=bytearray(b)
    table=make_lookup()
    tracks={}
    files={}
    info={"input":STOCK,"bytes":len(b),"changed":{}}
    for name in ["cat","dog"]:
        for kind in ["stand","rest","walk","jump","rise"]:
            key=name+"."+kind
            n,w,h,ax,ay,off=entries[key]
            src=list(readframes(b,entries,key))
            ims=[palette(im,key,i,table) for i,im in enumerate(src)]
            if kind in ("stand","rest"):
                ims=statics(ims,name,kind)
            elif kind=="walk":
                ims=[Image.fromarray(np.asarray(im)[paw_map(name,i,h)]) for i,im in enumerate(ims)]
                tracks[name+".left"]=[im.transpose(Image.Transpose.FLIP_LEFT_RIGHT) for im in ims]
            elif kind=="rise":
                # One shared contact key at each end. Reverse playback is
                # the native lie-down, so this also closes the downward seam.
                for i,action in [(0,"rest"),(-1,"stand")]:
                    k=name+"."+action
                    ims[i]=project(tracks[k][0],entries[k],entries[key])
            elif kind=="jump":
                k=name+".stand"
                ims[0]=project(tracks[k][0],entries[k],entries[key])
            tracks[key]=ims
        static=tracks[name+(".stand" if name=="cat" else ".rest")][0]
        sk=name+(".stand" if name=="cat" else ".rest")
        tracks[name]=[project(static,entries[sk],entries[name])]
        tracks[name+".idleL"]=[tracks[name][0].transpose(Image.Transpose.FLIP_LEFT_RIGHT)]
    for key,ims in tracks.items():
        n,w,h,ax,ay,off=entries[key]
        verify(len(ims)==n and all(im.size==(w,h) for im in ims),"changed clip extents")
        encoded=b"".join(packed(im) for im in ims)
        out[off:off+len(encoded)]=encoded
        item={"frames":n,"size":[w,h],"anchor":[ax,ay],"offset":off,"sha256":sha(encoded)}
        if key in NORMALS:
            foot=lambda im:int(np.nonzero(np.asarray(im)[...,3]>=128)[0].max())-ay
            item.update(before=[foot(im) for im in readframes(b,entries,key)],after=[foot(im) for im in ims])
            verify(item["after"]==[0]*n,"ground contact drift")
            files["lighting/"+key+".lwn"]=normals(root,key,ims,entries[key])
        info["changed"][key]=item
    verify(directory(out)==entries and len(b)==len(out),"LWFA layout drift")
    files["courtyard.lwfa"]=bytes(out)
    info["sha256"]={key:sha(blob) for key,blob in files.items()}
    info["frames"]=sum(len(v) for v in tracks.values())
    return files,info

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("input",type=Path,help="Root containing stock courtyard.lwfa and lighting/")
    p.add_argument("output",type=Path,help="Separate fresh art staging path")
    args=p.parse_args()
    files,info=paint(args.input)
    for rel in files:
        dest=args.output/rel
        if dest.exists() or dest.is_symlink():p.error("Refusing to overwrite "+str(dest))
    for rel,data in files.items():
        dest=args.output/rel
        dest.parent.mkdir(parents=True,exist_ok=True)
        with dest.open("xb") as f:f.write(data)
        verify(dest.read_bytes()==data,"Readback mismatch")
    print(json.dumps(info,indent=2))

if __name__=="__main__":main()
