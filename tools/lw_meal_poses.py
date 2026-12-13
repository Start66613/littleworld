#!/usr/bin/env python3
"""Little World: two linked 16-cel spoon actions, in native 1024x600 coordinates.
Only original procedural ink. No source images, calls to image services or actor banks.
"""
from pathlib import Path
from PIL import Image,ImageDraw
import math,hashlib,json
# Each row: spoon bowl center x/y, projected spoon pitch in pixels.
# Its hand follows an arc around the cup. The elbow stays under the sleeve.
PATHS=(
 (
 (636,449,10),(637,450,10),(638,454,11),(640,457,11),
 (641,457,10),(642,457,9),(641,453,8),(640,447,6),
 (638,439,3),(637,429,0),(636,417,-3),(636,406,-5),
 (637,397,-7),(638,391,-8),(639,389,-9),(641,388,-9),
 (642,388,-9),(642,389,-9),(641,390,-8),(639,395,-7),
 (637,402,-6),(636,410,-4),(635,420,-1),(635,430,2),
 (636,439,4),(638,447,6),(640,453,8),(641,457,10),
 (641,457,11),(639,454,11),(637,450,10),(636,449,10)),
 (
 (759,448,10),(758,451,11),(757,454,11),(757,457,11),
 (756,457,10),(755,457,9),(756,454,8),(757,449,6),
 (759,442,4),(760,433,1),(761,423,-2),(760,413,-4),
 (758,405,-6),(756,400,-7),(754,397,-8),(753,396,-8),
 (752,396,-9),(752,397,-9),(753,398,-8),(755,402,-7),
 (757,408,-6),(758,416,-4),(759,425,-2),(760,434,1),
 (759,443,4),(758,449,6),(757,454,8),(756,457,10),
 (756,457,11),(757,454,11),(758,451,10),(759,448,10)))
ORIGIN=((604,361),(721,363))
SIZE=(72,104)
DIP=(3,4,5,27,28)
def anchors(a,k,last=False):
    x,y,dy=PATHS[a][k]
    if last and k in DIP:y+=1
    s=1 if a==0 else -1
    hx=x-s*round(math.sqrt((21-a)**2-dy**2));hy=y-dy
    raised=max(0,min(1,(443-hy)/46))
    ex,ey=((625-round(9*raised),433-round(7*raised)) if not a else
           (766+round(8*raised),436-round(6*raised)))
    sx,sy=(624,429)if not a else(768,434)
    return (x,y),(hx,hy),(ex,ey),(sx,sy),s

FLESH='f8cdb6';LIGHT='ffddc1';HALF='ebae91';ROSE='d88d76';EDGE='744438'
DEEP='543024';GLINT='ffead6';INK='4c3329'
class Ink:
    def __init__(self,a):
        self.im=Image.new('RGBA',SIZE)
        self.d=ImageDraw.Draw(self.im)
        self.ox,self.oy=ORIGIN[a]
    def v(self,x,y):return (int(x)-self.ox,int(y)-self.oy)
    def point(self,c,x,y):self.d.point(self.v(x,y),'#'+c)
    def line(self,c,*pts,w=1):
        self.d.line([self.v(*p)for p in pts],'#'+c,width=w,joint='curve')
    def poly(self,c,*pts):
        self.d.polygon([self.v(*p)for p in pts],'#'+c)
    def egg(self,c,x,y,rx,ry):
        self.d.ellipse([self.v(x-rx,y-ry),self.v(x+rx,y+ry)],'#'+c)
    def tube(self,c,p,q,r,t):
        x,y=p;dx=q[0]-x;dy=q[1]-y
        n=max(abs(dx),abs(dy),1)
        for i in range(n+1):
            rad=round(r+(t-r)*i/n)
            self.egg(c,x+round(dx*i/n),y+round(dy*i/n),rad,rad)

