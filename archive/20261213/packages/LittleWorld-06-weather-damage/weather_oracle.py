#!/usr/bin/env python3
"""Byte-for-byte equal RGB565 frame outputs with an optional full-refresh oracle."""
import os,sys,tempfile,subprocess,hashlib
from pathlib import Path
from contextlib import ExitStack
def compare(binaries):
 with ExitStack() as stack:
  jobs=[];digests=[];mismatches=[]
  for exe in binaries:
   exe=Path(exe).resolve()
   d=stack.enter_context(tempfile.TemporaryDirectory(prefix='lw-pixel-audit-'))
   env={k:v for k,v in os.environ.items() if not k.startswith(('LW_ART_','LW_HOST_FULL_'))}
   env['LW_ART_WEATHER_ORACLE']='1'
   if len(binaries)==3 and len(jobs)==2:env['LW_HOST_FULL_REFR']='1'
   cmd=[str(exe),'--life-check','-',d,'35','1','61212','71','10','0']
   jobs.append(stack.enter_context(subprocess.Popen(cmd,env=env,stdout=subprocess.PIPE)))
   digests.append(hashlib.sha256())
  for i in range(360):
   raw=[job.stdout.read(1024*600*2) for job in jobs]
   assert all(len(r)==1024*600*2 for r in raw),(i,list(map(len,raw)),[j.poll() for j in jobs],raw[0][:80])
   for j,r in enumerate(raw):
    digests[j].update(r)
    if j and r!=raw[0]:
     mismatch=next(k for k,v in enumerate(r) if v!=raw[0][k])//2
     mismatches.append((i,j,mismatch%1024,mismatch//1024))
  for i,j in enumerate(jobs):
   assert j.stdout.read()==b'' and j.wait(timeout=5)==0,j.returncode
   print('source',binaries[i],'forced_full='+str(i==2),digests[i].hexdigest())
  print('360 frames, 221184000 RGB565 pixels per build. Mismatched frames:',len(mismatches),'examples',mismatches[:12])
  assert not mismatches
if __name__=='__main__':compare(sys.argv[1:])
