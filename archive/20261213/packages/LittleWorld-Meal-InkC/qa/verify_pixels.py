#!/usr/bin/env python3
"""Read-only replay of raw MEAL_QA diagnostics. Inputs are independently generated offline runs.
Invoke after applying the production patch and TEST-ONLY camera patch to a temporary host checkout.
"""
import sys, argparse, json, itertools, hashlib, numpy as np
from pathlib import Path
from functools import lru_cache
import runpy
p=argparse.ArgumentParser()
p.add_argument('ink',type=Path,help='Directory holding tools/lw_meal_poses.py')
p.add_argument('control',type=Path,help='Control directory with camera.log and meal-frames.rgb565')
p.add_argument('candidate',type=Path,help='Candidate directory with camera.log and meal-frames.rgb565')
args=p.parse_args()
study=Path('.')
def mlog(tag):
 lines=(tag/'camera.log').read_text('utf8',errors='ignore').splitlines()
 trace=[[int(z) for z in line.split(',')[1:]]for line in lines if line.startswith('MEAL_QA,')]
 assert trace and all(len(x)==51 for x in trace)
 return dict(trace=trace)
def mframes(tag):
 rows=mlog(tag)['trace']
 with (tag/'meal-frames.rgb565').open('rb')as inp:
  for i,r in enumerate(rows):
   if r[10]:
    data=inp.read(332*252*2);assert len(data)==332*252*2
    yield i,r,np.frombuffer(data,dtype='<u2').reshape((252,332))
  assert not inp.read(1)
def mkey(row,a):
 j=15+17*a
 if row[j+3]:return min(31,row[j+4]*32//5300)
 return -1

from functools import lru_cache
import runpy
def validate_motion(tag,old,art):
 T=mlog(tag)['trace'];B=mlog(old)['trace']
 ink=runpy.run_path(str(study/art/'lw_meal_poses.py'))['build_meal']()[1]
 src=runpy.run_path(str(study/art/'lw_meal_poses.py'))
 result={'scene':'candidate','control':'baseline','rows':len(T),'events':[],'capture':[]}
 assert len(T)==len(B)
 assert all(p[2:11]+p[14:49]==q[2:11]+q[14:49]for p,q in zip(T,B))
 for t in [B,T]:
  cols=[r for r in t if r[10]]
  offsets=[i[0]-j[0] for i,j in zip(T,B)]
  entry={'first':cols[0][0],'last':cols[-1][0],'samples':len(cols),'wall_us':np.percentile([x[11]for x in cols],[50,95,99,100]).round(2).tolist(),
    'flush_pixels':sum(x[12] for x in cols),'flush_calls':sum(x[13]for x in cols),'new_misses':cols[-1][14]-cols[0][14],
    'flushed':sum(x[12]>0 for x in cols)}
  result['capture'].append(entry)
 result['startup_ms']=[min(offsets),max(offsets)]
 result['overlap']=sum(r[18] and r[35]for r in T)
 result['world_end']=[T[-1][2],T[-1][6],T[-1][30],T[-1][47]]
 for a,j in [(0,15),(1,32)]:
  for r in T:
   on=mkey(r,a)
   if on>=0:
    assert r[j+6]==r[j+7] and r[j+8]==r[j+9]==0
    assert r[j+13:j+15]==[(643,754)[a],527]
   expect=-1 if on<0 else ink['key'][a][r[j+15]==1][on]
   assert expect==r[49+a]
   assert r[10] or on<0
  for p in [3,2,1]:
   seq=[(i,r)for i,r in enumerate(T)if r[j+3]and r[j+15]==p]
   i0,s0=seq[0];i1,s1=seq[-1]
   sr=T[i1+1]
   assert len(seq)==107 and [r[j+4] for i,r in seq]==list(range(0,5301,50))
   assert [r[0] for i,r in seq]==list(range(s0[0],s0[0]+5301,50))
   assert sorted(set(mkey(r,a) for i,r in seq))==list(range(32))
   assert all(i1==i0+106 and r[j+15]==p for i,r in seq)
   assert sr[j+15]==p-1
   result['events'].append(dict(actor=a,remaining=p,consumed_to=sr[j+15],samples=len(seq),keys=32,start_ms=s0[0],hold_ms=s1[0],decrement_ms=sr[0],world_s=s0[2],phase_end=s1[j+4]))
 @lru_cache(maxsize=None)
 def mask(a,k,p,soup):
  return np.array(src['cel'](a,k,soup,p==1).getchannel('A'))>0
 unplanned=0;diff_n=0;idle=0;contact=[];bounds=[];no_wrist=[];no_cup=[];near_edge=[];lo=1e9;hi=0;eyes=0;shoulder=0;samples=0
 for (i,r,f),(j,s,q) in zip(mframes(old),mframes(tag)):
  assert i==j
  samples+=1
  diff=f!=q;diff_n+=int(diff.sum())
  allowed=np.zeros_like(diff)
  for a,(x0,y0)in enumerate(src['ORIGIN']):
   k=mkey(s,a);p=s[30+17*a];recipe=s[7]
   x,y=x0-536,y0-277
   here=diff[y:y+104,x:x+72]
   if k<0:
    assert not here.any(),('inactive',i,a)
    idle+=1
    continue
   im=mask(a,k,p,recipe)
   allowed[y:y+104,x:x+72]|=im
   assert here.any()
   assert (here&~im).sum()==0,('outside shape',i,a,k,int((here&~im).sum()))
   yy,xx=np.where(im)
   bounds.append([int(xx.min()+x0),int(yy.min()+y0),int(xx.max()+x0),int(yy.max()+y0)])
   (px,py),(hx,hy),(ex,ey),base,sign=src['anchors'](a,k,p==1)
   if k in (0,31):py=453;hy=445
   def block(ax,ay,dx,dy):
    return int(diff[ay-277-dy:ay-277+dy+1,ax-536-dx:ax-536+dx+1].sum())
   if k not in (0,31):
    length=((px-hx)**2+(py-hy)**2)**.5
    err=abs(length-(21-a));lo=min(lo,length);hi=max(hi,err)
    if block(hx,hy,4,4)<40:no_wrist.append((i,a,k))
   if block(px,py,4,1)<9:no_cup.append((i,a,k))
   if k in src['DIP']:
    assert abs(px-(641,756)[a])<=1 and py==457+int(p==1)
    assert block(px,py,4,1)>=9
    contact.append((i,a,k,p))
   for ty in range(441,461):
    tx=np.flatnonzero(here[ty-y0,:])+x0
    if len(tx):
     dist=min(int(tx.min())-(579-(ty-441)*19//34),826+(ty-441)*27//34-int(tx.max()))
     near_edge.append(dist)
     assert dist>0
  unplanned+=int((diff&~allowed).sum())
  assert not np.any(diff[461-277:,:])
  assert not np.any(diff[:361-277,:])
 assert not unplanned and not no_wrist and not no_cup,(no_wrist[:10],no_cup[:10])
 result['image_check']=dict(native_frames=samples,changed=diff_n,off_alpha=unplanned,idle_comparisons=idle,contact_samples=len(contact),min_side_clearance_px=min(near_edge),max_grip_dist_error=round(hi,3),outside_alpha=0,wrong_hand=len(no_wrist),faded_cup=len(no_cup),rect=[min(v[0]for v in bounds),min(v[1]for v in bounds),max(v[2]for v in bounds),max(v[3]for v in bounds)])
 return result

if __name__=='__main__':
 print(json.dumps(validate_motion(args.candidate,args.control,args.ink),indent=2))
