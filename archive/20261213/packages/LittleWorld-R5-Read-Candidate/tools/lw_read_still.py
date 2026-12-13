#!/usr/bin/env python3
"""Little World R5. Micro-animation of the original green-book READ cel.
Never rotate in the loop. TAKE, PUT, page progress, AI and the timing
of the reading action remain untouched.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
from lw_actor_ink import inspect,packed,reblock,repack,sha,un565,unpacked,verify

R4B='6c2228b4234f1abb2d05669f0c88befd73c0b00148af95e43fc3facec64bd7c1'
TARGET=(1,11)
CLIP='099097a2ea443d799d341f0c6ae0b4236e93cbd1158b3dedeb3564dbca769eea'
META=(106,210,52,210,1,125)

# Exposure 125 ms. Horizontal eye stop, lid drop, cheek dip, fringe,
# ribbon and braid tip. Hand contact, book lettering, legs and shoes are
# immutable. Key zero is the original drawing; the end comes to rest on it.
KEYS=(
    ( 0, 0,0, 0,0,0), ( 0, 1,0, 0,0,0),
    (-1, 2,1, 0,0,1), (-2, 3,1,-1,0,1), (-2, 3,1,-1,1,2),
    (-1, 3,1,-1,1,3), (-1, 3,1, 0,1,3), ( 0, 3,1, 0,1,2),
    ( 1, 3,1, 0,1,2), ( 1, 3,1, 1,1,1), ( 1, 4,1, 1,1,0),
    ( 0, 7,1, 1,1,0), ( 0,13,1, 0,1,1), ( 0, 6,1, 0,1,2),
    (-1, 3,1, 0,1,2), (-1, 3,1, 0,1,1), ( 0, 2,1, 0,1,1),
    ( 1, 2,0, 0,1,1), ( 0, 1,0, 0,0,0), ( 0, 0,0, 0,0,0))
APERTURE=(
    (65,[(29,36),(27,38),(25,39),(24,40),(23,41),(23,41),(23,41),
         (24,41),(24,41),(25,41),(25,41),(26,41),(27,40),(28,39)]),
    (63,[(62,68),(59,71),(58,73),(57,74),(57,74),(57,74),(58,74),
         (58,74),(58,74),(58,73),(58,73),(58,72),(59,71),(60,70)]))

def scan(base,gaze,drop):
    a=base.copy()
    if not drop:return a
    for j,(top,spans)in enumerate(APERTURE):
        last=top+len(spans)-1
        for v,(l,r) in enumerate(spans):
            y=top+v
            for x in range(l,r+1):
                if v<drop or drop==13:
                    a[y,x,:3]=((248,220,200) if y<last-2 else (248,211,195))
                    continue
                # Ease the lower lid back to its original contact. The black
                # contour and both iris highlights come from the source eye.
                k=int((v-drop)*(len(spans)-1)/(len(spans)-1-drop)+.5)
                left,right=spans[k]
                u=x-gaze if k>=4 and (x>=27 if not j else x<=71) else x
                if left<=u<=right:
                    a[y,x]=base[top+k,u]
                else:
                    a[y,x,:3]=(248,222,203)
    im=Image.fromarray(a)
    d=ImageDraw.Draw(im)
    def line(color,pts):d.line(pts,fill=tuple(bytes.fromhex(color))+(255,))
    if drop==13:
        for eyes in [[(24,71),(27,73),(31,74),(35,74),(38,73),(40,71)],
                     [(58,69),(61,71),(65,72),(69,72),(72,71),(74,69)]]:
            line('d39680',[(x,y+2)for x,y in eyes[1:-1]])
            line('371b16',eyes)
            line('492421',[(x,y-1)for x,y in eyes[1:-1]])
        line('5b3028',[(24,71),(23,70)])
        line('5b3028',[(74,69),(75,68)])
    elif drop<=4:
        for x,y in ((36,70),(66,69)):
            dy=round(drop*.6)
            line('fff8ee',[(x+gaze,y+dy),(x+gaze+1,y+dy)])
            line('b67a50',[(x+gaze-4,y+6),(x+gaze-3,y+6)])
    return np.array(im)

def paint_read(source):
    base=np.array(source)
    yy,xx=np.indices(base.shape[:2])
    frames=[]
    for gaze,lid,nod,strand,ribbon,tip in KEYS:
        a=scan(base,gaze,lid)
        wx,wy=xx.copy(),yy.copy()
        # Temple part stays tied to the crown. Only the two free-hanging
        # ends follow the gaze; the bow settles a beat after the head.
        if strand:
            region=(xx>=37)&(xx<=70)&(yy>=42)&(yy<=60)
            wx[region]-=strand
        if nod:
            region=(xx>=23)&(xx<=77)&(yy>=30)&(yy<=82)
            wy[region]-=1
        if ribbon:
            region=(xx>=82)&(yy>=56)&(yy<88)
            wy[region]-=1
        if tip:
            # The ribbon protects the inner edge where the book touches
            # her sleeve. Lock through x=88 for sampling by the relief shader.
            region=(xx>=89)&(yy>=88)&(yy<126)
            moved=np.rint(np.interp(yy,[88,101,110,120,126],[0,.18,.51,.92,1])*tip).astype(int)
            limit=np.rint(moved*np.clip((xx-88)/6,0,1)).astype(int)
            wx[region]-=limit[region]
            if ribbon:wy[(xx>=90)&(yy>=88)&(yy<=113)]-=1
        out=a[wy,wx]
        frames.append(Image.fromarray(out))
    return frames

def make(blob):
    verify(sha(blob)==R4B,'Expected validated R4b bank')
    before=inspect(blob)
    m,block=before[TARGET]
    verify(m==META and sha(block)==CLIP,'Unexpected green book pose')
    w,h,ax,ay,n,ms=m
    raw=unpacked(m,block)[0]
    base=un565(raw,w,h)
    a=np.asarray(base)
    verify(packed(base)==raw,'Unexpected hidden pixels')
    records=before.copy()
    records[TARGET]=reblock(m,paint_read(base))
    result=repack(records)
    after=inspect(result)
    verify(after==records and [k for k in before if before[k]!=after[k]]==[TARGET],
           'A pose outside READ changed')
    verify(after[TARGET][0]==(w,h,ax,ay,len(KEYS),ms),'Changed canvas, anchor or cadence')
    decoded=unpacked(*after[TARGET])
    verify(decoded[0]==decoded[-1]==raw,'Loop and handoff must stay pixel exact')
    verify(len(result)<4*1024*1024,'Read trial exceeds its bank budget')
    report=[]
    for i,raw_pose in enumerate(decoded):
        b=np.asarray(un565(raw_pose,w,h))
        diff=(a!=b).any(axis=2)
        verify(not diff[:30].any() and not diff[126:].any(),'Crown or lower body moved')
        verify(not diff[88:,:89].any(),'Book, fingers or shoulder seam moved')
        verify(not diff[:,0].any() and not diff[:,-1].any(),'Head or braid clipped')
        verify(not diff[0].any() and not diff[-1].any(),'New top or foot clipping')
        report.append(dict(key=i,delta_px=int(diff.sum()),eye_px=int(diff[62:80,22:76].sum()),
                           fringe_px=int(diff[33:61,36:77].sum()),
                           braid_px=int(diff[88:,89:].sum()),contact_delta=0))
    return result,dict(before_sha256=sha(blob),after_sha256=sha(result),
             before_bytes=len(blob),after_bytes=len(result),delta=len(result)-len(blob),
             original_compressed=len(block),new_compressed=len(after[TARGET][1]),
             actor=1,clip=11,untouched_entries=23,canvas=[w,h],anchor=[ax,ay],period_ms=ms,
             keys=report,unique_cels=len(set(decoded)),loop_ms=len(decoded)*ms)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=Path)
    p.add_argument('new_output',type=Path)
    a=p.parse_args()
    if a.new_output.exists() or a.new_output.is_symlink():p.error('Use a new file, not the source')
    result,report=make(a.source.read_bytes())
    a.new_output.parent.mkdir(parents=True,exist_ok=True)
    with a.new_output.open('xb')as f:f.write(result)
    verify(a.new_output.read_bytes()==result,'Failed disk readback')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
