#!/usr/bin/env python3
"""Build the optional Little World P4 cat wake-up cel file.
Generate the independent two-second coda, then row-pack it losslessly.
This preview has not been approved for deployment to hardware.
"""
import argparse,hashlib,json,struct,zlib
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw

IDLE='8fa9aa948fac31a1d984d8ed53ee85b0f7cf762a7a091e47e8eb74016884694a'
BANK='97aa334a8bb18977308b01bf638138ec5260f3fd392cc81088cc0e6901050767'
FUR='51a6afacc8b2f6935910c189c9b3593d86b73debd9d9e2ca907294f09f622fdb'
W,H,X,Y=96,92,876,335
YV,XV=np.indices((H,W));YV=YV+Y;XV=XV+X
DARK=(44,24,25)
LO=(114,63,46)
RIM=(155,92,54)
GOLD=(222,145,72)
SOFT=(251,192,119)
MILK=(251,224,181)
def check(cond,msg):
    if not cond:raise ValueError(msg)

def sha(b):return hashlib.sha256(b).hexdigest()

def pixels(data,w,h):
    rgb=np.frombuffer(data,'<u2',count=w*h)
    a=np.frombuffer(data,'u1',count=w*h,offset=2*w*h)
    return np.stack(((rgb>>11)<<3,((rgb>>5)&63)<<2,(rgb&31)<<3,a),axis=-1).astype('u1').reshape(h,w,4)

def pack(cell):
    r,g,b,a=cell[...,:4].astype('<u2').transpose(2,0,1)
    return ((r>>3)<<11 | (g>>2)<<5 | b>>3).astype('<u2').tobytes()+a.astype('u1').tobytes()+cell[...,4:].tobytes()

def inputs(bank,idle,fur):
    check(sha(bank)==BANK and sha(idle)==IDLE and sha(fur)==FUR,'Check R1 atlas, original idle and P2 fur')
    check(struct.unpack_from('<4s6H',idle)==(b'LCB1',74,55,893,369,16,125),'Bad nap')
    check(struct.unpack_from('<8s4H',fur)==(b'LWNM0001',77,82,4,0),'Bad relief')
    p=74*55
    sleep=pixels(idle[16:16+p*3],74,55)
    normals=np.frombuffer(idle,'u1',offset=16+p*3,count=p*3).reshape(55,74,3)
    nap=np.concatenate([sleep,normals],axis=2)
    stride=3*96*85
    rise=[pixels(bank[4386180+i*stride:4386180+(i+1)*stride],96,85) for i in range(25)]
    left=pixels(bank[255660:255660+3*77*82],77,82)
    normals=np.frombuffer(fur,'u1',offset=16,count=3*77*82).reshape(82,77,3)[:,::-1].copy()
    normals[...,0]=(256-normals[...,0].astype('i2')).clip(0,255)
    end=np.concatenate([left,normals],axis=2)
    return nap,rise,end

def rnd(a):return np.floor(a+.5).astype('i2')

def clear():
    m=np.zeros((H,W,7),np.uint8)
    m[...,4:]=128,128,255
    return m

def warp(image,x,y):
    x=rnd(x);y=rnd(y)
    h,w=image.shape[:2]
    m=image[y.clip(0,h-1),x.clip(0,w-1)].copy()
    m[(x<0)|(x>=w)|(y<0)|(y>=h)]=0
    return m

def cover(c,src):
    on=src[...,3]>=36
    c[on,:src.shape[-1]]=src[on]

def trim(c):
    c[c[...,3]==0]=(0,0,0,0,128,128,255)
    return c

def ink(m,x0,y0,fn):
    img=Image.fromarray(m[...,:4].copy())
    d=ImageDraw.Draw(img)
    def plot(x,y,rgb):d.point((int(x-x0),int(y-y0)),fill=rgb+(255,))
    def box(x,y,xx,yy,rgb):d.ellipse((int(x-x0),int(y-y0),int(xx-x0),int(yy-y0)),fill=rgb+(255,))
    def shape(pts,rgb):d.polygon([(int(x-x0),int(y-y0))for x,y in pts],fill=rgb+(255,))
    def line(pts,rgb,width=1):d.line([(int(x-x0),int(y-y0))for x,y in pts],fill=rgb+(255,),width=width)
    fn(plot,box,shape,line)
    m[...,:4]=np.asarray(img)

