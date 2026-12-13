#!/usr/bin/env python3
"""Alternating four-room V6 perf tours. All raw samples kept; no captures in measured windows.
Pass paths to the two audit builds, a fresh neutral test card with original empty plates, and an output folder."""
import os,sys,subprocess,tempfile,shutil,csv
from pathlib import Path
from statistics import median
old,new,card,dest=map(lambda s:Path(s).resolve(),sys.argv[1:5])
repeat=int(sys.argv[5]) if len(sys.argv)>5 else 3
dest.mkdir(parents=True,exist_ok=False)
cases=[('snow',71,10),('storm',95,20),('rain',61,21),('wet',61,14),('night',0,21),('day',0,12)]
env={k:v for k,v in os.environ.items() if not k.startswith(('LW_ART_','LW_HOST_FULL','LW_TEST_'))}
env['LW_ART_TRACE']='perf'
def run(exe,variant,name,wmo,hour,n):
 label=f'{name}-{variant}-{n}'
 d=dest/label
 d.mkdir()
 with tempfile.TemporaryDirectory(prefix='art-damage-') as tmp:
  out=Path(tmp)/'fresh'
  r=subprocess.run([str(exe),'--life-check',str(card),str(out),'35','1','61212',str(wmo),str(hour),'0'],env=env,
                   stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
  (d/'console.log').write_text(r.stdout)
  assert r.returncode==0 and 'PASS native art tour' in r.stdout,(label,r.returncode,r.stdout[-200:])
  for fn in out.glob('*.csv'):shutil.copyfile(fn,d/fn.name)
  s=next(x for x in csv.DictReader((d/'performance.csv').open()) if x['room']=='yard')
  rows=[x for x in csv.DictReader((d/'frames.csv').open()) if x['room']=='yard']
  assert len(rows)==int(s['frames']) and int(s['simulated_ms'])==4000
  assert sum(int(x['pixels']) for x in rows)==int(s['pixels'])
  assert sum(int(x['pixels'])>=614400 for x in rows)==int(s['full_frames'])
  return {k:float(v) for k,v in s.items() if k not in ('room','mode')}
total={}
for name,wmo,hr in cases:
 data={'old':[],'new':[]}
 for n in range(repeat):
  pair=[('old',old),('new',new)]
  for tag,exe in (pair if n%2==0 else pair[::-1]):data[tag].append(run(exe,tag,name,wmo,hr,n))
 for tag,rs in data.items():
  print(name,tag, 'frames='+str(sum(int(x['frames']) for x in rs)), 'full='+str([int(x['full_frames']) for x in rs]),
   'px='+str([int(x['pixels']) for x in rs]),
   'median_px='+str(int(median(x['pixels'] for x in rs))),
   'median_render_ms=%.2f'%(median(x['total_us'] for x in rs)/1000.0),
   'median_cpu_ms=%.2f'%median(x['cpu_ms'] for x in rs),'max_frame_us='+str(int(max(x['max_us'] for x in rs))),flush=True)
print('PASS',2*repeat*len(cases),'4-second V6 tours, one row per refresh, wall-time isolated from screenshots')
