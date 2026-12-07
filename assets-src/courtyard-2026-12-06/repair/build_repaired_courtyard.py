"""Build a local courtyard repair from the accepted plates and reviewed motion frames."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from hashlib import sha256
from pathlib import Path
import json
import struct

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent
ACCEPTED = HERE.parent / "runtime/preview/littleworld"
ART = ROOT / "build/courtyard-gen"
OUTPUT = HERE / "littleworld"
HEADER = struct.Struct("<8sHHI")
RECORD = struct.Struct("<12sHHHHHHHHI")
PALETTE_HEADER = struct.Struct("<8sHHI")
DEFAULT_BREATH = HERE.parent / "runtime/pose-review/courtyard-breath.lwfa"
BREATH_SHA256 = "961f7bd7478ab1cc35e1c8e387b8159bc27cd60c841ed9c0ddd9abba5738658f"
EXPECTED = {
    "courtyard-day.lwr": "440d4758719b824fd2a6f2d1597396c2c4cf3afb3755ebc3ee711df635eace71",
    "courtyard-night.lwr": "8bfa74ffbaea272037e6f87892aac1edd2983e393e9a059186aace1f346c988e",
    "courtyard.lwfa": "405b69a158a3565c29b7e9cb3e5a195d3ae6b3c53e3c045ea4e88a0b0d592dd2",
}


@dataclass(frozen=True)
class Clip:
    row: tuple
    data: bytes

    @property
    def name(self):
        return self.row[0].rstrip(b"\0").decode("ascii")


def digest(data):
    return sha256(data).hexdigest()


def checked(path):
    data = path.read_bytes()
    if path.name in EXPECTED and digest(data) != EXPECTED[path.name]:
        raise ValueError(f"{path}: accepted input changed")
    return data


def parse(data):
    magic, version, count, length = HEADER.unpack_from(data)
    if magic != b"LWFA0001" or version != 1 or length != len(data):
        raise ValueError("bad LWFA header")
    clips = []
    for i in range(count):
        row = RECORD.unpack_from(data, HEADER.size + i * RECORD.size)
        _, frames, w, h, ax, ay, _, ms, _, start = row
        frame_bytes = w * h * 3
        end = start + frames * frame_bytes
        if frames > 1 and frame_bytes % 2:
            raise ValueError("multi-frame RGB565A8 pixels need even alignment")
        if not (1 <= frames <= 32 and w > 0 and h > 0 and ax <= w and ay <= h and ms >= 20
                and start % 2 == 0 and start >= HEADER.size + count * RECORD.size and end <= len(data)):
            raise ValueError("bad LWFA record geometry or offset")
        clips.append(Clip(row, data[start:end]))
    if len({clip.name for clip in clips}) != len(clips):
        raise ValueError("duplicate clip")
    return clips


def decode(clip, i=0):
    _, _, w,h, _,_, _,_,_,_ = clip.row
    pixels = w*h
    data = clip.data[i*pixels*3:(i+1)*pixels*3]
    image = Image.frombytes("RGB", (w,h), data[:2*pixels], "raw", "BGR;16")
    image.putalpha(Image.frombytes("L", (w,h), data[2*pixels:]))
    return image


def encode(image):
    rgba = np.asarray(image)
    r,g,b = rgba[:,:,:3].astype(np.uint16).transpose((2,0,1))
    color = ((r>>3)<<11 | (g>>2)<<5 | b>>3).astype("<u2")
    return color.tobytes() + rgba[:,:,3].tobytes()


def make_clip(name, images, anchor, ms):
    w,h = images[0].size
    for image in images:
        if image.size != (w,h) or image.mode != "RGBA":
            raise ValueError(f"{name}: one fixed RGBA canvas required")
        x0,y0,x1,y1 = image.getchannel("A").getbbox()
        if not (x0>0 and y0>0 and x1<w and y1<h):
            raise ValueError(f"{name}: alpha touches final canvas edge")
    return Clip((name.encode("ascii").ljust(12,b"\0"),len(images),w,h,*anchor,0,ms,0,0),
                b"".join(encode(im) for im in images))


def source_frames(name):
    source, = sorted((ART/f"anim-{name}").glob("*/meowa_animation.webp"))
    with Image.open(source) as anim:
        if anim.mode!="RGBA" or anim.n_frames!=8:
            raise ValueError(f"{source}: unexpected reviewed asset")
        result = []
        for index in range(anim.n_frames):
            anim.seek(index)
            result.append(anim.copy())
    return result, digest(source.read_bytes())


def blank(size):
    return Image.new("RGBA", size, (0,0,0,0))


def mirrored(images, anchor):
    return [im.transpose(Image.Transpose.FLIP_LEFT_RIGHT) for im in images], (images[0].width-1-anchor[0],anchor[1])


def mirror_original(clip, name):
    _, frames, width, height, anchor_x, *clock = clip.row
    if frames != 1:
        raise ValueError(f"{clip.name}: expected one approved idle frame")
    cells = width * height
    rgb = np.frombuffer(clip.data, dtype="<u2", count=cells).reshape(height,width)
    alpha = np.frombuffer(clip.data, dtype=np.uint8, offset=cells*2).reshape(height,width)
    return Clip((name.encode("ascii").ljust(12,b"\0"),frames,width,height,width-1-anchor_x,*clock),
                rgb[:,::-1].tobytes()+alpha[:,::-1].tobytes())


def manually_restore_edge(oriented, face):
    """Extend a narrow opaque edge by two or three strokes of the nearby contour."""
    indices = np.flatnonzero(oriented[0,:,3] >= 32)
    if len(indices)==0:
        return []
    if len(indices)>22 or (np.diff(indices)>2).any():
        raise ValueError(f"{face}: boundary is too wide or irregular for a small contour repair")
    left,right = int(indices[0]),int(indices[-1])
    center = (left+right)/2
    radius = (right-left+1)/2
    widths = ((.72,.35,.12) if radius>=6 else (.52,.18))
    rows = []
    for depth, scale in enumerate(widths):
        row = np.zeros_like(oriented[0])
        for x in range(left,right+1):
            distance = abs(x-center)
            coverage = np.clip(radius*scale+.5-distance,0,1)
            if coverage<=0:
                continue
            inner = coverage >= .96 and distance <= radius*scale-1 and depth==0
            color = oriented[0,x,:3].astype(np.float32)
            # Keep the new transition at the same dark contour weight as the dog.
            shade = .90 if inner else .58
            row[x,:3] = np.rint(color*shade).astype(np.uint8)
            row[x,3] = round(int(oriented[0,x,3])*coverage)
        rows.append(row)
    return rows


def dog_restore(frame):
    source=np.asarray(frame)
    h,w=source.shape[:2]
    margin=5
    repaired=np.zeros((h+2*margin,w+2*margin,4),dtype=np.uint8)
    repaired[margin:margin+h,margin:margin+w]=source
    specs=[
        ("top",source,repaired, w),
        ("bottom",source[::-1],repaired[::-1],w),
        ("left",source.transpose(1,0,2),repaired.transpose(1,0,2),h),
        ("right",source.transpose(1,0,2)[::-1],repaired.transpose(1,0,2)[::-1],h),
    ]
    added=0
    for face, oriented, target, extent in specs:
        rows=manually_restore_edge(oriented,face)
        for depth,row in enumerate(rows, 1):
            target[margin-depth,margin:margin+extent]=row
            added+=int(np.count_nonzero(row[:,3]))
    if not np.array_equal(repaired[margin:margin+h,margin:margin+w],source):
        raise ValueError("dog repair modified source pixels")
    return Image.fromarray(repaired),added


def accepted_slime_hop(idle):
    box=idle.getchannel("A").getbbox()
    body=idle.crop(box)
    sizes=[body.size,(54,33),(48,42),(50,40),(55,34),(52,37),body.size]
    frames=[]
    for size in sizes:
        image=blank((60,48))
        draw=body if size==body.size else body.resize(size,Image.Resampling.BICUBIC)
        image.paste(draw,((image.width-draw.width)//2,44-draw.height))
        frames.append(image)
    return frames,(30,43)


def pack(clips):
    table_start = HEADER.size + len(clips)*RECORD.size
    table=bytearray()
    payload=bytearray()
    for clip in clips:
        if len(payload)%2:
            payload.append(0)
        table.extend(RECORD.pack(*clip.row[:-1], table_start+len(payload)))
        payload.extend(clip.data)
    length=table_start+len(payload)
    return HEADER.pack(b"LWFA0001",1,len(clips),length)+table+payload


def write_atomic(path, data):
    stage=path.with_suffix(path.suffix+".stage")
    stage.write_bytes(data)
    stage.replace(path)


def strip(clips, name, path):
    frames=[image for clip in clips for image in [decode(clip,i) for i in range(clip.row[1])]]
    w,h=frames[0].size
    sheet=Image.new("RGB",(len(frames)*(w+10)*2, h*2+28),"#e5c29a")
    labels=ImageDraw.Draw(sheet)
    for i,image in enumerate(frames):
        scale=image.resize((2*w,2*h),Image.Resampling.NEAREST)
        x=i*(w+10)*2+8
        sheet.paste(scale,(x,22),scale)
        labels.text((x,4),f"{name} {i+1}",fill="#191211")
    sheet.save(path)


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--breath",type=Path,default=DEFAULT_BREATH,help="Approved narrow alpha breathing asset")
    cli.add_argument("--omit-dog-walk",action="store_true")
    args=cli.parse_args()
    OUTPUT.mkdir(parents=True,exist_ok=True)
    review=HERE/"review"
    review.mkdir(exist_ok=True)
    original=parse(checked(ACCEPTED/"courtyard.lwfa"))
    known={clip.name:clip for clip in original}
    for name in ("courtyard-day.lwr","courtyard-night.lwr"):
        data=checked(ACCEPTED/name)
        if PALETTE_HEADER.unpack_from(data)!=(b"LWSR0001",1024,600,0) or len(data)!=1228816:
            raise ValueError(f"{name}: wrong background format")
        write_atomic(OUTPUT/name,data)
    clips=list(original)

    cat,cat_sha=source_frames("cat")
    cat_indices=(0,4,5,6)
    cat_motion=[]
    cat_anchor=(37,74)
    for i in cat_indices:
        source=cat[i]
        bbox=source.getchannel("A").getbbox()
        if bbox is None:
            raise ValueError("empty cat frame")
        left,top,right,bottom=bbox
        if min(left,top,source.width-right,source.height-bottom)<=0:
            raise ValueError("cat source frame clips")
        frame=blank((77,82))
        frame.paste(source,(3,3))
        cat_motion.append(frame)
    clips.append(make_clip("cat.walk",cat_motion,cat_anchor,115))
    left,left_anchor=mirrored(cat_motion,cat_anchor)
    clips.append(make_clip("cat.left",left,left_anchor,115))

    dog,dog_sha=source_frames("dog")
    dog_indices=(3,4,5,6,7)
    additions=[]
    if not args.omit_dog_walk:
        dog_motion=[]
        dog_anchor=(59,81)
        for i in dog_indices:
            frame,added=dog_restore(dog[i])
            dog_motion.append(frame)
            additions.append(added)
        clips.append(make_clip("dog.walk",dog_motion,dog_anchor,115))
        left,left_anchor=mirrored(dog_motion,dog_anchor)
        clips.append(make_clip("dog.left",left,left_anchor,115))

    clips.append(mirror_original(known["cat"],"cat.idleL"))
    clips.append(mirror_original(known["dog"],"dog.idleL"))
    slime_motion,slime_anchor=accepted_slime_hop(decode(known["slime"]))
    clips.append(make_clip("slime.walk",slime_motion,slime_anchor,85))
    dragon=decode(known["dragon"]).resize((238,111),Image.Resampling.BICUBIC)
    padded=blank((256,144))
    padded.paste(dragon,(9,16))
    gliding=[padded.rotate(turn,resample=Image.Resampling.BICUBIC) for turn in (0,-4,-8)]
    clips.append(make_clip("dragon.glide",gliding,(128,72),500))

    breath_raw=args.breath.read_bytes()
    if digest(breath_raw)!=BREATH_SHA256:
        raise ValueError(f"{args.breath}: breathing pack differs from reviewed source")
    breath=parse(breath_raw)
    if {clip.name for clip in breath}!={"couple.day","couple.night"}:
        raise ValueError("only the approved alpha breathing overlay can be appended")
    clips.extend(breath)
    result=pack(clips)
    verified=parse(result)
    if any(after.row[:-1]!=before.row[:-1] or after.data!=before.data
           for after,before in zip(verified,clips)) or len(verified) != len(clips):
        raise ValueError("a clip changed during packing")
    if len(result)>1_900_000:
        raise ValueError("unexpected repair pack size")
    out_path = OUTPUT/"courtyard.lwfa"
    write_atomic(out_path,result)
    import sys
    sys.dont_write_bytecode = True
    sys.path.insert(0,str(ROOT/"tools"))
    from validate_character_pack import load
    readback, _, problems = load(out_path)
    if problems or readback != result:
        raise ValueError(f"independent LWFA format validation failed: {problems}")

    report={
        "pack_sha256":digest(result),"pack_bytes":len(result),"original_clips_unchanged":True,"breath_source_sha256":BREATH_SHA256,
        "background_sha256":{name:EXPECT for name,EXPECT in EXPECTED.items() if name.endswith(".lwr")},
        "motion_sources":{"cat_sha256":cat_sha,"cat_zero_based_frames":cat_indices,"dog_sha256":dog_sha,
                          "dog_zero_based_frames":dog_indices if additions else (),
                          "dog_completed_contour_pixels":additions},
        "clips":{clip.name:{"frames":clip.row[1],"size_px":clip.row[2:4],
                           "anchor_px":clip.row[4:6],"frame_ms":clip.row[7]} for clip in verified},
    }
    (review/"verification.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    for clip in verified:
        if clip.name in {"cat.walk","dog.walk","slime.walk","dragon.glide"}:
            strip([clip],clip.name,review/(clip.name+".png"))
    print(json.dumps(report,ensure_ascii=False))


if __name__=="__main__":
    main()