def features(src):
    # Left seam of the lifted cheek is traced on the original sleep cel.
    y,x=np.indices(src.shape[:2])
    edge=np.interp(y,[0,12,15,18,22,28,32,34,36,38,39,40,41,42,43],
                    [34,34,35,34,31,31,33,34,37,41,44,48,52,54,59])
    chin=np.interp(x,[30,42,49,54,57,61,65,70],[35,39,41,42,42,41,38,33])
    take=(x>=edge)&(y<=chin)
    face=src.copy();face[~take]=0
    rear=src.copy()
    rear[take|(x>=45)]=0
    # Lift the sleeping lids on the source UV before turning the head.
    for j in range(28,36):
        for i in range(43,65):
            if i>54 and i<58:continue
            if i>=64 and j>=33:continue
            if face[j,i,0]<165:
                face[j,i,:3]=face[j-3 if i>57 else j-5,i,:3]
    for j in range(35,40):
        for i in range(52,60):
            if face[j,i,3]>=128:face[j,i,:3]=(247,218,173) if j<39 else (238,204,160)
    return face,rear

def eye(plot,box,shape,line,x,y,aperture,side,gaze,small):
    # Two amber-green lids, with the outer eyelid longer than the inner.
    w=2 if small else 3
    dark=(23,17,18)
    h=max(1,aperture)
    if aperture<=1:
        line([(x-w,y-side),(x+w,y+side)],dark)
        line([(x-w,y-side),(x-1,y)],dark)
        if aperture:line([(x-1,y+1),(x+1,y+1)],(86,63,36))
        return
    y0=y-h//2; y1=y0+h
    box(x-w,y0,x+w,y1,dark)
    if h>=3:
        box(x-w+1,y0+1,x+w-1,y1,(82,115,47))
        line([(x+gaze,y0+1),(x+gaze,y1-1)],(36,32,21),2)
        plot(x+gaze+1,y1-1,(146,165,63))
        plot(x+gaze-1,y0+1,(253,252,237))
        if h>=5:plot(x+gaze,y0+1,(243,234,214))
    else:
        line([(x-w+1,y1),(x+w-1,y1)],(125,142,48))
        plot(x,y0+1,(237,217,193))
    if h>=4:
        plot(x+gaze-1,y0+1,(252,246,228))
        plot(x+gaze+1,y1-1,(168,179,82))
    plot(x-w*side,y0+1,dark)
    if not small:plot(x-(w+1)*side,y0+2,(73,50,37))
