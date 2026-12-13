"""Only the R1 bank codec, intentionally no writer CLI."""
import struct,zlib,hashlib
from PIL import Image
import numpy as np

DESC = struct.Struct("<BBHHhhHHIIH")

HEADER = struct.Struct("<4sHHII")

MAX_BYTES = 5*1024*1024

def sha(data):
    return hashlib.sha256(data).hexdigest()

def verify(test, message):
    if not test:
        raise ValueError(message)

def un565(data,w,h):
    rgb = np.frombuffer(data,"<u2",count=w*h)
    a = np.frombuffer(data,"u1",count=w*h,offset=2*w*h)
    p = np.stack(((rgb>>11)<<3, ((rgb>>5)&63)<<2, (rgb&31)<<3, a),axis=-1)
    return Image.fromarray(p.astype("u1").reshape(h,w,4))

def packed(im):
    p=np.array(im,dtype=np.uint16)
    c=((p[...,0]>>3)<<11)|((p[...,1]>>2)<<5)|(p[...,2]>>3)
    c[p[...,3]==0]=0
    return c.astype("<u2").tobytes()+p[...,3].astype("u1").tobytes()

def inspect(blob):
    magic,version,n,size,crc = HEADER.unpack_from(blob)
    verify(magic==b"L6A1" and version==1 and 0<n<=30 and size==len(blob)<=MAX_BYTES
            and crc==zlib.crc32(blob[16:]),"Invalid bank header/CRC")
    records={}
    next_at=16+n*24
    for i in range(n):
        a,k,w,h,ax,ay,count,ms,off,length,pad=DESC.unpack_from(blob,16+i*24)
        verify(0<=a<=1 and k<15 and (a,k) not in records and not pad and off==next_at and
               2<=w<=224 and w%2==0 and 0<h<=240 and 0<=ax<w and 0<=ay<=h and
               1<=count<=32 and 32<=ms<=500 and (count+1)*4<length<=len(blob)-off,"Invalid bank entry")
        block=blob[off:off+length]
        loc=struct.unpack_from(f"<{count+1}I",block)
        verify(loc[0]==4*(count+1) and loc[-1]==length and all(a<b for a,b in zip(loc,loc[1:])),"Invalid offsets")
        records[(a,k)]=((w,h,ax,ay,count,ms),block)
        next_at+=length
    verify(next_at==size and len(records)==24,"Unexpected set of clips")
    return records

def unpacked(meta,block):
    import lz4.block
    w,h,_,_,n,_=meta
    loc=struct.unpack_from(f"<{n+1}I",block)
    raw=[lz4.block.decompress(block[i:j],uncompressed_size=w*h*3) for i,j in zip(loc,loc[1:])]
    verify(all(len(b)==w*h*3 for b in raw),"Short frame")
    return raw

def reblock(meta,frames):
    import lz4.block
    w,h,ax,ay,n,ms=meta
    out=bytearray(4*(len(frames)+1))
    for i,im in enumerate(frames):
        verify(im.size==(w,h),"Canvas changed")
        raw=packed(im)
        data=lz4.block.compress(raw,store_size=False,mode="high_compression",compression=10)
        verify(lz4.block.decompress(data,uncompressed_size=len(raw))==raw,"LZ4 mismatch")
        struct.pack_into("<I",out,4*i,len(out))
        out.extend(data)
    struct.pack_into("<I",out,len(frames)*4,len(out))
    return (w,h,ax,ay,len(frames),ms),bytes(out)

def repack(records):
    pos=16+len(records)*24
    buf=bytearray()
    for key,(meta,block) in records.items():
        buf.extend(DESC.pack(*key,*meta,pos,len(block),0))
        pos+=len(block)
    for _,block in records.values():buf.extend(block)
    return HEADER.pack(b"L6A1",1,len(records),pos,zlib.crc32(buf))+buf
