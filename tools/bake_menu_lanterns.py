#!/usr/bin/env python3
"""Little World: original two-pixel UI artwork, no external source art.

Run from any directory: python tools/bake_menu_lanterns.py [--export DIR]
The checked-in ROM data suffices for host & firmware builds; Pillow is only
needed to author the atlas. Never quantize UI text or the destination frame.
"""
from argparse import ArgumentParser
from pathlib import Path
from random import Random
import struct
from PIL import Image, ImageDraw

TARGET = Path(__file__).resolve().parents[1] / "firmware/components/lw_ui/src/lw_v5_menu_art.inc"


class Pixels:
    """Tiny integer-coordinate brushes. Transparent outside the silhouette."""
    def __init__(self, w, h):
        self.image = Image.new('RGBA', (w, h))
        self.d = ImageDraw.Draw(self.image)

    def box(self, x, y, w, h, color):
        if w > 0 and h > 0:
            self.d.rectangle((x,y,x+w-1,y+h-1), fill=color)

    def dot(self, x, y, c):
        self.d.point((x,y),c)

    def line(self, c, *pts):
        self.d.line(pts,c)

    def disc(self, x, y, rx, ry, c):
        self.d.ellipse((x-rx,y-ry,x+rx,y+ry),c)

    def fill(self, c, *pts):
        self.d.polygon(pts,c)

    def star(self, x, y, c, tip):
        self.box(x-1,y,3,1,c)
        self.box(x,y-2,1,5,c)
        self.dot(x,y,tip)

    def stencil(self, x, y, palette, *rows):
        for j,row in enumerate(rows):
            for i,code in enumerate(row):
                if code != '.':
                    self.dot(x+i,y+j,palette[code])


A = '#ffcf82'
B = '#c98253'
C = '#ffefbc'
D = '#734756'
E = '#f48a87'
F = '#a74c5a'
G = '#9ed9ce'
H = '#6098aa'
I = '#365e78'
J = '#fff6da'
K = '#533b46'
L = '#9aafc8'
M = '#d5e9f0'
N = '#8cb66c'
T = (0,0,0,0)