def elbow(m,a,k,p,q,h,s):
    # Occlude just the abandoned wrist, never the collar, bow or bare skin at the cuff.
    if 7<=k<=25:
        if not a:
            m.poly('dcb49f',(619,432),(628,430),(636,437),(637,440),(622,440))
            m.poly('f2dacc',(624,434),(632,436),(636,440),(624,440))
            m.line('e7c6b0',(628,437),(631,440))
        else:
            m.poly('db8f86',(758,438),(767,433),(773,436),(771,440),(757,440))
            m.poly('f3b6ab',(761,438),(768,435),(770,440),(759,440))
    # Upper arm contour, bent elbow and forearm. A one-pixel warm lower keyline.
    for col,delta,shift in ((DEEP,1,(0,0)),(ROSE,0,(0,0)),(HALF,-1,(0,0)),(FLESH,-1,(0,-1))):
        def offset(v):return(v[0]+shift[0],v[1]+shift[1])
        if k<=8 or k>=24:m.tube(col,offset(p),offset(q),6+delta,6+delta)
        m.tube(col,offset(q),offset(h),6+delta,5+delta)
    if k<=7 or k>=25:
        # The upper seam is part of the seated sleeve. Keep it in front
        # of the arm until the elbow lifts above it.
        seam=428 if not a else 433
        m.d.rectangle([(0,0),(SIZE[0]-1,seam-m.oy-1)],fill=(0,0,0,0))
        x=p[0]
        m.line('8d563f',(x-5,seam),(x,seam-1),(x+5,seam))
        m.line('dfa184',(x-4,seam+1),(x,seam),(x+3,seam+1))
    if k in range(7,26):
        px,py=p;qx,qy=q
        # A short cuff shadow from the shirt above the moving skin.
        if k<10 or k>22:m.line('b27a69',(px-4,py-4),(px-1,py-5),(px+3,py-5))
        m.line('efd0b2',(qx-s*2,qy-3),(qx-s*4,qy-1))
    if 9<=k<=23:
        # Give the turning forearm a warm side shadow rather than a flat tube.
        ex,ey=q;hx,hy=h
        if ey-hy>11:
            m.line('de9980',(ex-4*s,ey+2),(ex-5*s,ey-3),(hx-4*s,hy+4),w=2)
            m.line('ffdbba',(ex+2*s,ey-1),(hx+2*s,hy+4),w=2)
            m.line('ebb398',(ex-3*s,ey+3),(ex,ey+4))
    # The inner wrist is in the bowl's reflected orange light.
    x,y=h
    m.line('f7bd9e',(x+2*s,y+3),(x+3*s,y+2))

def palm(m,h,s):
    x,y=h
    m.egg(DEEP,x,y,7,6)
    m.egg(ROSE,x,y,6,5)
    m.egg(FLESH,x,y-1,6,4)
    m.egg(LIGHT,x-s*2,y-2,3,2)

def grip(m,h,s):
    x,y=h
    # Four joined fingers, tucked under the shaft. Thumb covers the shaft on top.
    for i in range(3):
        xx=x+s*(4-i*3)
        yy=y+(1 if i==0 else 2)
        m.egg('a46350',xx,yy,2,3)
        m.egg('f7c9aa',xx,yy-1,2,3)
    m.line(ROSE,(x+s,y+1),(x+s,y+3))
    m.line(ROSE,(x-2*s,y+1),(x-2*s,y+3))
    m.line('ffdabc',(x+s*2,y+1),(x+s*4,y))
    m.egg('985746',x+s*2,y-2,4,3)
    m.egg(FLESH,x+s*2,y-3,4,2)
    m.line('ffe2c2',(x,y-4),(x+s*3,y-4))
    m.point('fff0d5',x+s*4,y-3)