HEAD=(943,942,940,936,931,925,919,914,909)
CROWN=(372,371,369,366,363,360,357,355,353)
LOOK=(1,.97,.75,.38,0,-.4,-.77,-.98,-1)
TOES=(420,420,419,419,418,417,416,415,414,413,412,410,409,407,406,405)
BROW=(0,0,1,3,6,6,5,6,6)
def head(c,face,i):
    cx=HEAD[i];yaw=LOOK[i];turn=abs(yaw)
    # The temple with the nearer ear occupies 25 pixels in three-quarter
    # view and 20 in front view. Shift the bridge and preserve both ears.
    side=1 if yaw>=0 else -1
    x=(XV-cx)*side
    v=YV-CROWN[i]+3
    center=6*turn
    near=x<=center
    u0=56+(x-center)*25/(20+5*turn)
    u1=56+(x-center)*14/(20-6*turn)
    u2=56-(x-center)*25/(20-6*turn)
    v0=v+np.maximum(0,1-turn)*np.clip((v-14)*.065,0,1.3)
    if turn>.6:
        u=np.where(near,u0,u1)
        v0=np.where(near,v0,v0+np.maximum(0,1-turn)*np.clip(8-v*.25,0,8))
    else:
        u=np.where(near,u0,u2)
        v0=np.where(near,v0,v0-turn*np.clip(7-v*.2,0,7))
    part=warp(face,u,v0)
    flip=(~near)&(turn<=.6)
    if side<0:flip=~flip
    part[...,4]=np.where(flip,(256-part[...,4].astype('i2')).clip(0,255),part[...,4])
    nose=cx+int(round(5.5*yaw));ey=CROWN[i]+27-max(0,i-4)
    def paint(plot,box,shape,line):
        for sign in (-1,1):
            far=sign*side>0
            ex=nose+int(round(sign*(7.0-(2.5*turn if far else -.4*turn))))
            y=ey+(int(round(2*turn)) if far else 0)
            eye(plot,box,shape,line,ex,y,BROW[i],-sign,-1 if i>=3 else 0,far and turn>.47)
        # Nose and mouth remain centred under the blaze.
        y=ey+6
        shape([(nose-2,y),(nose+2,y),(nose,y+2)],(208,100,84))
        line([(nose-1,y),(nose+1,y)],(249,160,130))
        line([(nose,y+2),(nose,y+3)],(80,44,37))
        if i>=3:
            line([(nose-3,y+3),(nose-2,y+4),(nose,y+3),(nose+2,y+4),(nose+3,y+3)],(115,69,54))
            line([(nose-1,y+3),(nose+1,y+3)],(147,83,64))
            plot(nose,y+2,(119,66,52))
            if i<6:
                for ex in (nose-5,nose+5):
                    plot(ex,y+2,(212,163,109))
                    plot(ex+1,y+1,(219,176,130))
    if i>2: ink(part,X,Y,paint)
    cover(c,part)

def moving_body(c,rear,rise,i):
    floor=TOES[i]
    # The tucked tail recedes with the left hip, while the hind paws turn
    # behind the breast. The front feet reach different distances.
    if i<6:
        left=(896,896,896,898,902,910)[i]
        scale=(1,1,.98,.88,.68,.46)[i]
        u=(XV-left)/scale+3
        v=(YV-floor)*(.96 if i>=3 else 1)+51
        m=warp(rear,u,v)
        cover(c,m)
    if i>=3:
        rx=(0,0,0,938,941,945,947,947)[i]
        sx=(0,0,0,.41,.57,.73,.89,.97)[i]
        if i>=5:
            tx=(11,6,2)[i-5]
            ty=(5,3,1)[i-5]
            tu=29+(rx-tx-XV)/.95
            tv=YV-floor+77-ty
            tip=warp(rise[9],tu,tv)
            tip[tu>30]=0
            cover(c,tip)
        u=29+(rx-XV)/sx
        v=(YV-floor)+77
        m=warp(rise[9],u,v)
        m[v<np.interp(u,[0,47,51,58,66,77,84,86],[44,44,52,55,57,55,51,51])]=0
        m[(u<29)|((u>46)&(v>65)&(i<6))]=0
        if i==6:
            # Under the stretched-out neck, keep a soft warm bib.
            def support(plot,box,shape,line):
                box(905,383,938,407,(170,104,61))
                box(906,383,937,405,(235,178,112))
                box(910,383,932,400,(242,206,164))
            ink(c,X,Y,support)
        cover(c,m)
    if i==6:return
    if i<=5:
        # Sculpt stacked soft ellipses with stepped colour ramps, asymmetric
        # toe creases and an ochre reflected edge, matching the original fur.
        def oval(cx,cy,rx,ry,base,edge,soft=False):
            u=(XV-cx)/(rx+.48);v=(YV-cy)/(ry+.36)
            r=np.sqrt(u*u+v*v);inner=(r<1-.95/ry);shape=r<=1
            light=(1-.46*(r**2)-.09*u-.18*v).clip(0,1)
            light=(np.floor(light*11+.1)/11)[...,None]
            value=np.maximum(0,np.asarray(base)-np.asarray(edge))
            rgb=np.asarray(edge)+light*value
            rgb=np.where(inner[...,None],rgb,np.maximum(18,np.asarray(edge)*(.76 if soft else .38)))
            c[shape,:3]=rgb[shape].clip(0,255)
            c[shape,3]=255
        if i<=2:
            x=941-2*(i-1)
            oval(x,floor-15,10,9,(248,190,127),(126,72,42))
            oval(x+1,floor-10,8,5,(252,224,181),(144,93,62))
            return
        cx=(0,0,0,932,927,921,915)[i]
        oval(cx,floor-19,16,12,(254,211,149),(152,80,40),True)
        for n,sign in enumerate((-1,1)):
            px=cx+sign*(7 if i<5 else 8)
            py=floor-(3 if sign<0 else 1)
            oval(px+1,py-8,6,7,(255,195,117),(154,86,43),True)
            oval(px,py-4,6,4,(253,226,189),(168,106,73))
            def toe(plot,box,shape,line):
                lean=1 if i<5 else 2
                shape([(px-4,py-6),(px-3+lean,py-11),(px+3+lean,py-11),
                       (px+4,py-5),(px+1,py-4)],(228,172,110))
                shape([(px-4,py-4),(px-3,py-7),(px+1,py-8),
                       (px+3,py-6),(px+4,py-3)],(248,213,157))
                line([(px-2,py-2),(px-2,py-1)],(176,121,86))
                plot(px+1,py-2,(185,133,94))
                line([(px-4,py-4),(px-2,py-6),(px,py-6)],(250,226,183))
                line([(px+4,py-7),(px+4,py-5)],(205,144,78))
            ink(c,X,Y,toe)
        oval(cx,floor-19,14,9,(255,230,186),(206,139,79),True)
        def tuft(plot,box,shape,line):
            y=floor-12
            line([(cx-7,y-1),(cx-5,y+1),(cx-4,y),(cx-3,y+1)],(247,208,150))
            line([(cx+3,y+1),(cx+5,y),(cx+6,y-2)],(245,202,137))
            line([(cx-2,y-2),(cx+3,y-2)],(253,224,181))
            line([(cx-5,y),(cx-2,y),(cx,y+1),(cx+5,y)],(243,198,142))
        ink(c,X,Y,tuft)

