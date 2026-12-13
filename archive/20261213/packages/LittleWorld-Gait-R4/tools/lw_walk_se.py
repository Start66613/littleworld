#!/usr/bin/env python3
"""Little World R4: southeast footfall, stance arcs, crossing and heel detail.
Cumulative native bank transformer only. No gameplay or timing changes.
"""
import argparse, json
from pathlib import Path
import numpy as np
from PIL import Image
from lw_actor_ink import BASE,brush,inspect,reblock,repack,sha,un565,unpacked,verify
from lw_walk_ne import R1,slide
from lw_walk_nw import R2,make as northwest
R3='b8f522a2be236a784736ca14d753e9840fb50e858cbe4fcfb45f66ec1fe51415'
SE='797b6d15d81795d35d79c15d368ce7cf5a2e5a12054b859796513054e7aa7c87'
KEY=(1,7)
META=(94,202,48,201,8,100)
ROIS=((45,82),(36,72),(24,56),(13,56),(56,93),(49,85),(46,77),None)

def sole(im,i):
    if ROIS[i] is None:return None
    left,right=ROIS[i]
    y,x=np.where(np.asarray(im)[170:,left:right,3]>=128)
    x=x+left;y=y+170
    bottom=int(y.max())
    centers=[float(x[y==k].mean()) for k in range(bottom-2,bottom+1)]
    return [round(centers[-1],2),bottom,float(np.median(centers))]

def reveal(src):
    """Second pose: half-hidden trailing shoe. Preserve its sock and tiny welt."""
    a=np.array(src)
    y,x=np.indices(a.shape[:2])
    # Extract the raised heel at the left of the vertical shin.
    near=(y>=161)&(x>=38)&(y<186)
    fore=a.copy();fore[(y>=161)&(y<186)&~near]=0
    fore=slide(Image.fromarray(fore),(36,77),(162,183),2,-1)
    rear=Image.new('RGBA',src.size)
    c,p,f=brush(rear)
    f('281818',(36,161),(42,160),(47,169),(45,181),(39,185),(36,185),
      (33,182),(31,177),(30,170),(31,166),(34,164))
    f('503830',(36,163),(41,165),(43,178),(39,183),(36,183),(34,181),
      (32,175),(32,169))
    f('382820',(32,171),(35,174),(37,179),(40,181),(39,183),(36,183),
      (34,181),(33,177))
    f('d8b8b0',(35,164),(37,163),(41,166),(42,173),(38,175),(35,172))
    c('b48878',(35,165),(37,166),(40,166))
    f('f0dcd8',(36,167),(38,168),(41,168),(42,173),(39,174),(36,172))
    c('180c08',(34,170),(36,174),(37,175),(40,176))
    c('906450',(34,176),(35,178),(37,180),(39,180))
    p('b48468',(35,177),(35,178))
    rear.paste(fore,(0,0),fore.getchannel('A'))
    return rear

def pass_front(src):
    """Third pose: let the front leg slide in front, not through the far toes."""
    a=np.array(src)
    y,x=np.indices(a.shape[:2])
    boundary=np.array([48,48,48,48,48,48,48,47,47,47,47,47,47,
                       46,46,46,46,46,46,46,46,46,46,46,46,46,46])
    near=(y>=160)&((y>=187)|(x<=boundary[(y-160).clip(0,len(boundary)-1)]))
    front=np.zeros_like(a);front[near]=a[near]
    fore=slide(Image.fromarray(front),(24,63),(160,182),4,-2)
    a[near]=0
    back=Image.fromarray(a)
    back.paste(fore,(0,0),fore.getchannel('A'))
    return back

def transfer(src):
    """K6: front heel crosses over the returning support ankle."""
    a=np.array(src)
    y,x=np.indices(a.shape[:2])
    boundary=np.array([54,52,51,50,49,47,46,45,44,44,44,44,45,45,46,46,
                       46,46,45,45,44,42,38])
    near=(y>=169)&(y<192)&(x<=boundary[(y-169).clip(0,len(boundary)-1)])
    front=np.zeros_like(a);front[near]=a[near]
    a[near]=0
    back=Image.fromarray(a)
    c,p,f=brush(back)
    f('281818',(43,174),(49,174),(51,181),(51,192),(47,195),(43,194),(42,186))
    f('e8c8c0',(43,175),(49,175),(51,179),(51,187),(46,187),(44,184))
    f('f0dcd8',(46,178),(51,179),(51,187),(47,187),(45,184))
    f('503830',(44,185),(46,187),(51,190),(52,194),(47,194),(44,191))
    back=slide(back,(34,78),(169,186),4,-2)
    fore=Image.fromarray(front)
    back.paste(fore,(0,0),fore.getchannel('A'))
    return back

