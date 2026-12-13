"""Rose-garden living room. All coordinates are original 1024x600 pixels."""
from math import pi,sin,cos,atan2
from random import Random
from brushes import Layer, leaf, bloom, shifted, mix

SAGE=("7c7456","98a06f","b7b37b","c6ba83")
PINK=("b96762","dc8680","fac6a4","a55c49","f5bd69")
PEARL=("ca896d","fff0cc","fffbe1","b87140","ffc576")
CORAL=("994c54","c45e66","f59889","854846","efa24c")


def rug():
    # Warp a narrow botanical braid round the pre-existing pile. Optical
    # axis and perspective follow the rug; its centre is left open for pets.
    r=Layer()
    def coord(theta, radius=1):
        a=theta*pi/180
        return 510+229*cos(a)*radius, 473+62*sin(a)*radius+2*cos(a*2)
    def stitch(theta, radial=0, dx=0):
        # u,v in the local weave, not a generic rotated sticker.
        x,y=coord(theta); t=theta*pi/180
        return x-dx*sin(t)-radial*cos(t),y+.43*(dx*cos(t)-radial*sin(t))
    for degree in (0,180):
        for j in range(60):
            phi=degree+3*j
            x,y=coord(phi,1.066)
            u,v=coord(phi+1.55,1.066)
            r.line([(x,y),(u,v)],"c57a58",103)
            r.line([(x,y+1),(u,v+1)],"ffebc6",159)
    # Weave in alternating clusters; leave a break beneath each medallion.
    for n in range(12):
        phi=n*30
        def stem(k):
            return coord(phi+k,1+.042*sin((k-4)*pi/11))
        branch=[stem(k*.5) for k in range(7,54)]
        r.line(shifted(branch,0,1),"b0805d",129)
        r.line(branch,"9e8864",165)
        for i,k in enumerate((4,7,10,13,16,19,22,25)):
            side=(-1 if i%2 else 1)
            base=stem(k)
            tip=stitch(phi+k,side*(13 if i%3 else 17),8 if i%3!=2 else 5)
            hue=SAGE if i%3 else ("9f7950","ba9956","d2aa66","e8c786")
            leaf(r,base,tip,2.5,hue,side,155)
            if i in (1,5):
                x,y=stitch(phi+k,-side*8,2)
                r.oval(x,y,2,1,"bf6060",152)
                r.dot(x,y,"f9b992",185)
        if n in (0,3,6,9):
            for s in (-1,1):
                u,v=stitch(phi,13,13*s)
                bloom(r,u,v,6,PEARL,6,.42+s,.64,200)
                x,y=stitch(phi,7,25*s)
                leaf(r,(u,v),(x,y),2.6,SAGE,s,160)
                x,y=stitch(phi,-9,10*s)
                r.oval(x,y,1,1,"c16a62",165)
            u,v=stitch(phi,0)
            bloom(r,u,v,12,PINK,8,.11,.62,208)
        else:
            u,v=stitch(phi,2)
            bloom(r,u,v,7,PEARL if n%2 else PINK,7,.31*n,.68,192)
    # Knotted figure-eight on six isolated spots, broken hand seam on inside.
    for j in range(90):
        phi=4*j
        if j%3==0: continue
        r.line([coord(phi,.862),coord(phi+1.3,.862)],"c58768",125)
        r.line([coord(phi,.878),coord(phi+1.3,.878)],"ffefd7",167)
    # Scattered slubs break the perfect clockwork symmetry of machine stitches.
    rng=Random(126)
    for i in range(460):
        x,y=coord(rng.random()*360,.89+rng.random()*.218)
        r.flat(x,y,rng.randint(1,3),1,"fae0c9",83)
    return r