def miniature(name):
    p = Pixels(16,16)
    if name == 'clock':
        p.stencil(0,0,{'a':A,'b':B,'c':C,'k':K,'r':E,'e':F,'d':D,'h':J},
                '.......bb.......',
                '..rrr..cc..rrr..',
                '.rhrrraaaarrhrr.',
                '.rreeaccccceerr.',
                '.eeachhhhhhcbee.',
                '..achhhkhhhhcb..',
                '..achhhkhhhhcb..',
                '..achhhkhhhhcb..',
                '..achhhkkkhhcb..',
                '..achhhhhhhhcb..',
                '..bachhhhhhcbb..',
                '...bachhhhcbb...',
                '....bbaaaabb....',
                '...bb.bbbb.bb...',
                '..cc........cc..')
    elif name == 'heart':
        p.stencil(0,1,{'o':F,'t':'#ffd9bd','r':E,'h':J,'s':'#e6636c','w':'#ffadb0'},
            '...ooo....ooo...',
            '..owwwo..owwwo..',
            '.owhhwwoowwwwso.',
            '.owhwwwwwwrrrso.',
            '.owwrrrrrrrrrso.',
            '.orrrrrrrrrrsso.',
            '..orrrrrrrrsso..',
            '...orrrrrrsso...',
            '....orrrrsso....',
            '.....orrsso.....',
            '......osso......',
            '.......oo.......')
    elif name == 'photos':
        p.box(3,1,12,11,B)
        p.box(4,2,10,9,A)
        p.box(1,3,12,11,C)
        p.box(2,4,10,7,H)
        p.box(2,4,10,4,G)
        p.box(8,5,2,2,J)
        p.fill(I,(2,10),(5,6),(9,10))
        p.fill('#518568',(5,10),(10,7),(11,8),(11,10))
        p.line(N,(6,10),(10,7),(11,8))
        p.box(2,12,4,1,A)
    elif name == 'moon':
        p.disc(7,8,6,6,B)
        p.disc(7,7,6,6,A)
        p.disc(8,7,5,6,C)
        p.disc(10,5,5,5,T)
        p.star(11,5,A,J)
        p.dot(14,9,J)
    elif name == 'sun':
        for x,y,u,v in ((7,0,7,2),(7,12,7,14),(0,7,2,7),(12,7,14,7),
                        (2,2,3,3),(11,11,12,12),(2,12,3,11),(11,3,12,2)):
            p.line(A,(x,y),(u,v))
        p.disc(7,7,4,4,B)
        p.disc(7,7,3,3,A)
        p.line(J,(5,7),(5,6),(7,5))
        p.box(6,9,3,1,'#f3a24f')
    elif name in ('speaker','mute'):
        p.box(1,6,3,5,B)
        p.box(1,6,2,4,A)
        p.fill(A,(3,6),(7,2),(8,2),(8,13),(7,13),(3,10))
        p.line(C,(3,6),(7,2))
        p.line(B,(3,10),(7,13),(8,13))
        p.box(7,4,1,8,C)
        if name == 'speaker':
            p.line(G,(10,5),(11,6),(11,9),(10,10))
            p.line(H,(12,3),(14,5),(14,10),(12,12))
            p.line(M,(12,3),(14,5))
        else:
            p.line(E,(10,5),(14,10))
            p.line(E,(14,5),(10,10))
    elif name == 'files':
        p.box(1,3,6,3,B)
        p.box(1,5,13,8,B)
        p.box(3,4,10,4,J)
        p.box(4,5,6,1,H)
        p.fill(A,(1,7),(14,7),(13,12),(1,12))
        p.box(1,7,13,1,C)
        p.box(3,10,4,1,B)
    elif name == 'weather':
        p.disc(5,5,4,4,B)
        p.disc(5,5,3,3,A)
        p.line(J,(3,5),(3,4),(5,3))
        p.disc(9,8,4,4,M)
        p.disc(5,10,3,3,M)
        p.disc(12,10,3,3,L)
        p.box(4,10,10,4,L)
        p.box(3,9,9,3,M)
        p.line(J,(3,9),(4,8),(6,8),(7,6),(10,5))
    elif name == 'card':
        p.fill(I,(3,1),(10,1),(13,4),(13,14),(3,14))
        p.fill(H,(3,1),(10,1),(12,3),(12,13),(3,13))
        for x in (4,6,8,10):
            p.box(x,2,1,4,A)
            p.dot(x,2,C)
        p.box(4,8,8,4,M)
        p.box(5,9,6,1,H)
    elif name == 'more':
        for y,x,col,shade,top in ((3,5,A,B,C),(8,10,G,H,M),(13,6,E,F,'#ffd1bb')):
            p.box(1,y,14,1,L)
            p.disc(x,y,2,2,shade)
            p.disc(x,y-1,2,2,col)
            p.box(x-1,y-2,2,1,top)
    elif name == 'info':
        p.disc(7,8,6,6,H)
        p.disc(7,7,6,6,G)
        p.box(7,3,2,2,I)
        p.box(7,7,2,5,I)
        p.box(6,7,3,1,I)
        p.box(6,11,4,1,I)
    elif name == 'effects':
        p.fill(A,(5,2),(7,7),(11,8),(7,10),(5,14),(4,10),(0,8),(4,7))
        p.star(5,8,C,J)
        p.star(12,3,G,J)
        p.dot(13,12,A)
    elif name == 'wind':
        p.line(M,(1,6),(9,6),(11,4),(10,2),(8,2),(7,3))
        p.line(G,(3,9),(13,9),(14,8),(14,6),(13,5))
        p.line(H,(1,11),(9,11),(10,12),(9,14),(7,14))
        p.dot(2,3,G)
    elif name == 'music':
        p.fill(B,(4,4),(13,1),(13,11),(12,11),(12,5),(5,7),(5,13),(4,13))
        p.fill(A,(4,4),(13,1),(13,3),(4,6))
        p.line(C,(4,4),(13,1))
        p.disc(3,12,2,2,A)
        p.disc(11,10,2,2,A)
        p.box(2,11,2,1,C)
        p.box(10,9,2,1,C)
    elif name == 'temp':
        p.disc(6,11,4,4,H)
        p.disc(6,10,4,4,M)
        p.disc(6,3,2,2,M)
        p.box(4,3,5,7,M)
        p.box(5,3,2,9,E)
        p.disc(6,11,2,2,'#e16b64')
        for y in (3,5,7):
            p.box(10,y,3 if y%3==0 else 2,1,G)
        p.dot(5,10,C)
    elif name == 'auto':
        p.disc(7,8,7,7,B)
        p.disc(7,7,7,7,A)
        p.disc(7,7,6,6,I)
        p.disc(7,7,5,5,'#2e4a57')
        for x,y in ((7,2),(7,12),(2,7),(12,7)):
            p.dot(x,y,C)
        p.fill(M,(3,11),(5,6),(8,9))
        p.fill(E,(11,3),(5,6),(8,9))
        p.line(J,(7,7),(10,4))
        p.dot(7,7,A)
    elif name == 'wifi':
        for y,x1,x2,c in ((1,1,14,G),(5,3,12,M),(9,5,10,C)):
            p.line(c,(x1,y+2),(x1+3,y),(x2-3,y),(x2,y+2))
            p.line(c,(x1,y+3),(x1+3,y+1),(x2-3,y+1),(x2,y+3))
        p.box(7,13,2,2,J)
    elif name == 'sleep':
        p.box(1,2,14,10,H)
        p.box(2,3,12,8,I)
        p.box(7,12,2,2,H)
        p.box(4,14,8,1,G)
        p.line(C,(5,5),(10,5),(5,9),(10,9))
    else:
        raise ValueError(name)
    return p.image