def lift_profile(c,rise):
    # The nearer ear pulls back before the second eye leaves view.
    u=976-XV;v=YV-415+77
    f=np.clip((u-40)/16,0,1)*np.clip((65-v)/10,0,1)
    u=u+4*f
    v=v-f*np.interp(u,[44,54,65,72,84],[-1,-3,2,3,4])
    m=warp(rise[9],u,v)
    c[...,:4]=m

def seams(c):
    # Repair sub-pixel gaps at the recomposed cheek and chest only.
    a=c[...,3]>=128
    for _ in range(2):
        east,west,north,south=[np.roll(a,s,ax) for s,ax in ((-1,1),(1,1),(-1,0),(1,0))]
        gaps=(~a)&((east&west&(north|south))|(north&south&(east|west)))
        for y,x in zip(*np.where(gaps)):
            sample=[c[j,k] for j,k in ((y-1,x),(y+1,x),(y,x+1),(y,x-1)) if a[j,k]]
            c[y,x]=np.median(sample,axis=0)
            c[y,x,3]=255
        a=c[...,3]>=128

def relief(img,i):
    # Low diffuse response under the basket lamp, rounded ears & chest,
    # then taper to the same relief gain as the first amber walking cel.
    alpha=img[...,3].astype('f8')/255
    a=np.pad(alpha,3)
    smooth=sum(np.roll(a,(dy,dx),axis=(0,1)) for dy in (-1,0,1) for dx in (-1,0,1))/9
    dx=(np.roll(smooth,2,1)-np.roll(smooth,-2,1))[3:-3,3:-3]
    dy=(np.roll(smooth,-2,0)-np.roll(smooth,2,0))[3:-3,3:-3]
    cx=HEAD[i] if i<=7 else (909,909,909,910,910,911,911)[i-8]
    cy=CROWN[i]+20 if i<=7 else (374,373,374,375,373,365,358)[i-8]
    face=(YV<(cy+14))&(XV<=930)
    u=np.where(face,(XV-cx)/19,(XV-926)/32)
    v=np.where(face,(cy-YV)/17,(TOES[i]-14-YV)/19)
    nx=(u*46+dx*45).clip(-99,99)
    ny=(v*45+dy*39+np.clip(i-7,0,7)*4).clip(-90,98)
    nz=np.maximum(28,114-i*4.7-(np.abs(nx)+np.abs(ny))*.19)
    # A curled tail has its own local relief, not the right edge of a head.
    tail=np.clip((XV-935)/10,0,1)
    nx=nx*(1-.32*tail)
    nz=nz+tail*(6+np.maximum(0,i-10)*1.8)
    warm=max(0,(i-9)/5)
    ny=ny+np.where(face,14,-1)*warm
    nz=nz+np.where(face,4,1)*warm
    return np.stack((nx,ny,nz),axis=2)