def embroidery():
    out=Layer()
    # Inside edges of the actual paired checked pillows, with different corners.
    for cx,cy,mirror in ((396,258,1),(661,257,-1)):
        def p(u,v): return round(cx+mirror*(u+v*.16)), round(cy+v-u*.052*mirror)
        edge=[(-26,-21),(-19,-18),(-1,-19),(17,-18),(26,-20),
              (25,-11),(25,8),(27,20),(12,18),(-14,18),(-27,21),(-26,9),(-26,-11),(-26,-21)]
        out.line([p(*q) for q in edge],"bb7c60",100)
        # Carry the garden between the windows and the dressing of the sofa.
        stem=[(-14,11),(-8,9),(-5,7),(-1,3),(4,0),(9,-3),(12,-9)]
        out.line([p(*q) for q in stem],"836e46",215,w=2)
        for start,finish,w,face in [((-9,9),(-16,1),2,-1),((-5,7),(3,10),3,1),
                ((2,1),(11,3),2,1),((7,-2),(6,-11),2,-1),((-5,6),(-5,-1),2,1)]:
            leaf(out,p(*start),p(*finish),w,SAGE,face*mirror,215)
        x,y=p(-4,-5)
        bloom(out,x,y,8,CORAL if mirror>0 else PINK,7,-.4,.94,222)
        x,y=p(12,-9)
        bloom(out,x,y,4,PEARL,5,.2,1,225)
        x,y=p(12,6)
        out.flat(x,y,2,2,"b27747",181)
    # Two selvedges on the draped blanket, following the horizontal fold.
    for offset,c,a in ((0,"b57352",152),(2,"f4b476",150),(4,"b57055",135),
                       (12,"b67559",130),(14,"b67559",142)):
        out.line([(307,334+offset),(318,333+offset),(326,329+offset),
                  (336,326+offset),(351,320+offset)],c,a)
    for i in range(6):
        x=310+7*i;y=342-round(i*2.3)
        out.fill([(x-3,y),(x,y-3),(x+3,y-1),(x,y+2)],"c2785c",152)
        out.dot(x,y,"ffeece",193)
    # Sofa seat piping and a few compressed slubs at the fabric corners.
    for side in (-1,1):
        xs=(355,392,418) if side<0 else (636,675,730)
        for index,x in enumerate(xs):
            for i in range(5):
                y=331+(i%2)
                out.flat(x+i*3,y,2,1,"eeb192",125)
        for x in range(xs[0],xs[2]+3,7):
            out.flat(x,339,3,1,"995653",78)
    return out


