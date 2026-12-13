#!/usr/bin/env python3
"""Little World R2: eight native northeast walk cels, over the R1 idle bank.
Private input never leaves the computer. No pathfinding or runtime changes.
"""
import argparse, json
from pathlib import Path
import numpy as np
from PIL import Image
from lw_actor_ink import (BASE,brush,inspect,packed,reblock,repack,sha,transform,
                          un565,unpacked,verify)
R1='225d9357bdb68bf0337166220f6b5b7d60677c483c54631427a3229934c60132'
NE='82f6a5df839ec6305dab8484d7034617629d0bde7f760354ad3df397df083ac5'
KEY=(1,9)
META=(98,203,49,199,8,100)
# x-limits for the load-bearing part of each shoe, independent of which
# edge of the airborne shoe happens to extend furthest down in projection.
ROIS=((56,89),(50,82),(43,73),(32,70),None,(34,43),(23,50),(15,45))

def sole(im,i):
    if ROIS[i] is None: return None
    l,r=ROIS[i]
    y,x=np.where(np.asarray(im)[170:,l:r,3]>=128)
    x=x+l;y=y+170
    low=int(y.max())
    # A row-bottom point and its two adjacent rows are also reported so
    # a one-pixel toe tip cannot masquerade as the entire support sole.
    return [round(float(x[y==low].mean()),2),low,
            round(float(np.median([x[y==k].mean() for k in range(low-2,low+1)])),2)]

def slide(im,limits,band,dx,dy):
    """Move only the selected shin/sole, integer rows, no blended outlines."""
    l,r=limits
    first,full=band
    a=np.array(im)
    h,w=a.shape[:2]
    y,x=np.indices((h,w))
    portion=np.clip((y-first)/(full-first),0,1)
    u=x-np.rint(portion*dx).astype(int)
    v=y-np.rint(portion*dy).astype(int)
    dst=(y>=first)&(x>=l)&(x<r)
    present=dst&(u>=l)&(u<r)&(v<h)&(v>=0)
    b=a.copy()
    b[dst]=0
    b[present]=a[v[present],u[present]]
    return Image.fromarray(b)

def step_across(src):
    """Repaint the occluded far heel; keep the nearer toe-off in front."""
    # The far shoe was almost wholly concealed on the crossing key. The
    # new planted shoe has a cream cuff, brown welt and a curved toe.
    a=np.asarray(src)
    under=np.array(a)
    under[170:]=0
    rear=Image.fromarray(under)
    c,p,f=brush(rear)
    f('382820',(40,170),(52,170),(56,174),(57,180),(44,181),(42,176))
    f('e8c8c0',(41,170),(51,170),(55,174),(56,180),(44,180),(43,176))
    f('f0dcd8',(42,171),(50,170),(54,173),(55,179),(45,179),(43,174))
    f('180c08',(43,179),(49,177),(56,176),(59,173),(62,173),(65,175),(65,179),(63,181),(60,183),(55,185),(48,185),(44,183))
    f('382820',(45,179),(55,177),(59,175),(63,175),(64,178),(61,181),(56,183),(49,184),(45,182))
    f('503830',(48,179),(57,177),(59,175),(62,175),(62,178),(59,180),(55,182),(51,182))
    c('281c18',(50,184),(55,184),(59,182),(62,181))
    c('986858',(58,176),(60,175),(62,176))
    p('f0dcd8',(60,175),(61,176))
    # Front ankle pivots outwards as the heel lifts; use the original
    # inked silhouette, not a duplicate second shoe or a shifted whole torso.
    y,x=np.indices(a.shape[:2])
    left=np.array([47,46,45,45,44,43,42,41,40,39,39,38,37,36,35,35,35]+[0]*16)
    right=np.array([65,65,64,64,63,62,61,60,59,59,58,58,57,56,55,54,54]+[97]*16)
    rows=np.clip(y-170,0,32)
    front=(y>=170)&(x>=left[rows])&(x<=right[rows])
    layer=np.zeros_like(a)
    layer[front]=a[front]
    fore=slide(Image.fromarray(layer),(25,70),(170,185),-6,-1)
    dst=np.array(rear)
    mask=np.asarray(fore)[...,3]>0
    dst[mask]=np.asarray(fore)[mask]
    out=Image.fromarray(dst)
    c,p,f=brush(out)
    c('684038',(64,171),(62,173),(59,175),(56,177),(54,179),(52,181),(49,184))
    c('301818',(61,174),(59,176),(56,178),(53,181),(50,184))
    c('805048',(57,181),(60,180),(63,178))
    p('b48468',(59,180),(60,180))
    p('f0dcd8',(61,176),(62,176))
    c('d08880',(43,171),(46,171),(48,172))
    c('e8c8c0',(45,172),(49,173),(51,175))
    c('684440',(33,184),(35,183),(38,184))
    p('986858',(36,183))
    return out