def spoon(m,a,k,cup,h,s,flavour):
    x,y=cup;hx,hy=h
    # Celadon-glazed soup spoon, a warm brass ferrule at the grip.
    bx=hx-s*7;by=hy-round((y-hy)*.33)
    m.line('432d26',(bx,by+1),(x,y+1),w=4)
    m.line('352a28',(bx,by),(x,y),w=4)
    m.line('708171',(bx,by),(x,y),w=2)
    m.line('f5e5bf',(bx,by-1),(x,y-1))
    m.egg('4d3025',bx,by,2,2);m.egg('dca461',bx,by,1,1)
    m.point('fff0b9',bx,by-1)
    ring=hx+7*s;ry=hy+round((y-hy)*.33)
    m.line('865036',(ring,ry-1),(ring,ry+2))
    m.line('f1be70',(ring+s,ry-1),(ring+s,ry+1))
    # Center follows the surface; the near edge stays on the far side of the rim.
    def pts(*uv):return [(x+s*u,y+v) for u,v in uv]
    top=k in (14,15,16,17,18)
    dip=k in DIP
    m.poly('382925',*pts((-7,-1),(-4,-3),(3,-3),(6,-2),(7,-1),(6,1),(3,3),(-2,3),(-6,1)))
    m.poly('536b5b',*pts((-6,-1),(-4,-2),(4,-2),(6,-1),(4,1),(2,2),(-2,2),(-5,1)))
    m.line('94a28c',*pts((-6,-1),(-3,1),(2,1),(5,-1)),w=2)
    m.line('ffedc8',*pts((-5,-1),(-2,0),(3,0),(5,-1)))
    m.line('f7efd5',*pts((-4,-2),(1,-2),(3,-2)))
    if 4<=k<=16:
        if flavour==2:
            body,cream,hot,leaf='c8572e','ffdf82','f39737','497039'
        else:
            body,cream,hot,leaf='cf802b','fff2b9','ffbf4e','7e8a3c'
        level=2 if k in (4,5,16) else 4
        m.poly(body,*pts((-4,-1),(-3,-level),(3,-level),(5,-1),(1,0),(-2,0)))
        m.line(hot,*pts((-4,-2),(-1,-level),(3,-level+1),(4,-2)),w=2)
        m.line(cream,*pts((-3,-2),(-1,-level),(1,-level)))
        m.point(cream,x+2*s,y-2);m.point(leaf,x+3*s,y-level+1)
    if top:
        m.line('f7e4b6',*pts((-4,0),(-1,1),(2,1),(5,-1)))
        m.line('c9c194',*pts((5,-1),(6,-2)))
    if dip:
        start=y+2 if y==457 else y+1
        # No paint on top of the near half of the bowl.
        m.d.rectangle([m.v(x-8,start),m.v(x+8,y+5)],fill=(0,0,0,0))

def face(m,a,k):
    if not 11<=k<=23:return
    x,y=(643,385)if not a else (751,393)
    # Neutral blush conceals the original lip, not the eyes or face contour.
    r=7 if not a else 4
    m.egg('f8cbb6',x,y,r,2)
    if not a:m.point('f8cbb6',x+6,y-2)
    if 12<=k<=18:
        q=(1,2,2,3,2,2,1)[k-12]
        m.egg('a26654',x,y,4,q)
        m.egg('60362e',x,y,3,q)
        if q>1:m.line('eb9581',(x-2,y+1),(x,y+q-1),(x+1,y+q-1))
    elif k in (19,20,21):
        m.line('a26855',(x-2,y),(x-1,y+1),(x+1,y+1),(x+2,y))
        m.line('db9276',(x-1,y+2),(x+1,y+2))
    else:
        m.line('ac705e',(x-3,y),(x-1,y+1),(x+1,y+1),(x+3,y))
    if 17<=k<=22:
        for side in (-1,1):
            u=x+side*13
            m.line('f5ac99',(u-2,y-3),(u-1,y-5))
            m.line('f7b6a4',(u+1,y-3),(u+2,y-5))
def blink(m,a,k):
    # A short smile at the taste, slightly different for each diner.
    key=k-(17 if a else 16)
    if key!=0:return
    masks=(
      ((618,365,[(5,10),(5,11),(4,12),(3,13),(1,14),(1,15),(0,15),(0,15),(0,15),(0,15),(6,15),(6,15),(7,14),(8,13)]),
       (651,364,[(5,10),(3,12),(1,13),(0,14),(0,14),(1,14),(1,14),(1,14),(1,12),(2,11),(2,11),(2,11),(3,11),(5,9)])),
      ((726,373,[(9,12),(6,13),(3,14),(3,15),(2,15),(1,15),(1,14),(0,15),(0,15),(0,15),(1,15),(1,15),(6,13),(7,13),(8,13)]),
       (758,370,[(5,10),(3,12),(2,14),(1,14),(1,15),(0,16),(1,16),(2,16),(2,16),(2,16),(2,15),(2,13),(3,12),(4,10),(5,9)])))
    for x,y,rows in masks[a]:
        for r,(left,right)in enumerate(rows):
            m.line('f8ccb8'if r<9 else'f8c8b0',(x+left,y+r),(x+right,y+r))
        m.line('c48870',(x+3,y+10),(x+6,y+11),(x+12,y+11),(x+14,y+10))
        m.line('3d231e',(x+1,y+7),(x+4,y+9),(x+8,y+10),(x+12,y+9),(x+15,y+7),w=2)
        m.line('6b3d2c',(x+3,y+8),(x+7,y+9),(x+11,y+9))

