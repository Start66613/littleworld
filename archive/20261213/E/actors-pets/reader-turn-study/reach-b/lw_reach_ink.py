#!/usr/bin/env python3
"""Original motion artwork for Little World's existing character set.
Coordinates describe the original poses to borrow at runtime; no actor pictures here.
"""
from PIL import Image,ImageDraw

class Frame:
 def __init__(self):
  self.draw=Image.new('RGBA',(132,210))
  self.d=ImageDraw.Draw(self.draw)
  self.ops=[]
 def part(self,src,left,top,w,h,dx=0,dy=0):
  self.ops.append((*src,left,top,w,h,dx,dy))
 def stripe(self,src,parts,x=0):
  for start,end,sx,sy in parts:
   self.part(src,0,start-sy,132,end-start,sx+x,sy)
 def col(self,p):return '#'+p if p else (0,0,0,0)
 def line(self,p,*xy,w=1):self.d.line(xy,fill=self.col(p),width=w,joint='curve')
 def poly(self,p,*xy):self.d.polygon(xy,fill=self.col(p))
 def dot(self,p,x,y):self.d.point((x,y),fill=self.col(p))
 def oval(self,p,x,y,rx,ry):self.d.ellipse((x-rx,y-ry,x+rx,y+ry),fill=self.col(p))
 def erase(self,*xy):
  self.d.polygon(xy,fill='#010101')
def cloth_book(t,k):
 # A slightly gilt linen binding; when pulled out, the foreshortened cover
 # broadens and the top paper edge turns to the viewer for the next key.
 x,y,sp,face,skew,edge,tilt={
  0:(118,124,8,5,-2,2,0),
  6:(116,123,8,6,-1,2,0),
  7:(109,119,7,12,1,3,-1),
  8:(104,113,6,17,3,5,-4),
 }[k]
 z=x+sp;r=z+face
 v=y+skew;h=29
 q=x+tilt;w=z+tilt;u=r+tilt
 # Cloth, gold tooling and the groove between the spine and the board.
 t.poly('302923',(x,y),(z,y+1),(r,v),(u,v+h),(w,y+h+1),(q,y+h))
 t.poly('374d40',(x+1,y+1),(z-1,y+2),(w-1,y+h),(q+1,y+h-1))
 t.poly('304b40',(z,y+1),(r-1,v+1),(u-1,v+h-1),(w,y+h))
 t.line('536447',(x+1,y+2),(q+1,y+h-2))
 t.line('2c352d',(z-1,y+2),(w-1,y+h-1))
 for j in (3,5,24,26):
  dx=round(j*tilt/29)
  t.line('9a824b' if j in (3,24)else'87713c',(x+1+dx,y+j),(z-2+dx,y+j+1))
 p=x+sp//2
 t.line('a28a49',(p-1,y+9),(p+1,y+11),(p-1,y+13))
 t.line('80673b',(p-1,y+14),(p-1,y+19))
 if face>=10:
  t.line('637045',(z+2,y+3),(r-2,v+3),(u-2,v+h-3),(w+2,y+h-2))
  m=(z+r)//2+tilt//3;n=(y+v)//2+12
  t.line('a98e4f',(m-2,n+2),(m-1,n-1),(m+1,n-3),(m+3,n-2),(m+1,n),(m-2,n+2))
  t.line('88773e',(m-4,n+4),(m-1,n+1))
 else:
  t.line('4a5537',(z+1,y+3),(r-1,v+3),(u-1,v+h-2),(w+1,y+h-2))
 # Top edge; don't blow out the tiny rear corner.
 t.poly('463c2c',(x,y),(x+edge+1,y-edge),(z+1,y-edge),(r,v-2),(r,v),(z,y+1))
 t.poly('d1b98d',(x+2,y),(x+edge+1,y-edge+1),(z+1,y-edge+1),(r-1,v-1),(z,y))
 t.line('f4e2bd',(x+2,y),(z,y),(r-2,v-1))
 if k==8:
  t.line('b7a471',(x+4,y-1),(z,y-2),(r-2,v-2))
  t.line('f7e7c5',(x+6,y-3),(z,y-3),(r-3,v-2))

def shelf_tile():
 t=Frame()
 cloth_book(t,0)
 return t.draw.crop((116,118,152,158))