def polish(im,i):
    # A broken edge along the visible outer heel follows the moving shoe;
    # do not put a specular on the dark rubber viewed from the underside.
    c,p,_=brush(im)
    alpha=im.getchannel("A")
    heel=[[(65,182),(68,181),(71,179)],[(58,186),(62,186),(65,185)],
          [(52,192),(56,192),(60,192)],[(43,194),(48,195),(51,195)],
          [],[(38,185),(40,185),(41,184)],
          [(31,189),(34,189),(38,189)],[(24,194),(27,194),(31,194)]][i]
    if heel:
        c('906450',*heel)
        p('b48468',heel[1])
    im.putalpha(alpha)
    return im

def edit(frames):
    new=[f.copy() for f in frames]
    # At 76 px/s an on-axis diagonal advances ~5.4 px per 100 ms in
    # each screen axis. Do not apply this as a per-frame global clamp:
    # the knee, airborne shoe, backward toe and upper body must keep moving.
    shifts={
        0:((49,92),(162,177),-3,-4),
        1:((49,85),(158,176), 1,-3),
        2:((41,78),(182,191), 3,-2),
        3:((30,79),(182,194), 1, 0),
        6:((19,50),(168,185), 0, 1),
        7:((10,50),(161,185), 3, 2),
    }
    for i,parameters in shifts.items():
        new[i]=slide(frames[i],*parameters)
    new[4]=step_across(frames[4])
    for i in range(8):
        new[i]=polish(new[i],i)
    return new

def make(blob):
    if sha(blob)==BASE:
        blob,_=transform(blob)
    else:
        verify(sha(blob)==R1,'Expected the approved original or R1 actor bank')
    before=inspect(blob)
    meta,block=before[KEY]
    raw=unpacked(meta,block)
    verify(meta==META and sha(b''.join(raw))==NE,'Unrecognized northeast walk')
    src=[un565(r,*meta[:2]) for r in raw]
    dst=edit(src)
    records=before.copy()
    records[KEY]=reblock(meta,dst)
    packed_bank=repack(records)
    after=inspect(packed_bank)
    verify(after==records and len(before)==24,'Readback mismatch')
    changed=[key for key in before if before[key]!=after[key]]
    verify(changed==[KEY] and after[KEY][0]==meta,'Unexpected metadata changes')
    decoded=[un565(r,*meta[:2]) for r in unpacked(*after[KEY])]
    stats=[]
    for i,(a,b) in enumerate(zip(src,decoded)):
        diff=(np.asarray(a)!=np.asarray(b)).any(axis=2)
        y,x=np.where(diff)
        verify(not diff[:158].any(),'Upper body changed')
        verify(len(y)>0,'A key did not receive the intended detail')
        verify(not np.any(np.asarray(b)[-1,:,3]),'Unprotected bottom edge')
        verify(abs(np.count_nonzero(np.asarray(a)[...,3])-np.count_nonzero(np.asarray(b)[...,3]))<150,
               'Too much change in silhouette')
        stats.append(dict(index=i,changed_px=len(y),first_changed_row=int(min(y)),
                          before_sole=sole(a,i),after_sole=sole(b,i)))
    report=dict(before_sha256=sha(blob),after_sha256=sha(packed_bank),after_bytes=len(packed_bank),
                delta=len(packed_bank)-len(blob),untouched=23,actor=1,clip=9,
                shape=[98,203],anchor=[49,199],period_ms=100,count=8,keys=stats)
    return packed_bank,report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('input',type=Path)
    p.add_argument('output',type=Path)
    a=p.parse_args()
    if a.output.exists() or a.output.is_symlink():p.error('Output must be a new file')
    bank,report=make(a.input.read_bytes())
    a.output.parent.mkdir(parents=True,exist_ok=True)
    with a.output.open('xb') as stream:stream.write(bank)
    verify(a.output.read_bytes()==bank,'Disk readback failed')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