def exchange(src):
    """Last crossing: maintain the line between the two brown loafers."""
    a=np.array(src)
    y,x=np.indices(a.shape[:2])
    edge=np.array([43,43,44,44,45,45,45,45,45,45,45,45,44,44,44,44,44,
                   44,44,44,44,43,43,42,42,42,42,42,43,43,44,45,46,47,48,
                   50,51,52])
    near=(y>=160)&(x>=edge[(y-160).clip(0,len(edge)-1)])
    fg=np.zeros_like(a);fg[near]=a[near]
    fore=slide(Image.fromarray(fg),(37,81),(160,182),4,0)
    a[near]=0
    back=Image.fromarray(a)
    c,p,f=brush(back)
    f('382820',(40,164),(45,164),(49,170),(50,179),(51,188),(52,193),
      (48,195),(41,195),(38,187))
    f('e8b8a0',(40,164),(44,164),(48,170),(46,174),(40,173))
    f('e8c8c0',(39,173),(47,173),(48,180),(47,186),(39,186),(37,182))
    f('f0dcd8',(40,176),(46,176),(47,182),(45,185),(40,185),(38,182))
    c('b48878',(37,173),(40,174),(46,174))
    f('281818',(36,185),(40,185),(43,182),(49,183),(51,190),(49,194),
      (40,194),(36,190))
    f('503830',(36,186),(40,186),(44,183),(48,184),(49,190),(47,192),
      (39,192),(36,190))
    f('f0dcd8',(41,187),(45,185),(47,185),(48,187),(45,189),(42,189))
    c('906450',(35,189),(39,191),(42,191),(44,190))
    p('b48468',(39,191))
    back=slide(back,(26,59),(162,183),3,-4)
    back.paste(fore,(0,0),fore.getchannel('A'))
    return back

def paint(frames):
    new=[f.copy() for f in frames]
    new[0]=slide(frames[0],(43,83),(170,186),-5,-1)
    new[1]=reveal(frames[1])
    new[2]=pass_front(frames[2])
    new[3]=slide(frames[3],(10,56),(158,184),12,-1)
    new[4]=slide(slide(frames[4],(4,47),(162,177),10,0),(46,93),(162,181),-6,1)
    new[5]=slide(frames[5],(50,82),(170,186),1,-2)
    new[6]=transfer(frames[6])
    new[7]=exchange(frames[7])
    return finish(new)

def edge(im,start,profile,side):
    """Ink the outer stair steps directly. Side +1 means a left silhouette."""
    c,p,_=brush(im)
    for k,n in enumerate(profile):
        y=start+k
        x=n-side
        if im.getpixel((x,y))[3]:im.putpixel((x,y),(0,0,0,0))
        p('281818' if side==1 else '382820',(n,y))
        # The second line is shaded leather/skin, not a double black outline.
        u=n+side
        if im.getpixel((u,y))[0]<=56:p('784c40' if side==1 else '906450',(u,y))

def finish(new):
    edge(new[0],172,[44]*7+[45]*5+[46]*2,1)
    edge(new[0],172,[62]*8+[63]*6,-1)
    edge(new[3],160,[24]*5+[25]*6+[26]*4+[27]*4,1)
    edge(new[3],160,[45]*5+[44]*7+[43]*7,-1)
    edge(new[4],163,[18]*5+[17]*9+[18]*3,1)
    edge(new[4],163,[41]*2+[40]*2+[39]*6+[38]*5+[37]*2,-1)
    edge(new[4],163,[51]*3+[52]*3+[53]*7+[54]*5,1)
    edge(new[4],163,[73]*9+[72]*7+[73]*4,-1)
    c,p,_=brush(new[2])
    c('281818',(49,184),(52,185),(54,187),(55,190))
    c('503830',(53,182),(56,182),(57,181))
    p('906450',(55,182),(56,182))
    c,p,_=brush(new[3])
    p('e8c8c0',(26,164),(27,168))
    c('784c40',(43,178),(43,180),(44,181))
    c,p,_=brush(new[6])
    c('382820',(49,174),(51,172),(54,171))
    p('281818',(46,188),(46,189))
    c('281818',(49,173),(46,175),(46,178),(47,181),(47,185),(46,187))
    c('784c40',(48,179),(49,182),(49,184),(48,186))
    c('382820',(47,188),(48,189),(49,190))
    c,p,_=brush(new[7])
    p('b48878',(44,163))
    c('503830',(45,163),(46,165),(47,168),(47,173))
    c('e8c8c0',(37,173),(41,174),(45,174))
    c('f0dcd8',(37,175),(41,176),(44,176))
    c('301818',(46,180),(46,184),(47,186),(49,188),(51,190))
    # Reflections follow the curved uppers and stay off the silhouette.
    lines=[[(60,195),(64,194),(67,193)],[(56,194),(60,194),(63,193)],
           [(44,193),(48,193),(52,192)],[(39,190),(44,191),(48,190)],
           [(72,195),(77,194),(80,193)],[(65,193),(70,193),(73,192)],
           [(60,192),(65,192),(67,191)],[(58,192),(63,192),(66,191)]]
    for im,pts in zip(new,lines):
        c,p,_=brush(im);alpha=im.getchannel('A')
        c('906450',*pts);p('b48468',pts[1]);im.putalpha(alpha)
    return new

def make(blob):
    if sha(blob) in (BASE,R1,R2):blob,_=northwest(blob)
    else:verify(sha(blob)==R3,'Expected original, R1, R2 or R3 bank')
    before=inspect(blob)
    meta,block=before[KEY];raw=unpacked(meta,block)
    verify(meta==META and sha(b''.join(raw))==SE,'Unrecognized southeast walk')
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
        bottom=np.where(np.asarray(b)[...,3]>127)[0].max()
        verify(196<=bottom<=200,'Toe no longer sits in the existing shadow')
        if i<7:verify(196<=sole(b,i)[1]<=200,'Planted shoe outside contact range')
        info.append(dict(index=i,changed_px=len(y),first_changed_row=int(min(y)),
                         before_sole=sole(a,i),after_sole=sole(b,i)))
    return out,dict(before_sha256=sha(blob),after_sha256=sha(out),after_bytes=len(out),
        delta=len(out)-len(blob),untouched=23,actor=1,clip=7,shape=[94,202],anchor=[48,201],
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