def grip(t,x,y,fingers):
 # Outer palm over the ridge. Keep the thumb on the outer face both
 # before and after the shelf swaps to its empty state.
 t.poly('63392a',(x-6,y-2),(x-3,y-5),(x+2,y-6),(x+4,y-4),
        (x+5,y-4),(x+6,y-2),(x+6,y+1),(x+4,y+4),(x,y+5),(x-5,y+5))
 t.poly('d9967c',(x-6,y-1),(x-3,y-4),(x+2,y-5),(x+4,y-3),
        (x+5,y-3),(x+5,y+1),(x+3,y+3),(x,y+4),(x-5,y+4))
 t.poly('f7d1bf',(x-7,y-2),(x-3,y-4),(x+2,y-5),(x+4,y-3),
        (x+5,y-2),(x+4,y+1),(x+1,y+3),(x-4,y+3),(x-6,y+2))
 t.line('fce0d4',(x-4,y-3),(x+1,y-4),(x+3,y-3))
 if fingers:
  t.line('e09d7f',(x-2,y-1),(x+1,y-2),(x+3,y-2))
  t.line('e7ae95',(x+2,y),(x+4,y-1))
  t.dot('e7ae95',x+3,y+2)
  t.line('f5c5a4',(x+1,y+2),(x+2,y+2))
 else:
  t.line('edae91',(x+1,y-1),(x+3,y-2))

def stretch(t,k,px,py,dx,dy):
 x,y=86+dx,128+dy
 mx,my={4:(95,137),5:(100,135),6:(100,136),7:(98,136),8:(94,132)}[k]
 t.poly('794b43',(x-4,y-5),(x+3,y-6),(mx+1,my-6),(px-2,py-5),
        (px,py+4),(mx,my+6),(mx-4,my+5),(x-6,y+5))
 t.poly('d59479',(x-4,y-4),(x+2,y-5),(mx+1,my-5),(px-2,py-4),
        (px-1,py+3),(mx,my+5),(mx-4,my+4),(x-5,y+5))
 t.poly('f3cdbc',(x-4,y-4),(x+2,y-4),(mx+1,my-5),(px-2,py-4),
        (px-2,py+2),(mx,my+4),(mx-4,my+3),(x-4,y+4))
 t.line('eab3a4',(x+1,y-4),(x-2,y+1),(x-5,y+3))
 t.line('edbdad',(x+2,y-3),(mx-2,my-4),(mx+1,my-4))
 t.line('f8d7c9',(mx,my+3),(px-6,py+2))
 t.line('e9af96',(mx-3,my+4),(mx,my+4))
 t.line('b57865',(x-5,y+4),(x-2,y+2),(x+1,y-1),(x+3,y-5))
 t.line('f6b5ac',(x-6,y+3),(x-3,y+1),(x,y-2),(x+2,y-5))
 t.line('fff0df',(x-6,y+1),(x-4,y),(x-1,y-3),(x,y-5))
 t.line('e4a58d',(x-3,y+4),(x-1,y+3),(x+2,y-1))
 t.line('eabbab',(mx-5,my+2),(mx-2,my+3),(mx,my+3))
 t.line('fae1d1',(mx-1,my-4),(mx+2,my-4))
 t.dot('e9bbab',mx-4,my+1)

