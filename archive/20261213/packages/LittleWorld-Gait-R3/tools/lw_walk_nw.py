#!/usr/bin/env python3
"""Little World R3: northwest walk, native shoe contacts and leg crossing.
Supersets the two R1 idles and the R2 northeast walk; no simulation edits.
"""
import argparse, json
from pathlib import Path
import numpy as np
from PIL import Image
from lw_actor_ink import BASE,brush,inspect,reblock,repack,sha,un565,unpacked,verify
from lw_walk_ne import R1,slide,make as northeast
R2='08f90465eb880cf7bcac3181b282c4d8ea820e4b203dee3c6342afde92ba2799'
NW='2e1f554e74522a958944af2b2c9716ecc7e3b4f1b27b0fd662e92881a38e63b8'
KEY=(1,8)
META=(96,201,50,198,8,100)
ROIS=((10,48),(15,47),(20,51),(28,60),None,(54,66),(50,74),(48,83))

def sole(im,i):
    if ROIS[i] is None:return None
    left,right=ROIS[i]
    y,x=np.where(np.asarray(im)[170:,left:right,3]>=128)
    x=x+left;y=y+170
    bottom=int(y.max())
    centers=[float(x[y==k].mean()) for k in range(bottom-2,bottom+1)]
    return [round(centers[-1],2),bottom,float(np.median(centers))]

def swing(src):
    """The trailing sock and loafer should not vanish behind the straight shin."""
    rear=Image.new('RGBA',src.size)
    c,p,f=brush(rear)
    f('281818',(51,160),(58,160),(60,164),(61,166),(61,168),(63,171),
      (64,174),(64,177),(62,179),(56,180),(51,176))
    f('e8c8c0',(53,161),(58,161),(59,164),(60,166),(60,168),(61,170),(55,173))
    f('f0dcd8',(55,166),(58,165),(60,168),(61,171),(58,173),(53,171))
    c('c08880',(56,166),(59,165))
    f('382820',(55,173),(59,172),(61,171),(63,174),(63,177),(61,178),
      (57,179),(53,177))
    f('503830',(57,174),(60,173),(61,172),(62,175),(60,177),(56,176))
    c('684440',(60,174),(61,174),(62,175))
    p('986858',(61,174))
    rear.paste(src,(0,0),src.getchannel('A'))
    a=np.array(rear)
    # Retain the sloping upper but remove the stray, split underside line.
    a[199]=0
    out=Image.fromarray(a)
    c,p,f=brush(out)
    c('281818',(39,198),(53,198))
    c('180c08',(41,199),(50,199))
    c('382820',(42,198),(48,198))
    return out

def crossing(src):
    """Separation of the far shoe and front toe-off, not a floor clamp."""
    im=slide(src,(26,71),(183,194),3,-1)
    c,p,f=brush(im)
    # The shoe farthest from the viewer is entering the new step, facing
    # screen left. Keep a cream sock above its dark, warm-brown opening.
    f('281818',(37,166),(40,169),(42,178),(45,183),(42,184),(37,182),
      (33,179),(31,176),(31,173),(33,171))
    f('503830',(35,170),(39,171),(40,177),(43,182),(39,181),(35,179),
      (32,176),(32,174))
    f('382820',(32,176),(35,177),(38,179),(42,180),(43,182),(39,181),(35,179))
    f('f0dcd8',(35,166),(37,168),(39,171),(39,174),(35,173),(33,174),(34,170))
    c('d0b8b0',(35,171),(37,172),(38,172))
    c('301818',(38,168),(39,171),(41,174),(42,178),(45,182))
    c('684440',(34,175),(35,174),(37,174))
    p('c08878',(35,175),(36,175))
    return im

