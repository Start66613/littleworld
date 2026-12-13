#!/usr/bin/env python3
"""Generate an entirely new offline reader fixture, never for a real media card.
Inputs: repo root, pinned project Screen WenKai TTF, NEW empty temporary directory.
Test-only LWF6 subset includes our original prose and the UI captions. Not the signed shelf.
"""
from pathlib import Path
import hashlib, struct, sys, zlib
from PIL import Image, ImageFont
from fontTools.ttLib import TTFont

repo, ttf, root = [Path(x).resolve() for x in sys.argv[1:]]
sys.path.insert(0, str(repo / "tools"))
import v6_library_pack as v
from gen_body_fonts import FONT_SHA

assert hashlib.sha256(ttf.read_bytes()).hexdigest() == FONT_SHA
if root.exists() and any(root.iterdir()):
    raise ValueError("Only a new, empty scratch directory is allowed")
books = root / "books"
books.mkdir(parents=True)
titles = [
    ("窗边的小邮局", "日常故事"), ("阁楼里的云", "小镇手记"),
    ("星期四的花园", "自然观察"), ("与猫一起等雨停", "日常故事"),
    ("小小植物图鉴", "自然观察"), ("橘子灯亮起的时候", "街巷漫步"),
    ("冬夜的第一封信", "日常故事"), ("走过旧石桥", "小镇手记"),
    ("林间小路的十二种声音", "自然观察"), ("一张迟到的车票", "日常故事"),
    ("院子外的四季", "小镇手记"), ("茶杯里的星星", "睡前故事"),
    ("藏在窗台背后的另一座微型城市和它的第一个冬天", "长标题样本"),
    ("回家的路", "街巷漫步"), ("无正文样本", "缺失提示")]
pages = [
"""一　晴天来信

　　小镇的邮局很小，只占了窗台的一角。木盒上挂着一块旧铜牌，刻着一只衔信的小鸟。清早的光落进来，小鸟就像要飞出去了。

　　今天，盒里多了一封信。封口没有邮票，只有一枚小小的爪印。她把信翻过来，背面写着一行歪歪扭扭的字：

　　「请在太阳落山前，替我找回一片影子。」

　　她朝窗外望去。院子里，猫正蹲在花盆边，认真地盯着自己的脚。""",
"""　　她推开门，仔细数了数。花盆有影子，篱笆也有影子。就连猫的耳朵，都在地上留下两座小小的山。

　　「你的影子不是好好的吗？」

　　猫抬头看她，慢慢地眨了一下眼睛，然后跳下台阶，把她领到院子尽头。

　　那里立着一只空空的鸟笼。笼门开着，秋千还在轻轻晃动。""",
"""二　风从哪儿来

　　从鸟笼望过去，正好能看见窗台上的木盒。那只铜鸟已经不见了，盒子上只剩下两颗亮晶晶的钉子。

　　「原来你在找它呀。」

　　她蹲下来，把手掌平平地摊开。风从树叶之间溜过去，一小片影子忽然停在了她的手心。""",
"""　　快到傍晚的时候，院子里的影子越拖越长。猫衔来一根细细的线，她把线拴在木盒的提手上，另一端留在窗外。

　　铜鸟沿着细线落了下来。它朝猫点点头，把一张纸条塞进信箱，便在老地方站好了。

　　她打开纸条，只见一行小字：「明天也请开窗。」""",
"""三　明天见

　　第二天清早，窗外飘起细雨。信箱里没有信，只有一片湿漉漉的叶子。

　　她把叶子夹进书里。窗台上，两座小山轻轻晃了晃。

　　邮局今天照常营业。"""]
raw_titles = []
for i, (title, category) in enumerate(titles):
    sections = pages if i == 0 else [title + "\n\n　　这是离线界面验证用的短篇样本。"]
    if i == 1:
        sections = ["\n".join("　　阁楼的小窗只够一朵云通过。今天已经路过了第%d朵。" % (n+1) for n in range(12)),
                    "　　再没有云路过了。"]
    marks = (0, 2, 4) if i == 0 else (0,)
    data = b""
    spans = b""
    for passage in sections:
        start = len(data)
        data += passage.encode("utf-8")
        spans += v.PAGE.pack(start, start+len(passage[:len(passage)//2].encode("utf-8")),len(data))
    index = v.INDEX.pack(b"LWT1",len(data),len(sections),len(marks)) + spans
    index += b"".join(struct.pack("<I",c) for c in marks)
    entry = v.Book(0x1ef000 + i, zlib.crc32(data), "fixture-%02d" % i, title, category)
    v.validate_book(entry, data, index)
    raw_titles.append(entry)
    if i != len(titles)-1:  # Last slot deliberately tests an absent file.
        d = books / entry.slug
        d.mkdir()
        (d / "original.txt").write_bytes(data)
        (d / "index.lwt").write_bytes(index)
catalog = v.pack_catalog(raw_titles)
crc, check = v.parse_catalog(catalog)
assert crc != v.PUBLIC_CATALOG_CRC and len(check) == 15
(books / "library-v1.bin").write_bytes(catalog)
# Do not spoof the approved production archive or ship a font. The temporary
# LWF6 file exists solely in this test root. Write the public binary format.
src = (repo / "firmware/components/lw_ui/src/lw_v6_reader.c").read_text(encoding="utf-8")
chars = set(Path(__file__).read_text(encoding="utf-8")+src+"鬱")
chars.update(chr(n) for n in range(32,127))
with TTFont(ttf, lazy=True) as t:
    available = set(t.getBestCmap())
missing = sorted(ch for ch in chars if ord(ch)>=32 and ord(ch) not in available)
assert not missing, missing
face = ImageFont.truetype(str(ttf),22)
asc,desc = face.getmetrics()
records, pixels = bytearray(), bytearray()
for ch in sorted(chars):
    if ord(ch)<32: continue
    m,(x,y)=face.getmask2(ch,mode="L",anchor="ls")
    w,h=m.size
    im=Image.frombytes("L",(w,h),bytes(m)) if w*h else None
    rect=im.getbbox() if im else None
    if rect:
        x+=rect[0];y+=rect[1]
        im=im.crop(rect)
        w,h=im.size
        raw=im.tobytes()
    else:
        w=h=0
        raw=b""
    records+=v.GLYPH.pack(ord(ch),len(pixels),w,h,round(face.getlength(ch)),0,x,-y-h)
    for n in range(0,len(raw),4):
        pixels.append(sum(((c*3+127)//255) << (6-2*j) for j,c in enumerate(raw[n:n+4])))
blob=records+pixels
header=v.FONT.pack(b"LWF6",len(records)//16,len(pixels),zlib.crc32(blob),asc+desc,desc,22,0)
(books/"v6-font22.lwbf").write_bytes(header+blob)
(root/"reader-fixture-only").write_text("Only temporary reader probe data; not a release card.\n")
print("Test only: 15 original titles (one missing body), no private resources.",
      "LWL1 CRC %08x, model_public=false; LWF6 %d glyphs / %d bytes, line height %d" %
      (crc,len(records)//16,len(header+blob),asc+desc))

