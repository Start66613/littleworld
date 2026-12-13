import json
import itertools
from pathlib import Path
import numpy as np
from PIL import Image

def ensure(cond,detail):
    if not cond:raise ValueError(detail)

def audit(folder,period):
    before=folder/(period+'-control')
    after=folder/(period+'-r5')
    a=json.loads((before/'trace.json').read_text())
    b=json.loads((after/'trace.json').read_text())
    ensure(len(a)==len(b)==1100,'Expected 55 seconds at 20 Hz')
    clock=frames=images=reading=changed=px=unchanged=0
    windows={10:[],11:[],12:[]}
    handoff=[]
    keys=set()
    counter=np.zeros((272,228),dtype='u4')
    allowed=np.zeros((272,228),dtype=bool)
    # Absolute native pixels: x=836-52-722; y=418-210-183.
    allowed[25+30:25+88,62+23:62+105]=True
    allowed[25+88:25+126,62+89:62+105]=True
    for left,right in zip(a,b):
        i,ms,cam,room,phase,at,duration,kind,x,y,key,is_read,keep=right
        ensure(left[:10]+left[11:]==right[:10]+right[11:],('timing or movement',i))
        ensure(ms==50*(i+1),('bad clock',i))
        clock+=1
        if kind==11:
            ensure((cam,room,x,y)==(0,0,836,418),('unexpected camera',i))
            ensure(left[10]==0 and key==at//125%20,('key selection',i))
        else:
            ensure(left[10]==key,('unexpected phase',i))
        if kind in windows:windows[kind].append(ms)
        if not keep:continue
        name=f'{i:04}.png'
        p,q=[np.array(Image.open(d/name).convert('RGB')) for d in (before,after)]
        ensure(p.shape==q.shape==(272,228,3),('ROI size',i))
        diff=(p!=q).any(axis=2)
        images+=1
        if kind==11:
            reading+=1
            keys.add(key)
            ensure(not (diff & ~allowed).any(),('outside eye, fringe or braid',i))
            ensure(bool(diff.any())==(key not in (0,19)),('unexpected hold',i))
        else:
            ensure(not diff.any(),('outside reading',i))
        if i in (266,267,268,269,1017,1018,1019,1020):
            ensure(not diff.any(),('TAKE or PUT edge',i))
            handoff.append(i)
        if diff.any():changed+=1
        else:unchanged+=1
        counter+=diff
    ensure(keys==set(range(20)) and len(handoff)==8,'Coverage')
    ensure(counter[25+88:,:62+89].sum()==0 and not counter[25+126:].any(),'Book or foot')
    yy,xx=np.where(counter)
    return dict(time_of_day=period,clock_pairs=clock,roi_pairs=images,read_roi_pairs=reading,
        changed_pairs=changed,unchanged_pairs=unchanged,keys_seen=sorted(keys),
        all_rgb_deltas=int(counter.sum()),all_delta_bounds_inclusive=[int(xx.min()),int(yy.min()),int(xx.max()),int(yy.max())],
        hands_book_shoulders_outside_plait_delta=0,crown_lower_skirt_leg_shoe_and_shadow_delta=0,
        removed_or_added_frames=0,nonread_delta=0,
        boundary_unchanged_samples=handoff,roi_xywh=[722,183,228,272],
        timeline={k:[min(v),max(v),len(v)] for k,v in windows.items()})

if __name__=='__main__':
    import sys
    print(json.dumps([audit(Path(sys.argv[1]),h)for h in ('day','night')],indent=2))