# Same optical position in every forecast: city behind two hills, a garden,
# a fence and a near flower bed. Local colour replaces a full-screen tint.
SKIES = {
    'clear':    ('518bce 74bade 94d9ee f9efc5','729bb4 6faea1 4c8669 3b6853 70a150 a2c75e e0db74','fff7d8 ffe698'),
    'cloudy':   ('688aba 8db9de bedeee f1e6ca','808ba6 728e9e 507e75 405d55 61996c 9fbe75 d8d97d','fff1d8 c8c9d7'),
    'overcast': ('657388 8997a9 aeb9bf d8ced0','778295 697f88 466068 374854 507a67 719381 a0b397','b6bac9 80889e'),
    'rain':     ('37476d 536a8d 7091b1 99b8ca','5b7893 446177 365962 293944 436e67 6a9791 9dc4bb','899bb7 53698a'),
    'storm':    ('242740 393754 5c5179 9e8e9e','5e5c84 484463 31344a 202435 39495b 536475 858ca6','787292 484565'),
    'snow':     ('617fa4 81a6c6 b2d0de e7edef','93a9c7 7b98af 66869b 47667c 83a7b6 c0d5de f8f4ea','ecf1f1 b8cbdc')
}


def palette(s):
    return ['#'+c for c in s.split()]


def puff(p,x,y,width,body,shade):
    p.box(x,y+1,width,2,shade)
    for a,b,r in ((0.20,1,.19),(.46,0,.24),(.71,1,.18),(.89,1,.12)):
        p.disc(x+int(a*width),y+b,int(width*r),max(1,int(width*r*.67)),body)
    p.box(x+1,y+1,width-2,2,body)
    p.box(x+2,y+3,width-3,1,shade)
    p.box(x+width-4,y+2,6,1,shade)