def details():
    art=Layer()
    # A sage pocket herbarium tucked under the existing interactive letter.
    # Leave the flap and teacup untouched; a satin tail falls over the rim.
    art.fill([(168,300),(215,300),(216,306),(185,309),(170,306)],"78422c",91)
    art.fill([(169,296),(203,291),(216,296),(216,303),(183,307),(169,303)],"593f35",221)
    art.fill([(170,297),(205,293),(215,297),(215,302),(184,305),(170,302)],"f8ce95")
    art.line([(184,304),(214,301)],"b27a53",217)
    art.fill([(170,295),(203,291),(216,295),(216,298),(184,302),(170,300)],"647257")
    art.line([(170,296),(181,301),(215,297)],"a7ac79")
    art.line([(184,302),(215,298)],"4f5a48")
    art.fill([(205,302),(209,302),(209,317),(207,315),(205,318)],"94464d")
    art.line([(206,303),(206,311),(207,315)],"ea8981")
    art.dot(208,305,"f6b480")
    # Brass edge and two tea leaves in relief on the vase.
    art.line([(197,285),(207,286),(214,285)],"b77245",178)
    art.line([(202,282),(205,279),(207,273)],"8e714b",185)
    leaf(art,(205,279),(200,275),1.7,SAGE,1,220)
    leaf(art,(206,277),(211,274),1.7,SAGE,-1,220)
    bloom(art,206,275,3.1,CORAL,5,0,1,200)
    # A reading light with hand-bound gold piping and an aged pull chain.
    # Pull starts below the clock's reminder and away from the glass. A
    # second, faint border is on the shade itself rather than behind that pill.
    art.line([(820,181),(820,214)],"825238",192)
    for y in range(184,212,4): art.flat(820,y,1,2,"ffda79",211)
    art.fill([(820,210),(817,215),(817,219),(821,223),(825,219),(824,215)],"855034",227)
    art.fill([(820,212),(818,216),(819,219),(821,221),(823,218),(823,216)],"cf9547")
    art.flat(819,215,2,3,"ffe7ab")
    art.dot(823,218,"ae662e")
    art.line([(769,120),(777,121),(791,122),(806,121),(814,120)],"a76941",121)
    art.line([(769,122),(781,124),(799,124),(815,122)],"f4b465",145)
    for j,(x,y) in enumerate(((772,127),(781,128),(791,129),(801,128),(811,127))):
        art.line([(x-2,y-1),(x,y+2),(x+2,y-1)],"c67d50",129)
        art.dot(x,y-1,"f7b568",168)
    # Upper shelf: old bindings, spine bands, gilt bookplates and ribbons.
    for n,(x,y,w,h,c) in enumerate([(885,161,7,47,"657b6e"),(900,160,8,51,"b27354"),
          (910,162,6,50,"b57750"),(929,166,7,49,"9e5e55"),(943,173,7,45,"6b655d"),
          (959,174,7,46,"8d674e"),(970,176,7,45,"ac6667"),(978,177,6,45,"62735b"),
          (881,244,6,44,"b58361"),(890,247,7,45,"7f5968"),(882,323,5,32,"9e593c"),
          (890,321,7,38,"98644a"),(902,327,6,33,"785653")]):
        art.flat(x,y,w,h,c,104)
        art.flat(x,y,1,h,"6b4242",102)
        if n%4 in (1,2):
            art.flat(x+1,y+3+(n%2)*2,w-1,1,"ffda8f",147)
            art.flat(x+1,y+h-4,w-1,1,"ffda8f",130)
        if n in (0,1,4,6,9,12):
            inset=7+(n*7)%11
            art.flat(x+1,y+inset,w-1,6,"664341",115)
            art.flat(x+2,y+inset+2,w-3,1,"f8c572",183)
        elif n%3==1:
            art.dot(x+3,y+h-10,"f2c789",169)
    # Book ribbon & one folded, deckle-edged note. Avoid the live prop.
    art.fill([(946,220),(951,220),(951,236),(949,233),(947,237)],"ad574f",230)
    art.line([(948,221),(948,232)],"e69d77",235)
    art.fill([(955,275),(969,278),(970,289),(954,286)],"815243",165)
    art.fill([(955,276),(968,278),(969,288),(955,286)],"fbe2b3",246)
    art.line([(957,279),(966,280)],"ba7653",139)
    art.line([(957,282),(962,283)],"ba7653",139)
    return art


def floor():
    art=Layer()
    # Knots line up with the existing floorboards. Wide bands of quiet floor
    # stay uninterrupted; these are not random full-screen dithering.
    for i,(x,y,width) in enumerate(((99,452,38),(159,499,63),(217,393,22),
                (47,524,42),(109,558,34),(279,578,58),(451,586,49),(623,575,42),
                (743,405,33),(807,438,33),(969,479,45),(847,557,49),(697,578,39))):
        sign=-1 if i%2 else 1
        def grain(nodes):return [(x+round(width*dx/20),y+dy*sign) for dx,dy in nodes]
        art.line(grain([(-19,0),(-7,0),(-4,1),(-1,2),(5,2),(8,1),(14,1)]),"81492f",51)
        art.line(grain([(-10,-1),(-4,-2),(3,-2),(8,-1),(19,-1)]),"995132",45)
        art.line(grain([(-15,1),(-8,1),(-4,2),(1,3),(3,3)]),"ffce8b",73)
        art.oval(x,y,3+i%3,1,"995c40",77)
        art.flat(x-1,y-1,4,1,"ffc889",87)
    return art


def layers():
    return {'loom':rug(), 'applique':embroidery(), 'keepsakes':details(), 'oak':floor()}
