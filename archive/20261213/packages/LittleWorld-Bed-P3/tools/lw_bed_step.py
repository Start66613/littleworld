#!/usr/bin/env python3
"""Little World P3: retain the authored bed entry, bridge the floor contact.
Offline LCB1 -> LCB1 only. No scene, timing, state, or path changes.
"""
import argparse,hashlib,json,struct
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw

INPUT='6b220dca60b06d0c28f2b8272738eac8efa0bc63e5c0aa5efb3029259caa8ea7'
W,H,N=128,89,16
X,Y=838,355
# Ear and contact travel, in source pixel units per key. Keep the paws on
# the original floor through push-off; then lift the heel, not the skull.
LIFT=((5,7),(5,7),(4,6),(3,7),(2,7),(1,4))

def sha(b):return hashlib.sha256(b).hexdigest()
def check(cond,msg):
    if not cond:raise ValueError(msg)

def decode(data):
    check(struct.unpack_from('<4s6H',data)==(b'LCB1',W,H,X,Y,N,125),'Unexpected clip')
    check(len(data)==16+N*W*H*6,'Wrong payload size')
    b=np.frombuffer(data,'u1',offset=16).reshape(N,-1)
    rgb=b[:,:2*W*H].reshape(N,H,W,2)
    alpha=b[:,2*W*H:3*W*H].reshape(N,H,W,1)
    normal=b[:,3*W*H:].reshape(N,H,W,3)
    return np.concatenate([rgb,alpha,normal],axis=3)

def encode(header,cells):
    return header+b''.join(frame[...,:2].tobytes()+frame[...,2].tobytes()+
                           frame[...,3:].tobytes() for frame in cells)

def clean(cells):
    """Remove stray rose-colored matte chips between the tail and basket."""
    mask=np.zeros((N,H,W),bool)
    def trim(i,top,left,edges):
        for y,stop in enumerate(edges,top):mask[i,y,left:stop]=True
    trim(2,29,26,[39,39,39,39,38])
    trim(2,39,22,[38,38,37,37,36,33,32])
    trim(3,35,24,[46,46,46,46,45,44,42,39,38])
    trim(4,37,26,[50,49,45,45,44,42,40,40,38,37,36])
    trim(5,32,32,[51,48,46,45,44,42,41,41,40,38,38])
    trim(3,67,12,[26]*6+[26,26,27,27,28,29,30,32,33,34])
    trim(4,67,14,[31]*8+[32,32,33,34,34,34,35,35])
    mask[5,63:69,13:28]=True
    mask[5,70:82,12:33]=True
    mask[6,19:26,49:70]=True
    mask[6,26:28,50:56]=True
    trim(7,28,26,[34,39,40,41,41,43,43,44,46,47,48])
    trim(7,41,32,[48]*5+[49,49,50,50,50,50]+[48]*5+[49,49,50,51,52,53,54])
    trim(8,43,40,[53]*3+[54]*9+[55,55,55,56,57,58,59,60,60])
    cells[mask]=(0,0,0,128,128,255)
    return cells

def toes(cells):
    """Restore the clipped leading cuff and two cream toe tips at landing."""
    canvas=Image.new('RGBA',(W,H));d=ImageDraw.Draw(canvas)
    def slab(color,*pts):d.polygon(pts,fill='#'+color)
    def line(color,*pts):d.line(pts,fill='#'+color)
    slab('402820',(70,55),(78,51),(81,53),(82,56),(84,59),
         (85,62),(84,64),(82,65),(77,65),(74,63),(71,60))
    slab('a86438',(70,54),(75,51),(80,52),(81,56),(83,59),(84,62),
         (83,63),(77,64),(74,62),(72,59))
    slab('d88848',(69,52),(72,50),(77,50),(80,53),(80,57),(82,59),
         (80,61),(74,60),(71,57))
    slab('e8a468',(72,55),(76,56),(79,55),(81,57),(82,60),(79,62),
         (75,61),(73,59))
    slab('f0c090',(73,58),(77,57),(79,56),(81,58),(82,60),(83,61),
         (83,63),(82,64),(78,64),(75,62),(74,60))
    slab('f8d8b0',(75,59),(78,58),(79,57),(82,60),(82,62),(81,63),(78,63),
         (76,61))
    line('c58e67',(80,64),(80,62),(81,61))
    line('986040',(76,63),(78,64),(79,64))
    line('f8e0c0',(77,59),(79,59),(80,60))
    rgba=np.asarray(canvas).astype(np.uint16)
    r,g,b,a=np.moveaxis(rgba,2,0)
    color=((r>>3)<<11)|((g>>2)<<5)|(b>>3)
    changed=a>0
    dst=cells[6]
    dst[...,0][changed]=(color&255)[changed]
    dst[...,1][changed]=(color>>8)[changed]
    dst[...,2][changed]=255
    # Small rounded paw, in the original X-right / Y-up tangent basis.
    y,x=np.indices((H,W))
    nx=((x-77)*10).clip(-89,89);ny=((57-y)*9).clip(-81,81)
    nz=np.rint(np.sqrt(127**2-nx**2-ny**2)).astype(int)
    n=np.stack([nx,ny,nz],axis=-1)+128
    dst[...,3:][changed]=n[changed]
    return cells