def garden(kind):
    p = Pixels(52,32)
    sky, land, clouds = [palette(v) for v in SKIES[kind]]
    fog, hill, trees, deep, shrubs, leaves, light = land
    snow = kind == 'snow'
    r = Random(203)
    for y,h,color in zip((0,5,12,17),(5,7,5,5),sky):
        p.box(0,y,52,h,color)
    p.box(0,21,52,11,shrubs)
    if kind in ('clear','cloudy'):
        p.disc(34,8,6,6,'#ffe794')
        p.disc(34,8,5,5,'#ffefab')
        p.disc(34,8,4,4,'#fff6ca')
        if kind == 'clear':
            for a,b,c,d in ((34,0,34,0),(27,1,28,2),(40,2,41,1),(24,8,26,8),(42,8,44,8)):
                p.line(C,(a,b),(c,d))
            puff(p,0,6,14,*clouds)
            puff(p,40,12,13,*clouds)
        else:
            puff(p,19,10,26,*clouds)
            p.box(24,11,17,1,'#dee0e7')
            puff(p,-2,6,22,*clouds)
            p.box(1,9,13,1,'#bdc3d3')
            puff(p,41,3,17,*clouds)
    else:
        puff(p,-7,4,25,*clouds)
        puff(p,9,6,32,*clouds)
        puff(p,32,3,25,*clouds)
        p.box(4,11,8,1,clouds[1])
        p.box(37,10,15,1,clouds[1])
        if kind == 'storm':
            p.fill('#e5b377',(27,3),(34,3),(28,10),(33,10),(21,23),(25,13),(21,13))
            p.fill('#fffbd2',(28,3),(32,3),(26,11),(31,11),(23,20),(27,12),(23,12))
            p.line('#ffe6ae',(25,9),(20,8),(17,11),(12,10))
    # Roofline and the same two tower blocks in the distance.
    for x,w,h in ((5,5,6),(12,4,8),(17,4,5),(32,5,4),(38,4,6),(43,5,5)):
        p.box(x,21-h,w,h,fog)
        if kind in ('rain','storm','snow'):
            p.dot(x+1,22-h,C)
            p.dot(x+2,24-h,A)
    p.fill(hill,(0,13),(12,17),(22,20),(34,18),(43,14),(51,12),(51,23),(0,23))
    for x in range(-1,54,3):
        y = r.randint(17,19) + (2 if 14 < x < 36 else 0)
        p.disc(x,y,3,2,trees)
        if snow:
            p.box(x-1,y-2,3,1,leaves)
    p.box(0,21,52,3,trees)
    p.box(0,23,52,1,leaves)
    # Pickets; wet rail on rain days, settled snow in winter.
    p.box(0,22,52,2,deep)
    p.box(0,22,52,1,light if snow else leaves)
    for x in range(1,52,8):
        p.box(x,20,2,8,deep)
        p.box(x,20,2,1,light if snow else leaves)
        p.box(x,21,1,5,trees)
    p.box(0,25,52,6,leaves if snow else shrubs)
    for x in range(0,53,4):
        y = r.randrange(25,27)
        p.box(x,y,3,1,light if snow else leaves)
    # Foreground: repeated potted plants with two rows of leaf clusters.
    for x in range(-1,54,3):
        y = r.randint(27,29) if 11 < x < 42 else r.randint(24,27)
        p.disc(x,y+3,4,4,deep)
        p.disc(x,y+1,3,2,trees if not snow else leaves)
        p.box(x-1,y-1,3,1,light if snow else leaves)
        p.box(x-1,y,2,1,light if snow else shrubs)
        if not snow and r.randrange(3) > 0:
            p.box(x,y,2,1,('#fb9b91' if kind in ('clear','cloudy') else '#dd9196'))
            p.dot(x,y-1,'#ffd7ac' if kind != 'storm' else '#c9b4bc')
    if kind in ('rain','storm'):
        r = Random(34)
        for i in range(35 if kind=='rain' else 23):
            x, y = r.randrange(53), r.randrange(30)
            if kind == 'storm' and 19 < x < 35: continue
            p.line(('#a2c4df' if i%3 else '#d3eaed') if kind=='rain' else '#a798c5',
                   (x,y),(x-1,y+r.randrange(2,5)))
    if snow:
        for x,y in [(5,5),(11,14),(22,4),(29,15),(40,7),(45,18),(26,25),(5,22)]:
            p.box(x-1,y,3,1,J)
            p.box(x,y-1,1,3,J)
        for _ in range(30):
            p.dot(r.randrange(1,51),r.randrange(1,31),J)
    # Transparent pixel-cut corners; the checked state changes the mat only.
    for j,n in enumerate((4,2,1,1)):
        for i in range(n):
            for x in (i,51-i):
                for y in (j,31-j): p.dot(x,y,T)
    return p.image


