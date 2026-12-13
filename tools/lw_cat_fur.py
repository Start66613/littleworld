#!/usr/bin/env python3
"""Little World: two cat walk light-response maps for the R1 art.

The native Lambert shader consumes signed RGB888 vectors *without*
normalization. Their lengths encode material response, not just direction.
This art is specific to that shader; do not normalize it before deployment.
"""
import argparse,hashlib,json,struct
from pathlib import Path
import numpy as np

ATLAS='97aa334a8bb18977308b01bf638138ec5260f3fd392cc81088cc0e6901050767'
SOURCE={'cat.walk':'b430e7015f062f086d688bf75bc19fa8fcfe8ae7e3627dfe34863d36ace020da',
        'cat.left':'77fe13bd7137a106afb6797dd4e082780596d94c12a0c47f89eb135633c463f8'}
W,H,N=77,82,4
def sha(b):return hashlib.sha256(b).hexdigest()
def check(test,msg):
    if not test:raise ValueError(msg)

def lookup(atlas,name):
    magic,version,count,size=struct.unpack_from('<8sHHI',atlas)
    check((magic,version,size)==(b'LWFA0001',1,len(atlas)) and 0<count<=48,'Bad atlas')
    for i in range(count):
        row=struct.unpack_from('<12s8HI',atlas,16+i*32)
        if row[0].rstrip(b'\0')!=name.encode('ascii'):continue
        check(row[1:4]==(N,W,H) and row[4:6]==((37 if name=='cat.walk' else 39),74),
              'Unexpected walking canvas')
        start=row[-1]
        cells=np.frombuffer(atlas,'u1',offset=start,count=3*W*H*N).reshape(N,-1)
        rgb=cells[:,:2*W*H].copy().view('<u2').reshape(N,H,W).astype(np.int64)
        alpha=cells[:,2*W*H:].reshape(N,H,W)
        check(np.all((alpha==0)|(alpha==255)),'Expected the R1 hard walk mask')
        return (rgb>>11)<<3,((rgb>>5)&63)<<2,alpha>0
    raise ValueError('Missing '+name)

def round_div(a,d):
    return np.where(a>=0,(a+d//2)//d,-((-a+d//2)//d))

def coat(blob,channels):
    check(len(blob)==16+3*W*H*N and struct.unpack_from('<8s4H',blob)==(b'LWNM0001',W,H,N,0),
          'Bad LWNM header or size')
    v=np.frombuffer(blob,'u1',offset=16).reshape(N,H,W,3).astype(np.int64)-128
    x,y,z=np.moveaxis(v,3,0)
    red,green,opaque=channels
    check((z[opaque]>0).all(),'Missing forward-facing normals')
    # Blend by native fur value. Keep the pupil, dark ear tufts and outline
    # firm. Reduce direct frontal response on ginger and cream clusters.
    # Tip these toward the high rim so the steeper outdoor lantern still
    # catches ear and shoulder form when switching from stand to walk.
    w=(red-106).clip(0,104)*(320+(green-80).clip(0,80))
    w[~opaque]=0
    d=104*400*100
    painted=np.stack([round_div(x*(d-8*w),d),
                      round_div(y*d+(38*z-28*y)*w,d),
                      round_div(z*(d-73*w),d)],axis=-1)
    check(np.all((painted>=-128)&(painted<=127)) and np.all(painted[...,2]>0),
          'Out-of-range or fallback vector')
    check(np.array_equal(v[~opaque],painted[~opaque]),'Changed transparent gutter')
    check(np.array_equal(v[red<=106],painted[red<=106]),'Changed dark inks')
    data=blob[:16]+(painted+128).astype('u1').tobytes()
    check(len(data)==len(blob),'Unexpected allocation change')
    return data,painted

def make(stage):
    atlas=(stage/'courtyard.lwfa').read_bytes()
    check(sha(atlas)==ATLAS,'Expected reviewed R1 atlas')
    result={};detail={};maps={};masks={}
    for name,digest in SOURCE.items():
        key='lighting/'+name+'.lwn'
        raw=(stage/key).read_bytes()
        check(sha(raw)==digest,'Unexpected normal field: '+name)
        channels=lookup(atlas,name)
        data,m=coat(raw,channels)
        result[key]=data;maps[name]=m;masks[name]=channels[-1]
        before=np.frombuffer(raw,'u1',offset=16).reshape(m.shape).astype(np.int64)-128
        changed=np.any(before!=m,axis=-1)
        detail[key]=dict(input_sha256=digest,output_sha256=sha(data),bytes=len(data),
                         painted_cells=changed.sum(axis=(1,2)).tolist())
    a,b=maps['cat.walk'],maps['cat.left'][:,:,::-1]
    ok=masks['cat.walk']
    check(np.array_equal(ok,masks['cat.left'][:,:,::-1]),'Mirrored paw UV mismatch')
    check(np.max(np.abs(a[...,0][ok]+b[...,0][ok]))<=1 and
          np.array_equal(a[...,1:][ok],b[...,1:][ok]),'Mirrored response mismatch')
    return result,dict(atlas_sha256=ATLAS,shape=[W,H],frames=N,delta_bytes=0,fields=detail)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('stage',type=Path);p.add_argument('output',type=Path)
    a=p.parse_args()
    if a.output.exists() or a.output.is_symlink():p.error('Use a separate new output directory')
    files,report=make(a.stage)
    a.output.mkdir(parents=True);(a.output/'lighting').mkdir()
    for key,data in files.items():
        with (a.output/key).open('xb') as f:f.write(data)
        check((a.output/key).read_bytes()==data,'Readback failed')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