def details(cells):
    # A carved edge takes the backdrop fringe off the moving tail. Tiny
    # arcs on the raised toe and the tail tip keep the silhouettes solid.
    # Row 85 is pink basket matte under the actual dark toe arcs. Give the
    # opaque outline, not one loose partial-alpha pixel, the floor contact.
    cells[[0,1,3,4],85:]=(0,0,0,128,128,255)
    cells[1,47:51,15:23]=(0,0,0,128,128,255)
    cells[2,84:88,36:43]=(0,0,0,128,128,255)
    cells[2,82:84,36:41]=(0,0,0,128,128,255)
    cells[6,42:44,19:24]=(0,0,0,128,128,255)
    cells[6,57:61,16:27]=(0,0,0,128,128,255)
    cells[7,63:67,38:54]=(0,0,0,128,128,255)
    cells[8,63:67,40:55]=(0,0,0,128,128,255)
    def stamp(i,x,y,red,green,blue,nx,ny):
        n=int(round((127**2-nx**2-ny**2)**0.5))
        color=(red>>3)<<11|(green>>2)<<5|(blue>>3)
        cells[i,y,x]=(color&255,color>>8,255,128+nx,128+ny,128+n)
    def dab(i,x,y,code,nx,ny):
        r,g,b=bytes.fromhex(code)
        stamp(i,x,y,r,g,b,nx,ny)
    # K2: cream underside of the small forepaw, lifting from the floor.
    for j,(left,row) in enumerate([(70,'kb'),(70,'osk'),(69,'bhsok'),(69,'shhhsok'),
                                   (69,'shhhhsok'),(70,'shhhsok'),(71,'shhso')]):
        pal={'k':'382018','o':'906450','b':'b07850','s':'e8b880','h':'f8dca8'}
        for n,s in enumerate(row):
            x=left+n;y=55+j
            dab(2,x,y,pal[s],(x-72)*17,(59-y)*15)
    # K4: a missing wedge in the outer cinnamon tip was transparent.
    for j,(left,row) in enumerate([(10,'oacc'),(10,'obacc'),(10,'obaccc'),
                                  (11,'obaccc'),(11,'obaaaa'),(12,'obaa')]):
        pal={'o':'603420','b':'a05828','a':'d08038','c':'e8a858'}
        for n,s in enumerate(row):
            x=left+n;y=50+j
            dab(4,x,y,pal[s],(x-16)*14,(51-y)*10)
    return cells

def paint(source):
    cells=details(toes(clean(source.copy())))
    y=np.arange(H)
    for i,(head,heel) in enumerate(LIFT):
        # All RGB565, A8 and normal layers follow the same integer UV.
        rows=y+head+((heel-head)*(y-30).clip(0,36)+18)//36
        check(not cells[i,:head,:,2].any(),'Ear outside bounds')
        plane=cells[i,rows.clip(0,H-1)].copy()
        plane[rows>=H]=(0,0,0,128,128,255)
        cells[i]=plane
    return cells

def make(data):
    check(sha(data)==INPUT,'Unknown entry art: keep the original')
    old=decode(data);new=paint(old)
    out=encode(data[:16],new)
    check(len(out)==len(data) and np.array_equal(new,decode(out)),'Roundtrip failed')
    check(out[16+9*6*W*H:]==data[16+9*6*W*H:],'Sleep handoff changed')
    report=[]
    for i,(a,b) in enumerate(zip(old,new)):
        x1,x2=np.where(a[...,2]>=128),np.where(b[...,2]>=128)
        box=lambda r:[int(r[1].min())+X,int(r[0].min())+Y,
                      int(r[1].max())+X,int(r[0].max())+Y]
        check(not (b[0,:,2].any() or b[-1,:,2].any()),'Clipped row')
        check(not (b[:,0,2].any() or b[:,-1,2].any()),'Clipped column')
        check(np.all(b[...,5][b[...,2]>=128]>=128),'Invalid relief')
        if i<5:
            toes=(b[77,:,2]>=180)&((b[77,:,1]>>3)<18)
            check(toes.sum()>=5,'Weak contact line')
        report.append(dict(index=i,before_box=box(x1),after_box=box(x2),
                           alpha_pixels=[len(x1[0]),len(x2[0])]))
    check([d['after_box'][3] for d in report[:7]]==[432]*5+[427,420],
          'Unexpected floor contact')
    return out,dict(input_sha256=sha(data),output_sha256=sha(out),bytes=len(out),
                    clip=[W,H],offset=[X,Y],frame_ms=125,keys=report)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=Path);p.add_argument('output',type=Path)
    a=p.parse_args()
    if a.output.exists() or a.output.is_symlink():p.error('Use a separate new file')
    out,r=make(a.source.read_bytes())
    a.output.parent.mkdir(parents=True,exist_ok=True)
    with a.output.open('xb') as f:f.write(out)
    check(a.output.read_bytes()==out,'Readback failed')
    print(json.dumps(r,indent=2))

if __name__=='__main__':main()