def reach(k):
 t=Frame()
 if k==0:
  t.part((0,7),0,0,132,210)
 elif k==1:
  t.stripe((7,2),[(0,105,-1,3),(105,154,-1,2),(154,170,-2,2),(170,210,-2,3)])
  # The far-ear flower and ribbon are still visible for one exposure.
  t.oval('2b2222',89,101,5,9)
  t.oval('36332f',89,100,4,7)
  t.line('4d4640',(87,98),(91,102),(90,106))
  t.line('995147',(86,94),(91,96),(94,94),w=3)
  t.line('e89d8c',(87,94),(92,95))
  t.oval('c28277',93,86,5,7)
  t.oval('eeafa4',96,84,4,7)
  t.oval('fadccf',94,84,5,6)
  t.oval('ffecdf',96,83,3,5)
  t.oval('f1bcb2',98,78,2,4)
  t.oval('f7c3bc',93,78,2,4)
  t.oval('fff0e3',93,79,2,3)
  t.oval('ffebde',98,78,1,3)
  t.dot('a0655f',94,83)
  t.dot('a0655f',98,83)
  t.dot('c68c7c',96,85)
  t.line('f9aea5',(92,85),(93,85))
  t.line('f9aea5',(98,85),(99,85))
 elif k==2:
  t.stripe((4,2),[(0,104,0,4),(104,138,0,3),(138,160,0,1),(160,210,0,0)])
 elif k==3:
  t.stripe((8,2),[(0,104,2,1),(104,139,2,0),(139,165,1,0)])
  t.part((10,0),30,165,55,45)
 elif 4<=k<=8:
  dx,dy={4:(2,0),5:(4,1),6:(5,2),7:(3,2),8:(1,1)}[k]
  t.stripe((10,9),[(0,100,dx,dy),(100,135,dx,dy),(135,148,dx//2,dy//2),(148,160,1,0),(160,210,0,0)])
  t.erase((91+dx,100+dy),(131,100+dy),(131,143+dy),(90+dx,143+dy),(88+dx,137+dy),(80+dx,137+dy),(80+dx,132+dy),(86+dx,126+dy),(88+dx,122+dy))
  px,py={4:(104,143),5:(118,140),6:(118,139),7:(112,137),8:(106,132)}[k]
  stretch(t,k,px,py,dx,dy)
  if k>=6:cloth_book(t,k)
  grip(t,px,py,k>=5)
 else:raise ValueError(k)
 return t

from pathlib import Path
import hashlib
import lz4.block

# Frame geometry only. No source pixels are distributed in this tool.
META={0:(100,198,51,198),4:(90,203,44,203),7:(94,202,48,201),
      8:(96,201,50,198),10:(130,196,50,196)}
def emit_ink():
    cuts=[];steps=[];blocks=bytearray()
    palette={0:0}
    for k in range(10):
        t=reach(k) if k<9 else Frame()
        first=len(cuts)
        for kind,frame,x,y,w,h,dx,dy in t.ops:
            ww,hh,ax,ay=META[kind]
            sx,sy=54-ax,210-ay
            x0=max(x,sx,4-dx);y0=max(y,sy,12-dy)
            x1=min(x+w,sx+ww,132-dx);y1=min(y+h,sy+hh,210-dy)
            assert x0<x1 and y0<y1
            cuts.append((kind,frame,x0-sx,y0-sy,x1-x0,y1-y0,x0+dx-4,y0+dy-12))
        image=t.draw.crop((4,12,132,210)) if k<9 else shelf_tile()
        x0,y0,x1,y1=image.getbbox() or (0,0,0,0)
        block=bytearray()
        raw=image.crop((x0,y0,x1,y1)).tobytes()
        for j in range(0,len(raw),4):
            r,g,b,a=raw[j:j+4]
            if not a:block.append(0);continue
            assert a==255
            if (r,g,b)==(1,1,1):block.append(1);continue
            rgb=((r>>3)<<11)|((g>>2)<<5)|(b>>3)
            assert rgb
            block.append(1+palette.setdefault(rgb,len(palette)))
        at=len(blocks)
        if block:
            encoded=lz4.block.compress(block,mode='high_compression',compression=12,store_size=False)
            assert lz4.block.decompress(encoded,uncompressed_size=len(block))==block
            blocks.extend(encoded)
        steps.append((first,len(cuts)-first,x0,y0,x1-x0,y1-y0,at,len(blocks)-at))
    def rows(values,count):
        return ''.join('    '+','.join(values[i:i+count])+',\n' for i in range(0,len(values),count))
    def table(items):
        return rows(['{'+','.join(map(str,a))+'}' for a in items],3)
    assert len(cuts)<256 and len(palette)<255 and len(blocks)<65536
    txt='/* Procedural hand, book and binding. Regenerate with tools/lw_reach_ink.py. */\n'
    txt+='static const reach_cut_t reach_cuts[]={\n'+table(cuts)+'};\n'
    txt+='static const reach_step_t reach_steps[]={\n'+table(steps)+'};\n'
    txt+='static const uint16_t reach_colors[]={\n'+rows(['0x%04x'%p for p in palette],10)+'};\n'
    txt+='static const uint8_t reach_ink[]={\n'+rows(list(map(str,blocks)),28)+'};\n'
    return txt.encode()
def main():
    import argparse
    parser=argparse.ArgumentParser(description='Draw the nine shelf transfers and matching cloth spine.')
    parser.add_argument('header',type=Path)
    filename=parser.parse_args().header
    data=emit_ink()
    with filename.open('xb') as out:out.write(data)
    assert filename.read_bytes()==data
    print(len(data),hashlib.sha256(data).hexdigest())
if __name__=='__main__':main()