def release(src):
    """Expose the planted outer heel as the nearer rubber sole rolls past."""
    a=np.array(src)
    y,x=np.indices(a.shape[:2])
    right=np.array([46,46,47,47,48,49,49,50,51,51,52,54,55,56,56,57,57,
                    57,57,56,56,55,55,55,55,54,54,53,52,52,51,49,49,48])
    near=(y>=160)&(y<194)&(x<=right[(y-160).clip(0,len(right)-1)])
    front=np.zeros_like(a)
    front[near]=a[near]
    fore=slide(Image.fromarray(front),(22,68),(161,179),-3,-1)
    under=a.copy()
    under[near]=0
    under[y>=177]=0
    back=Image.fromarray(under)
    c,p,f=brush(back)
    f('301818',(46,168),(57,171),(61,174),(61,177),(60,180),
      (60,184),(57,188),(49,188),(45,180))
    f('e8c8c0',(47,170),(58,172),(60,175),(60,177),(59,181),(59,184),
      (52,187),(46,179))
    f('f0dcd8',(49,172),(54,173),(58,175),(59,176),(58,184),(50,186))
    c('c08880',(52,170),(55,171),(58,171))
    f('180c08',(43,181),(48,180),(52,183),(57,184),(59,183),(60,183),
      (60,186),(55,189),(49,189),(43,186))
    f('503830',(46,182),(49,181),(52,184),(57,185),(59,184),(59,186),(55,188),
      (50,187),(45,185))
    c('382820',(46,186),(51,187),(57,187))
    c('906450',(53,185),(55,186),(57,185))
    p('c08878',(56,186))
    back.paste(fore,(0,0),fore.getchannel('A'))
    c,p,f=brush(back)
    p('c08878',(49,165),(49,166),(50,167),(51,168),(51,169))
    c('684440',(50,173),(51,174),(51,176))
    p('906450',(50,174))
    return back

def paint(frames):
    new=[f.copy() for f in frames]
    # Whole-body translation is deliberately excluded. The trailing foot
    # stays in the air; only the load-bearing side shortens at heel strike.
    shifts={
        0:((9,48),(161,172),0,-4),
        1:((14,48),(161,176),0,-3),
        2:((20,51),(183,192),-2,-2),
        7:((47,83),(164,184),0,2),
    }
    for i,args in shifts.items():new[i]=slide(frames[i],*args)
    new[3]=swing(frames[3]);new[4]=crossing(frames[4]);new[5]=release(frames[5])
    marks=[
      [(24,179),(27,181),(31,181)],[(29,185),(33,186),(37,186)],
      [(33,190),(38,190),(42,190)],[(41,194),(46,194),(51,193)],
      [],[],[(54,188),(58,189),(62,189)],[(59,194),(63,194),(68,193)]
    ]
    for i,line in enumerate(marks):
        if not line:continue
        im=new[i];alpha=im.getchannel('A');c,p,_=brush(im)
        c('906450',*line);p('b48468',line[1])
        im.putalpha(alpha)
    return new

def make(blob):
    if sha(blob) in (BASE,R1):blob,_=northeast(blob)
    else:verify(sha(blob)==R2,'Expected original, R1 or R2 bank')
    before=inspect(blob)
    meta,block=before[KEY];raw=unpacked(meta,block)
    verify(meta==META and sha(b''.join(raw))==NW,'Unrecognized northwest walk')
    original=[un565(r,*meta[:2]) for r in raw]
    frames=paint(original)
    records=before.copy();records[KEY]=reblock(meta,frames)
    out=repack(records);after=inspect(out)
    verify(after==records and len(after)==24,'Failed bank readback')
    verify([k for k in before if before[k]!=after[k]]==[KEY] and after[KEY][0]==meta,
           'Changed another entry or metadata')
    decoded=[un565(r,*meta[:2]) for r in unpacked(*after[KEY])]
    info=[]
    for i,(a,b) in enumerate(zip(original,decoded)):
        diff=(np.asarray(a)!=np.asarray(b)).any(axis=2)
        y,x=np.where(diff)
        verify(not diff[:160].any() and len(y)>0,'Unexpected change outside leg')
        verify(not np.any(np.asarray(b)[-1,:,3]),'Unprotected bottom edge')
        verify(abs(np.count_nonzero(np.asarray(a)[...,3])-np.count_nonzero(np.asarray(b)[...,3]))<170,
               'Large silhouette change')
        info.append(dict(index=i,changed_px=len(y),first_changed_row=int(min(y)),
                         before_sole=sole(a,i),after_sole=sole(b,i)))
    return out,dict(before_sha256=sha(blob),after_sha256=sha(out),after_bytes=len(out),
        delta=len(out)-len(blob),untouched=23,actor=1,clip=8,shape=[96,201],anchor=[50,198],
        period_ms=100,count=8,keys=info)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('input',type=Path);p.add_argument('output',type=Path)
    a=p.parse_args()
    if a.output.exists() or a.output.is_symlink():p.error('Use a separate new path')
    out,report=make(a.input.read_bytes())
    a.output.parent.mkdir(parents=True,exist_ok=True)
    with a.output.open('xb') as f:f.write(out)
    verify(a.output.read_bytes()==out,'Disk readback failed')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
