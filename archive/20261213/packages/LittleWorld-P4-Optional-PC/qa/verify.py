#!/usr/bin/env python3
"""Verify identical clocks/states, the two alpha masks and the wake/stride seam."""
import argparse,json,struct
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from lw_build_wake_coda import sha,PACKED,unpack_rows
import numpy as np
from PIL import Image

def check(condition,msg):
    if not condition:raise ValueError(msg)

def validate(original,preview,idlefile,artfile):
    def read(path,kind):
        return json.loads((path/(kind+'.json')).read_text('utf-8'))
    a,b=read(original,'samples'),read(preview,'samples')
    check(a==b,'Timing or state mismatch')
    aa,bb=read(original,'draw'),read(preview,'draw')
    def rgba(raw):
        fmt,w,h,x,y,n,ms=struct.unpack_from('<4s6H',raw)
        check(fmt==b'LCB1' and n==16 and ms==125 and len(raw)==16+6*n*w*h,'Bad clip')
        pixels=np.frombuffer(raw,np.uint8,offset=16).reshape(n,6*h*w)
        data=pixels[:,2*h*w:3*h*w].reshape(n,h,w)
        masks=np.zeros((n,167,263),np.uint8)
        masks[:,y-300:y-300+h,x-721:x-721+w]=data
        return masks
    idle=rgba(idlefile.read_bytes())
    check(sha(artfile.read_bytes())==PACKED,'Unknown clip')
    wake=rgba(unpack_rows(artfile.read_bytes()))
    def shot(tag,i):
        return np.asarray(Image.open(tag/f'{i:04}.png')).astype('i2')
    def changes(x,y):
        d=np.abs(x-y)
        return dict(pixels=int((d>0).any(2).sum()),rgb_abs_delta=int(d.sum()),max_channel=int(d.max()))
    def bbox(alpha):
        q,p=np.where(alpha>=128)
        return list(map(int,[p.min()+721,q.min()+300,p.max()+721,q.max()+300]))
    def current(trace,age):
        mark=[r for r in trace if r[3]<=age]
        return (mark[-1][1],mark[-1][-1]) if mark else (-1,-1)
    rows=[];keys={};bad=0
    for i,t,phase,age,auth,xf,xt,l,duration,rng in a:
        A,B=shot(original,i),shot(preview,i)
        fields=[-1,-1]
        diff=(A!=B).any(2)
        outside=0
        if phase==4:
            ka,j=current(aa,age);kb,k=current(bb,age)
            check(ka==-1,'unexpected baseline wake')
            fields=[j,kb]
            if kb>=0:
                check(k==kb,'unexpected key')
                union=(idle[j]>0)|(wake[kb]>0)
                outside=int((diff&~union).sum())
                if k not in keys:
                    m=wake[kb]>=128
                    value=B[m]@np.array([.2126,.7152,.0722])
                    keys[k]=dict(key=k,bounds=bbox(wake[k]),first_index=i,mean_y=round(float(value.mean()),2),
                          p95_y=round(float(np.percentile(value,95)),2),red_sat_pct=round(float((B[m][:,0]==255).mean()*100),3))
            else:outside=int(diff.sum())
        elif diff.any():outside=int(diff.sum())
        rows.append([i,t,phase,age,*fields,int(diff.sum()),outside])
        bad+=outside
    check(list(keys)==list(range(16)),'Lost wake cels')
    check(not bad,'Different outside masks')
    j=next(r[0]for r in a if r[2]==5)
    trans=[changes(shot(t,j-1),shot(t,j)) for t in (original,preview)]
    nt=sum(r[6]>0 for r in rows)
    return dict(roi=[721,300,984,467],paired=len(rows),identical_actor_state=len(rows),changed=nt,
                equal=len(rows)-nt,outside_alpha_delta=bad,switch_index=j,
                switch_before=trans[0],switch_after=trans[1],keys=list(keys.values()),
                columns=['index','virtual_ms','state','age_ms','idle_key','wake_key','delta_px','outside_union'],
                frames=rows)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('baseline_crops',type=Path,help='Unmodified player with camera trace')
    p.add_argument('trial_crops',type=Path,help='Experimental player with an independent LCW1 clip')
    p.add_argument('original_idle',type=Path)
    p.add_argument('study_clip',type=Path)
    a=p.parse_args()
    print(json.dumps(validate(a.baseline_crops,a.trial_crops,a.original_idle,a.study_clip),indent=2))
if __name__=='__main__':main()
