#!/usr/bin/env python3
"""Original motion artwork for Little World's existing character set.
Coordinates describe the original poses to borrow at runtime; no actor pictures here.
"""
from PIL import Image, ImageDraw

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
def hand(t,x,y,dx):
    t.oval('573229',x,y,6,6)
    t.oval('d59679',x,y-1,5,5)
    t.oval('ffdfcc',x+dx,y-1,4,4)
    t.oval('ffe7ce',x+dx,y-2,3,2)
    t.line('e8aa8c',(x+dx*2,y),(x+dx*4,y+1))
    t.line('e1a28b',(x+dx*2,y+2),(x+dx*3,y+3))
    t.line('cc7c69',(x-dx*3,y-1),(x+dx,y-3),(x+dx*3,y-3))
    t.line('ffe7d0',(x-dx*3,y-2),(x+dx,y-4),(x+dx*2,y-4))
def turned_book(t,spine,near,far):
    # Hand-inked binding. The centre ridge belongs to the piece, not a floating cover.
    x,y=spine
    a,b=near;c,d=far
    n=26
    t.poly('392e24',(a-2,b),(x,y+1),(c+1,d-1),(c,d+n-2),(x,y+n),(a,b+n-3))
    t.poly('384c38',(a,b+1),(x-1,y+1),(x-1,y+n-2),(a+1,b+n-3))
    t.poly('364933',(x+1,y+2),(c,d),(c-1,d+n-3),(x+1,y+n-2))
    t.line('51633b',(a+2,b+2),(x-2,y+3),(x-2,y+n-3))
    t.line('485334',(x+2,y+4),(c-2,d+3),(c-3,d+n-3))
    t.line('9b824a',(x-1,y+2),(x-1,y+n-2))
    t.line('9a844d',(x+1,y+4),(x+1,y+n-3))
    for j in (4,10,16,22):t.line('6e6037',(x-1,y+j),(x+1,y+j))
    t.line('634c32',(a+1,b+n-5),(x-2,y+n-3))
    t.line('887045',(x+2,y+n-4),(c-3,d+n-5))
    # Warm paper and two slivers of exposed pages.
    t.poly('60452e',(a-1,b),(a+3,b-5),((a+x)//2,b-4),(x,y-2),((x+c)//2,d-5),(c-3,d-6),(c,d),(x,y+2))
    t.poly('dac49b',(a,b-1),(a+3,b-4),((a+x)//2,b-3),(x-1,y),(a+1,b))
    t.poly('ffeac6',(x,y),((x+c)//2,d-4),(c-3,d-5),(c-1,d-1))
    t.line('fff0d5',(a+2,b-1),((a+x)//2,b),(x-2,y))
    t.line('ae9564',(x+1,y),((x+c)//2,d-1),(c-2,d-2))
    t.line('e1c497',(a,b),(x,y+1),(c,d))
    if c-x>13:
        k=(x+c)//2;yy=(y+d)//2+10
        t.line('867043',(k-3,yy+2),(k-2,yy-1),(k+1,yy-3),(k+3,yy-2),(k,yy+1),(k-3,yy+2))
        t.line('a48e4e',(k-5,yy+4),(k,yy))
def turn(k):
    t=Frame()
    if k==11:
        t.stripe((10,11),[(0,116,0,-2),(116,142,0,-1),(142,210,0,0)])
    elif k==12:
        t.stripe((8,2),[(0,121,1,-4),(121,139,1,-2),(139,156,1,-1)])
        t.part((10,11),25,156,67,54)
        t.erase((80,143),(92,143),(92,155),(84,155))
        t.erase((80,117),(100,117),(100,147),(87,151),(81,136),(79,127))
        t.poly('563123',(75,118),(84,113),(87,120),(92,116),(99,119),(91,132),(84,133),(79,129))
        t.poly('dfac96',(76,118),(83,115),(87,122),(92,117),(98,119),(90,131),(84,132),(80,128))
        t.poly('f9dcc8',(77,119),(83,117),(86,124),(93,118),(97,120),(90,130),(84,131),(80,127))
        t.line('eab093',(77,120),(83,117))
        t.line('ffeacf',(82,128),(85,130),(90,128))
        t.line('ffbbad',(74,117),(83,113))
        t.line('835749',(5,140),(9,143),(12,143))
        t.line('d5a18e',(8,139),(12,141))
        t.line('ebbaa2',(11,138),(14,139))
        turned_book(t,(98,106),(83,97),(113,96))
        hand(t,88,123,1)
    elif k==13:
        t.stripe((4,2),[(0,114,0,-3),(114,148,0,-2),(148,165,0,-1),(165,210,0,0)])
        t.erase((74,94),(96,94),(96,129),(87,129),(76,119))
        # restore the pleats where the idle arm used to hang
        t.poly('f9ede4',(45,132),(66,131),(67,161),(48,161))
        t.poly('fff4eb',(52,136),(58,136),(58,158),(48,158))
        t.line('dbbfb1',(45,136),(67,135))
        t.line('d7bfb1',(54,136),(51,158))
        t.line('d9bdb2',(64,136),(63,158))
        t.line('f2c2b1',(48,157),(66,157),w=2)
        t.line('f7e8dd',(48,159),(64,159))
        t.poly('faece5',(44,156),(65,157),(67,165),(45,164))
        t.line('d8bcb4',(54,135),(51,161))
        t.line('ecd5cf',(56,136),(53,160))
        t.line('f8c4b8',(42,160),(50,161),(60,162),(70,162),w=2)
        t.line('dc9186',(48,163),(58,164),(67,164))
        t.line('fff0e6',(46,159),(54,160),(63,160))
        t.poly('64392a',(51,126),(63,125),(65,131),(78,119),(85,123),(69,143),(61,144),(56,141))
        t.poly('da9a80',(52,127),(63,126),(65,134),(78,121),(83,123),(68,142),(61,143),(57,141))
        t.poly('f9d9c4',(53,128),(62,128),(64,136),(79,122),(82,124),(68,141),(62,142),(58,140))
        t.line('e2a288',(53,129),(60,129),(63,128))
        t.line('ffebd6',(59,139),(64,141),(67,140))
        turned_book(t,(99,107),(76,99),(112,94))
        hand(t,109,118,-1)
        hand(t,80,121,1)
    elif k==14:
        t.stripe((7,3),[(0,91,-2,-5),(91,123,-2,-3),(123,150,-2,0),(150,162,-2,2)])
        t.part((7,3),25,158,31,48,-2,4)
        t.part((7,3),62,158,32,48,-9,4)
        # a sliver of the knot reappears beyond the far cheek
        t.oval('251e1e',86,99,6,11)
        t.oval('35332d',86,98,5,8)
        t.line('4d4640',(84,95),(88,99),(89,103))
        t.oval('332723',86,85,5,7)
        t.oval('262220',87,90,5,5)
        t.line('934f47',(83,92),(89,92),(92,90),w=3)
        t.line('e89d8c',(85,91),(90,91))
        t.oval('cb8576',88,76,6,6)
        t.oval('eeaea4',91,75,5,8)
        t.oval('fbdccf',89,76,6,6)
        t.oval('ffecdf',92,74,3,7)
        t.line('ebc0ac',(85,77),(90,79),(92,76))
        t.oval('c67f73',88,70,3,4)
        t.oval('f0bbb2',94,70,3,4)
        t.oval('ffede2',88,71,3,4)
        t.oval('ffebde',94,71,2,4)
        t.line('f4b6a7',(87,69),(89,71))
        t.line('f2bbb2',(93,72),(95,70))
        t.line('fce0d2',(86,76),(89,79),(94,78))
        t.dot('a0655f',88,75)
        t.dot('a0655f',93,75)
        t.dot('c68c7c',91,76)
        t.line('f9aea5',(86,77),(87,77))
        t.line('f9aea5',(93,77),(94,77))
        # Leading sleeve hides her old free wrist.
        t.poly('f1b3a2',(33,95),(48,91),(64,97),(72,93),(79,102),(74,133),(40,133),(34,112))
        t.poly('fff1e6',(32,100),(46,94),(55,100),(63,103),(77,96),(74,129),(34,126))
        t.line('eaa99e',(35,97),(48,95),(64,103),(77,97))
        t.poly('f1b8aa',(32,100),(39,101),(43,121),(33,127))
        t.poly('663429',(30,123),(50,112),(57,119),(45,132),(36,134),(30,131))
        t.poly('f1ba98',(31,123),(49,114),(55,119),(45,131),(36,133),(31,130))
        t.poly('ffe2cd',(32,123),(48,116),(53,120),(44,130),(36,132),(32,129))
        t.poly('7c423c',(27,119),(29,108),(33,99),(42,94),(45,120),(35,124))
        t.poly('f2b7ab',(28,119),(30,108),(34,100),(42,95),(45,119),(35,123))
        t.poly('fff0e8',(29,118),(31,107),(34,101),(42,97),(45,118),(34,120))
        t.line('e5b3aa',(29,117),(33,119),(40,118))
        t.poly('b16a61',(54,129),(74,129),(73,137),(66,141),(56,137))
        t.poly('f7bcb1',(55,130),(73,130),(72,136),(66,140),(57,136))
        t.line('cb8679',(64,132),(65,139))
        t.line('b45f56',(33,134),(37,135),(44,133))
        t.line('eed9d1',(56,144),(54,159))
        t.line('ffc6b9',(59,132),(65,136),(70,133))
        turned_book(t,(73,106),(38,98),(94,97))
        hand(t,89,119,-1)
        hand(t,43,121,1)
    elif k==15:
        t.stripe((11,0),[(0,83,2,2),(83,90,3,2),(90,125,4,2),(125,146,3,1),(146,153,2,1),(153,166,1,1),(166,210,0,0)])
    else:raise ValueError(k)
    return t

from pathlib import Path
import hashlib
import lz4.block
# Canvas relative to the immutable foot anchor. Native source frame sizes are
# constants of the validated R4b profile, not bitmap samples.
META={10:(130,196,50,196),8:(96,201,50,198),4:(90,203,44,203),
      7:(94,202,48,201),11:(106,210,52,210)}
def emit_ink():
    layers=[];steps=[];blocks=bytearray()
    palette={0:0}
    for k in (11,12,13,14,15):
        t=turn(k);first=len(layers);at=len(blocks)
        for kind,frame,x,y,w,h,dx,dy in t.ops:
            ww,hh,ax,ay=META[kind]
            sx,sy=54-ax,210-ay
            x0=max(x,sx,-dx);y0=max(y,sy,-dy)
            x1=min(x+w,sx+ww,132-dx);y1=min(y+h,sy+hh,210-dy)
            assert x0<x1 and y0<y1
            layers.append((kind,frame,x0-sx,y0-sy,x1-x0,y1-y0,x0+dx,y0+dy))
        block=bytearray()
        raw=t.draw.tobytes()
        for j in range(0,len(raw),4):
            r,g,b,a=raw[j:j+4]
            if a==0:block.append(0);continue
            assert a==255
            if (r,g,b)==(1,1,1):block.append(1);continue
            rgb=((r>>3)<<11)|((g>>2)<<5)|(b>>3)
            assert rgb
            block.append(1+palette.setdefault(rgb,len(palette)))
        if any(block):
            encoded=lz4.block.compress(block,mode='high_compression',compression=12,store_size=False)
            assert lz4.block.decompress(encoded,uncompressed_size=132*210)==block
            blocks.extend(encoded)
        steps.append((first,len(layers)-first,at,len(blocks)-at))
    def rows(values,count):
        return ''.join('    '+','.join(values[i:i+count])+',\n' for i in range(0,len(values),count))
    def table(items):
        return rows(['{'+','.join(map(str,a))+'}' for a in items],3)
    assert len(palette)<255 and len(blocks)<65536
    txt='/* Original bridge art: run tools/lw_turn_ink.py to regenerate. */\n'
    txt+='static const turn_cut_t turn_cuts[]={\n'+table(layers)+'};\n'
    txt+='static const turn_step_t turn_steps[]={\n'+table(steps)+'};\n'
    txt+='static const uint16_t turn_colors[]={\n'+rows(['0x%04x'%p for p in palette],10)+'};\n'
    txt+='static const uint8_t turn_ink[]={\n'+rows(list(map(str,blocks)),28)+'};\n'
    return txt.encode()
def main():
    import argparse
    parser=argparse.ArgumentParser(description='Build the five native turn exposures (no source sprites needed).')
    parser.add_argument('header',type=Path)
    filename=parser.parse_args().header
    data=emit_ink()
    with filename.open('xb') as out:out.write(data)
    assert filename.read_bytes()==data
    print(len(data),hashlib.sha256(data).hexdigest())
if __name__=='__main__':main()