def cel(a,k,flavour=1,last=False):
    m=Ink(a)
    cup,h,el,base,s=anchors(a,k,last)
    if k in (0,31):
        # Both adjacent 5.3s actions land on the same resting utensil,
        # not a one-frame disappearance between two spoonfuls.
        spoon(m,a,k,(cup[0],453),(h[0],445),s,flavour)
        return m.im
    blink(m,a,k)
    face(m,a,k)
    elbow(m,a,k,base,el,h,s)
    palm(m,h,s)
    spoon(m,a,k,cup,h,s,flavour)
    grip(m,h,s)
    return m.im
import lz4.block
def indexed(a,k,last,palette):
    first=cel(a,k,1,last)
    second=cel(a,k,2,last)
    def pixel(p):
        r,g,b,alpha=p
        if alpha==0:return 0
        if alpha!=255:raise ValueError('Non-opaque stroke')
        return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
    pp=first.tobytes();qq=second.tobytes()
    raw=bytearray()
    for j in range(0,len(pp),4):
        pair=pixel(pp[j:j+4]),pixel(qq[j:j+4])
        raw.append(palette.setdefault(pair,len(palette)))
    block=lz4.block.compress(raw,store_size=False,mode='high_compression',compression=12)
    if lz4.block.decompress(block,uncompressed_size=len(raw))!=raw:raise ValueError('LZ4')
    return bytes(raw),block,first.getbbox()
def format_rows(seq,step):
    return ''.join('    '+','.join(seq[i:i+step])+',\n' for i in range(0,len(seq),step))
def build_meal():
    palette={(0,0):0};frames=bytearray();table={};descs=[];idx=[]
    for actor in range(2):
        slots=[]
        for last in (False,True):
            keys=[]
            for k in range(32):
                raw,block,box=indexed(actor,k,last,palette)
                if raw not in table:
                    table[raw]=len(table)
                    descs.append((len(frames),len(block),*box))
                    frames+=block
                keys.append(table[raw])
            slots.append(keys)
        idx.append(slots)
    if len(frames)>65535 or len(table)>=256:raise ValueError('Atlas overflow')
    for a in range(2):
        for last in (0,1):
            if idx[a][last][0]!=idx[a][last][31]:raise ValueError('Loop gap')
        if [j for j in range(32) if idx[a][0][j]!=idx[a][1][j]]!=list(DIP):raise ValueError('Soup amount changed motion')
    header='/* Original spoon ink. Generated by tools/lw_meal_poses.py. */\n'
    header+='enum { MEAL_W=72,MEAL_H=104,MEAL_N=MEAL_W*MEAL_H };\n'
    header+='static const uint16_t meal_swatches[][2]={\n'+format_rows(['{0x%04x,0x%04x}'%v for v in palette],5)+'};\n'
    header+='static const uint8_t meal_key[2][2][32]={\n'
    for group in idx:
        header+='    {\n'+format_rows(['{'+','.join(map(str,slot))+'}'for slot in group],1)+'    },\n'
    header+='};\n'
    header+='typedef struct { uint16_t at,n; uint8_t x0,y0,x1,y1; } meal_stamp_t;\n'
    header+='static const meal_stamp_t meal_stamps[]={\n'+format_rows(['{'+','.join(map(str,d))+'}'for d in descs],3)+'};\n'
    header+='static const uint8_t meal_ink[]={\n'+format_rows([str(v)for v in frames],28)+'};\n'
    return header.encode(),dict(payload=len(frames),swatches=len(palette),stamps=len(descs),max_cell=max(d[1]for d in descs),min_cell=min(d[1]for d in descs),key=idx)
def main():
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('new_header',type=Path)
    output=p.parse_args().new_header
    generated,report=build_meal()
    output.parent.mkdir(parents=True,exist_ok=True)
    with output.open('xb')as file:file.write(generated)
    if output.read_bytes()!=generated:raise ValueError('verification failed')
    report['sha256']=hashlib.sha256(generated).hexdigest()
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