def render(nap,rise,end):
    face,rear=features(nap)
    out=[]
    for i in range(16):
        c=clear()
        if i==0:
            c=warp(nap,XV-893,YV-369)
        elif i<=6:
            moving_body(c,rear,rise,i)
            if i<3:
                original=face.copy()
                original[26:41,43:65]=nap[26:41,43:65]
                head(c,original,i)
            else:head(c,face,i)
            seams(c)
        elif i==7:
            lift_profile(c,rise)
        elif i<=14:
            key=(9,11,12,14,16,18,20)[i-8]
            toe=int(np.where(rise[key][...,3]>=128)[0].max())
            m=warp(rise[key],976-XV,YV-TOES[i]+toe)
            c[...,:4]=m
        else:
            c=warp(end,XV-884,YV-331)
        if 0<i<15:
            n=c[...,4:].astype('i2')-128
            authored=((n[...,0]!=0)|(n[...,1]!=0))&(n[...,2]>=0)
            t=max(0,1-i/7)
            mix=(t*authored)[...,None]
            n=n*mix+relief(c,i)*(1-mix)
            if i>=13:
                # Ease the forehead and the higher part of the tail into
                # the walking coat, keeping map coordinates with the fur.
                dy=np.where(YV<377,(9 if i==13 else 2),(2 if i==13 else 1))
                last=warp(end,XV-884+(1 if i==14 else 2),YV-331-dy)
                alpha=(last[...,3]>=128)[...,None]*(.62 if i==14 else .24)
                n=n*(1-alpha)+(last[...,4:].astype('i2')-128)*alpha
            c[...,4:]=rnd(n+128).clip(0,255)
        out.append(trim(c))
    return out

OUTPUT='f10150a0255dd8ee74e2b802cd385c93fa6e0f4a2e29ff1ff63beccfbc674286'

def generate(atlas,nap,fur):
    idle,rise,walk=inputs(atlas,nap,fur)
    cells=render(idle,rise,walk)
    result=struct.pack('<4s6H',b'LCB1',W,H,X,Y,16,125)+b''.join(pack(c)for c in cells)
    check(len(result)==847888 and sha(result)==OUTPUT,'Wake study pixel mismatch')
    trace=[]
    for j,c in enumerate(cells):
        mask=c[...,3]>=128
        q,p=np.where(mask)
        check(not (c[0,:,3].any() or c[-1,:,3].any() or
                   c[:,0,3].any() or c[:,-1,3].any()),'Canvas intersection')
        check((c[...,6][mask]>=128).all(),'Invalid fur relief')
        check(int(q.max()+Y)==TOES[j],'Unexpected paw anchor')
        trace.append(dict(key=j,rgba_area=int(len(q)),bbox=list(map(int,[
            p.min()+X,q.min()+Y,p.max()+X,q.max()+Y]))))
    check(len(set(pack(c)for c in cells))==16,'Repeated cel')
    check(np.array_equal(cells[0],trim(warp(idle,XV-893,YV-369))),'Wrong nap handoff')
    check(np.array_equal(cells[-1],trim(warp(walk,XV-884,YV-331))),'Wrong stride handoff')
    return result,dict(sha256=sha(result),width=W,height=H,origin=[X,Y],
                       bytes=len(result),frame_ms=125,keys=trace,
                       host_only=True,format='LCB1')

