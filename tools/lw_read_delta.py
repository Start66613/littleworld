#!/usr/bin/env python3
"""R5D1 eye + braid impression atlas. Generate locally from the validated R4b bank. The R5 reference exists only in memory.
Does not modify or include the actor bank. Requires the previously delivered R1 codec.
"""
import argparse,struct,zlib,hashlib,json
from pathlib import Path
import numpy as np
from PIL import Image
import lz4.block
import lw_actor_ink as codec
R4B='6c2228b4234f1abb2d05669f0c88befd73c0b00148af95e43fc3facec64bd7c1'
R5='8504044f0ce502b2850924618133526a998cdc6a96d41d06ce746dcd3ac44cd0'
HEADER=struct.Struct('<4sIIIHHHHHHI')
def require(test,info):
    if not test:raise ValueError(info)
def read(a,b):
    require(codec.sha(a)==R4B and codec.sha(b)==R5,'Requires R4b and full R5')
    before=codec.inspect(a);after=codec.inspect(b)
    require([key for key in before if before[key]!=after[key]]==[(1,11)],'Unexpected slot')
    meta,raw=after[1,11]
    require(meta==(106,210,52,210,20,125),'Unexpected READ')
    frames=[np.asarray(codec.un565(f,106,210))for f in codec.unpacked(meta,raw)]
    require(np.array_equal(frames[0],frames[-1]),'Neutral anchor')
    return frames,zlib.crc32(before[1,11][1]),struct.unpack_from('<I',a,12)[0]

def tile(frame,x,y):
    p=frame[y:y+8,x:x+8]
    pad=np.zeros((8,8,4),'u1')
    pad[:p.shape[0],:p.shape[1]]=p
    return codec.packed(Image.fromarray(pad))

def generate(a,b):
    frames,basecrc,bankcrc=read(a,b)
    table=bytearray();dictionary={}
    grid=[]
    for y in range(0,210,8):
        for x in range(0,106,8):
            patches=[tile(f,x,y) for f in frames]
            if len(set(patches))==1:continue
            ids=[0 if p==patches[0] else dictionary.setdefault(p,len(dictionary)+1) for p in patches]
            require(max(ids)<256 and ids[0]==ids[-1]==0,'Palette overflow')
            table+=bytes([x//8,y//8]+ids)
            grid.append((x,y,ids))
    pack=bytearray()
    offsets=[0]
    for part in dictionary:
        raw=lz4.block.compress(part,store_size=False,mode='high_compression',compression=12)
        require(lz4.block.decompress(raw,uncompressed_size=192)==part,'LZ4 tile mismatch')
        pack+=raw;offsets.append(len(pack))
    require(len(pack)<65536,'Offset overflow')
    body=bytes(table)+struct.pack('<'+'H'*len(offsets),*offsets)+bytes(pack)
    header=HEADER.pack(b'R5D1',len(body)+32,zlib.crc32(body),bankcrc,106,210,20,125,
                       len(grid),len(dictionary),basecrc)
    data=header+body
    # Deliberately jump across blink, braid and loop seam, not just adjacent frames.
    out=frames[0].copy()
    memo=list(dictionary)
    previous=0
    for key in list(range(20))+[4,12,0,3,11,18,19,1,16,6,15,8,10,17,0]:
        for x,y,ids in grid:
            if ids[key]==ids[previous]:continue
            cell=memo[ids[key]-1] if ids[key] else tile(frames[0],x,y)
            patch=np.asarray(codec.un565(cell,8,8))
            q=out[y:y+8,x:x+8]
            q[:]=patch[:q.shape[0],:q.shape[1]]
        require(np.array_equal(out,frames[key]),('Tile mismatch',key))
        previous=key
    details=dict(bytes=len(data),sha256=codec.sha(data),crc32=hex(zlib.crc32(data)),
                 content_crc32=hex(zlib.crc32(body)),base_crc32=hex(basecrc),bank_crc32=hex(bankcrc),
                 locations=len(grid),variants=len(dictionary),index_bytes=len(table)+2*len(offsets),
                 packed_cell_bytes=len(pack),full_bank_growth=len(b)-len(a),
                 max_active_per_transition=max(sum(ids[i]!=ids[i-1]for x,y,ids in grid)for i in range(20)))
    return data,details

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for n in ('r4b','new_file'):parser.add_argument(n,type=Path)
    args=parser.parse_args()
    from lw_read_still import make
    r4b=args.r4b.read_bytes()
    full,_=make(r4b)
    data,report=generate(r4b,full)
    require(len(data)==26121 and codec.sha(data)=='5645cfc228af643bb37810993a1d82d88f1eb5a961e97de53c595dbb1619e8e7',
            'Unrecognized compressor build: do not use this sidecar')
    args.new_file.parent.mkdir(parents=True,exist_ok=True)
    with args.new_file.open('xb')as f:f.write(data)
    require(args.new_file.read_bytes()==data,'Disk readback')
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