def dusk():
    """Long, transparent vignette seated on the shelf under the title."""
    p = Pixels(128,32)
    r = Random(219)
    for x,y in [(4,23),(19,9),(29,19),(57,4),(66,16),(102,6),(120,12),(111,4)]:
        p.dot(x,y,L)
    for x,y in [(12,17),(50,14),(112,9)]:
        p.star(x,y,A,J)
    p.disc(36,10,7,7,A)
    p.disc(36,9,6,6,C)
    p.disc(39,7,6,6,T)
    p.line('#4c6071',(11,29),(24,24),(28,24),(38,20),(49,24),(64,18),(79,24))
    p.fill('#384d5b',(7,31),(27,24),(38,21),(49,25),(64,19),(79,24),(99,22),(121,31))
    for x in (25,30,45,53,57,62,101,107):
        h = r.randint(3,9)
        p.box(x,30-h,4,h,'#2d4050')
        p.dot(x+1,31-h,B)
        if h>5: p.dot(x+2,34-h,A)
    for x,h in ((23,8),(41,10),(57,12),(63,16),(104,16),(111,13),(118,9)):
        for y,w in ((0,2),(4,3),(8,4)):
            top = 30-h+y
            p.fill('#35545a',(x,top),(x+w,top+5),(x-w,top+5))
            p.line('#558077',(x-w,top+5),(x,top))
            p.line('#1e353e',(x,top+2),(x+w,top+5))
    # One amber-lit casement, timber roof, side room, roof tiles, chimney.
    p.box(68,17,31,14,'#513b43')
    p.box(70,18,27,11,'#a16850')
    p.box(88,7,4,9,'#ad6b52')
    p.box(87,6,6,2,'#6b4851')
    p.box(89,5,3,1,L)
    p.box(91,3,4,1,'#657284')
    p.box(92,2,5,1,'#465765')
    p.fill('#462e3b',(65,18),(77,8),(94,8),(102,18))
    p.fill('#9e4f48',(78,8),(94,8),(101,16),(86,16))
    for i in (0,2,4,6):
        p.box(78+i,8+i,16,1,'#c97553')
        p.box(80+i,9+i,3,1,'#8b4d4a')
        p.box(89+i,9+i,2,1,'#8b4d4a')
    p.fill('#cb8755',(68,18),(77,10),(86,18))
    p.line(A,(65,18),(77,7),(87,17))
    p.line('#713c40',(65,19),(77,8),(87,18),(101,18))
    p.box(69,19,16,10,'#c98659')
    p.box(73,18,9,11,K)
    p.box(74,19,7,9,'#ffaf53')
    p.box(74,20,7,6,'#ffde83')
    p.box(75,20,5,4,J)
    p.box(77,19,1,9,'#935249')
    p.box(74,23,7,1,'#935249')
    p.box(86,20,1,9,D)
    p.box(89,20,6,6,K)
    p.box(90,21,4,4,'#eea350')
    p.box(90,22,4,2,C)
    p.box(71,29,26,2,'#764545')
    p.box(74,29,7,1,A)
    for x in list(range(6,70,4))+list(range(95,126,4)):
        y = 30 if x<20 or x>113 else r.randint(26,30)
        p.disc(x,y+2,4,3,'#294347')
        p.disc(x,y+1,2,2,'#42615c')
        p.box(x-1,y-1,2,1,'#71916b')
        if x>49 and x%3: p.dot(x,y-1,E)
    for x,y in ((54,23),(102,25),(42,28),(117,22),(17,26)):
        p.dot(x,y,A)
    return p.image


def bake(images):
    blocks = ["/* Generated by tools/bake_menu_lanterns.py. SPDX-License-Identifier: MIT */"]
    entries = []
    size = 0
    for name,im in images.items():
        w,h = im.size
        assert w % 2 == 0
        data = bytearray()
        for red,green,blue,alpha in im.get_flattened_data() if hasattr(im, 'get_flattened_data') else im.getdata():
            assert alpha in (0,255)
            data.extend(struct.pack("<H", ((red >> 3)<<11)|((green >> 2)<<5)|(blue >> 3)))
        data.extend(im.getchannel("A").tobytes())
        size += len(data)
        key = "menu_img_" + name
        blocks.append("_Alignas(4) static const uint8_t " + key + "[] = {")
        blocks.extend("    " + ",".join("0x%02x"%b for b in data[i:i+20])+"," for i in range(0,len(data),20))
        blocks.append("};")
        entries.append("    [MENU_%s] = {\n" % name.upper() +
            "        .header = { .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8,\n"+
            "                    .w = %d, .h = %d, .stride = %d },\n"%(w,h,w*2)+
            "        .data_size = sizeof(%s), .data = %s\n    },"%(key,key))
    blocks.append("const lv_image_dsc_t lw_menu_art[MENU_COUNT] = {")
    blocks.extend(entries)
    blocks.append("};\n")
    TARGET.write_bytes("\n".join(blocks).encode("ascii"))
    print("%d original menu sprites · %d RGB565A8 ROM bytes"%(len(images),size))


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("--export",type=Path)
    args = parser.parse_args()
    glyphs = "clock heart photos moon sun speaker files weather card more info effects wind music temp auto wifi mute sleep".split()
    art = {k:miniature(k) for k in glyphs}
    art.update({"view_"+k:garden(k) for k in SKIES})
    art["dusk"] = dusk()
    if args.export:
        args.export.mkdir(parents=True,exist_ok=True)
        for key,im in art.items(): im.save(args.export/(key+".png"))
    bake(art)
