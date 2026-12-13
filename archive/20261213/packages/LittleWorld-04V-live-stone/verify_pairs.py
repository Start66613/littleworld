#!/usr/bin/env python3
"""Check raw paired native 24-bit Windows BMPs. Reads only. No image editing."""
from pathlib import Path
import sys,struct
def decode(path):
 data=path.read_bytes()
 assert data[:2]==b'BM' and struct.unpack_from('<iiHH',data,18)==(1024,600,1,24)
 return memoryview(data)[struct.unpack_from('<I',data,10)[0]:]
def verify(folder,expect):
 surface=[]
 for key in ('a','b'):
  files=[Path(folder)/('fx-'+key+'-'+side+'.bmp') for side in ('before','after')]
  a,b=map(decode,files)
  puddle=[]; air=[]; illegal=[]; delta=0
  for offset in range(0,len(a),3):
   if a[offset:offset+3]==b[offset:offset+3]:continue
   x=(offset//3)%1024
   y=599-offset//3072
   if 700<=x<=827 and 436<=y<=547:
    puddle.append((x,y))
    delta+=sum(abs(a[i]-b[i]) for i in range(offset,offset+3))
   elif 688<=x<=875 and 0<=y<=240:
    air.append((x,y))
   else:illegal.append((x,y))
  assert not illegal,('Unexpected changes outside lamp and puddle',illegal[:8])
  if expect=='on':
   assert len(puddle)>=100 and len(puddle)<112*128
  elif expect=='off':
   assert not puddle and not air
  elif expect=='air':
   assert not puddle
  else:raise ValueError('Use on, off or air')
  surface.append(puddle)
  print('PASS',Path(folder).name,key,'puddle_px='+str(len(puddle)),'rain_px='+str(len(air)),
        'outside=0','brightness_abs_delta='+str(delta))
 if expect=='on':
  assert len(set(surface[0])^set(surface[1]))>60,'flat overlay, no phase change'
if __name__=='__main__':verify(sys.argv[1],sys.argv[2])