N=16
S=W*H
PACKED='c2e81ba895e919465cbf671e1a22a04c0fad97196cc4ad9162781e0f8450f3a4'

def pack_rows(raw):
    check(sha(raw)==OUTPUT,'Unexpected wake cels')
    check(struct.unpack_from('<4s6H',raw)==(b'LCB1',W,H,876,335,N,125),'Wrong input geometry')
    out=bytearray(b'LCW1'+raw[4:16]+bytes((N+1)*4))
    lengths=[]
    for k in range(N):
        pos=len(out)
        struct.pack_into('<I',out,16+4*k,pos)
        frame=memoryview(raw)[16+6*S*k:16+6*S*(k+1)]
        for row in range(H):
            q=row*W
            ink=[x for x in range(W) if frame[2*S+q+x]]
            x=ink[0] if ink else 0
            run=ink[-1]-x+1 if ink else 0
            out.extend((x,run))
            if run:
                for base,scale in ((0,2),(2*S,1),(3*S,3)):
                    p=base+scale*(q+x)
                    out.extend(frame[p:p+scale*run])
        lengths.append(len(out)-pos)
    struct.pack_into('<I',out,16+4*N,len(out))
    check(unpack_rows(out)==raw,'Run packing altered a source pixel')
    return bytes(out),dict(input_sha256=sha(raw),output_sha256=sha(out),
           crc32='%08x'%(zlib.crc32(out)&0xffffffff),raw_bytes=len(raw),
           span_bytes=len(out),frame_lengths=lengths,bounds=[876,335,W,H],period_ms=125)

def unpack_rows(data):
    check(struct.unpack_from('<4s6H',data)==(b'LCW1',W,H,876,335,N,125),'Wrong output geometry')
    starts=struct.unpack_from('<17I',data,16)
    check(starts[0]==84 and starts[-1]==len(data),'Bad frame spans')
    raw=bytearray(b'LCB1'+data[4:16])
    for k in range(N):
        frame=bytearray(bytes(3*S)+bytes((128,128,255))*S)
        pos,stop=starts[k:k+2]
        for row in range(H):
            check(pos+2<=stop<=len(data),'Missing span')
            x,n=data[pos:pos+2];pos+=2
            check(x+n<=W and pos+n*6<=stop,'Invalid span')
            for base,scale in ((0,2),(2*S,1),(3*S,3)):
                p=base+scale*(row*W+x)
                frame[p:p+scale*n]=data[pos:pos+scale*n]
                pos+=scale*n
        check(pos==stop,'Unexpected trailing pixels')
        raw.extend(frame)
    return bytes(raw)

def build(art_stage,original_idle):
    raw,proof=generate((art_stage/'courtyard.lwfa').read_bytes(),original_idle.read_bytes(),
                       (art_stage/'lighting/cat.walk.lwn').read_bytes())
    data,report=pack_rows(raw)
    check(sha(data)==PACKED and len(data)==261232 and report['crc32']=='e707bb9e',
          'Generated clip does not match the optional reader')
    report['keys']=proof['keys']
    return data,report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('art_stage',type=Path,help='R1 courtyard.lwfa plus P2 lighting/cat.walk.lwn')
    p.add_argument('original_idle',type=Path,help='Original weather/room-cat-bed-idle.lwbm')
    p.add_argument('new_test_root',type=Path,help='A fresh isolated host-only output folder')
    a=p.parse_args()
    if a.new_test_root.exists() or a.new_test_root.is_symlink():
        p.error('Use a new directory, not the original card or project')
    data,report=build(a.art_stage,a.original_idle)
    a.new_test_root.mkdir(parents=True,exist_ok=False)
    out=a.new_test_root/'weather/room-cat-wake.lwbm'
    out.parent.mkdir(exist_ok=False)
    with out.open('xb')as stream:stream.write(data)
    check(out.read_bytes()==data,'Readback failed')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
