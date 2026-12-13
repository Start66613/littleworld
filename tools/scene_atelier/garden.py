"""The courtyard's paperwhite / rose garden; 1px seams, 3–8px blossoms.
The moving ivy and hydrangea tiles are left clear. No bench, eye or paw
overpaint: same geometry on the empty V6 bench and the compatibility pair.
"""
from random import Random
from math import sin,cos,pi
from brushes import Layer, leaf,bloom,shifted,mix

LEAF=("544f28","7a812b","a9a846","d5c361")
IVY=("3e4329","5c6c2d","88963c","abb048")
SUN=("736228","a39d40","c8c452","e7d177")
CREAM=("ba7445","ffe7b7","fff8de","ba652e","ffb837")
ROSE=("91463e","e98378","ffc1a4","af4936","f3ac4c")
PALE=("af5e53","ef9e83","ffd7b0","9f542f","fed071")


def ivy(art, origin, tip, radius, colors, flip):
    """Climbing ivy's three asymmetric lobes and a Y-vein, not a copied stamp."""
    x,y=origin;dx=tip[0]-x;dy=tip[1]-y
    length=max(1,(dx*dx+dy*dy)**.5)
    width=radius*flip/length
    def p(u,v):
        return x+u*dx-v*dy*width, y+u*dy+v*dx*width
    dark,mid,sun,gold=colors
    if radius<=4:
        leaf(art,origin,tip,radius,colors,flip)
        return
    shape=[origin,p(-.04,-.32),p(.02,-.77),p(.2,-1.12),p(.32,-1.26),
           p(.36,-.98),p(.51,-1.1),p(.57,-.6),p(.7,-.58),p(.86,-.18),tip,
           p(.79,.4),p(.65,.53),p(.66,.85),p(.49,.87),p(.42,1.1),p(.29,1.0),
           p(.14,1.15),p(.03,.82),p(-.09,.46),p(.06,.24)]
    art.fill(shape,dark)
    art.fill([p(.12,.07),p(.05,.53),p(.16,.94),p(.34,.81),p(.5,.71),
              p(.7,.36),p(.81,.11),p(.52,-.16),p(.24,-.04)],mid)
    art.fill([p(.05,-.43),p(.2,-.87),p(.35,-.89),p(.43,-.73),
              p(.56,-.41),p(.73,-.27),p(.82,.02),p(.55,.13),p(.24,.01)],sun)
    art.line([p(.06,.03),p(.32,.09),p(.61,.06),p(.79,.01)],gold,213)
    art.line([p(.25,.07),p(.35,.46),p(.46,.74)],sun,208)
    art.line([p(.27,-.04),p(.31,-.31),p(.31,-.66)],mid,211)
    art.dot(*p(.44,-.6),gold)
    art.dot(*p(.23,-.64),gold)
    art.dot(*p(.65,.28),mix(dark,mid,.55))
    art.dot(*p(.49,.56),mid)


def garland(wet,night):
    art=Layer()
    # East-side stems span between existing leaves. The wet umbrella passes
    # below (x=543,y=29), not through a trailing spray.
    shoots=[
        [(485,13),(509,8),(528,9),(552,5),(582,9),(593,8),(619,15),(645,10),(671,2),(701,-4)],
        [(684,-3),(704,8),(710,16),(719,28),(731,35),(726,49),(716,60),(719,72)],
        [(706,11),(700,22),(701,39),(697,51),(687,57)],
        [(682,1),(662,12),(655,25),(651,32)],
        [(625,12),(617,22),(615,27)],
        [(526,5),(510,18),(497,21),(483,34)],
    ]
    if wet:
        shoots[0]=[(485,13),(507,9),(522,7),(547,3),(579,6),(600,9),(620,11),(645,10),(671,2),(701,-4)]
    for i,branch in enumerate(shoots):
        art.line(shifted(branch,0,2),"673e29",221,3 if i<2 else 1)
        art.line(branch,"8a7739",244,w=3 if i<2 else 2)
        art.line(shifted(branch,0,-1),"c2a256",188)
    # Three interwoven lofts. The farthest leaves are mostly in eave shade.
    for j,(x,y,u,v,w) in enumerate(((505,4,503,27,9),(511,3,536,11,10),(532,6,553,18,8),
                (554,-4,548,13,9),(568,0,590,11,7),(608,-2,625,16,10),
                (645,-6,670,12,9),(686,-5,678,16,9),(705,4,689,20,8),
                (694,0,711,19,8),(707,-1,728,5,7),(710,19,699,32,6),
                (730,34,719,46,6),(641,12,630,28,7),(675,-2,654,15,7))):
        ivy(art,(x,y),(u,v),w,IVY if j%3 else LEAF,(-1)**j)
    for i,(x,y,u,v,w,palette) in enumerate((
        (500,10,483,18,6,IVY),(510,10,522,23,6,LEAF),(525,8,536,-5,6,IVY),
        (532,8,526,19,4,SUN),(556,5,564,17,6,IVY),(567,8,571,-7,7,LEAF),
        (581,8,575,20,4,IVY),(595,8,608,-8,7,LEAF),(598,10,613,18,7,IVY),
        (614,12,630,0,7,SUN),(622,14,640,21,6,LEAF),(638,12,644,-2,6,IVY),
        (653,8,667,24,7,SUN),(656,15,642,27,6,LEAF),(654,22,667,35,6,IVY),
        (650,31,651,47,5,SUN),(645,26,636,34,4,IVY),(673,2,686,16,7,IVY),
        (680,4,674,18,5,LEAF),(699,6,715,-4,6,SUN),(705,11,723,11,7,IVY),
        (710,20,727,26,6,LEAF),(717,24,712,39,7,SUN),(726,34,742,33,5,LEAF),
        (730,37,743,51,7,IVY),(727,45,712,50,6,LEAF),(725,50,731,66,6,IVY),
        (719,56,705,67,6,SUN),(716,61,718,78,5,LEAF),(705,10,691,26,6,LEAF),
        (700,24,691,39,5,IVY),(698,41,707,54,5,SUN),(697,48,683,50,5,LEAF),
        (689,55,685,66,4,IVY),(616,19,608,28,4,LEAF),(617,22,622,35,4,SUN),
        (502,17,508,30,5,LEAF),(497,22,486,29,4,SUN),(492,25,497,42,6,IVY),
        (485,31,472,38,5,LEAF),(486,35,483,45,4,IVY))):
        if wet and (488<x<611 and v>18): continue
        ivy(art,(x,y),(u,v),w,palette,(-1)**i)
        if wet and i%4==0:
            art.dot(u,v+1,"efebbc",195)
    for j,(x,y,r,c) in enumerate(((496,15,7,CREAM),(521,5,5,ROSE),(577,10,6,CREAM),
                 (602,10,4,PALE),(640,16,8,CREAM),(649,25,5,PALE),(679,3,7,CREAM),
                 (703,18,9,CREAM),(717,27,5,ROSE),(728,42,6,CREAM),(691,49,5,ROSE))):
        bloom(art,x,y,r,c,6+(j%2),j*.5,.9)
    # Shadow throw follows the wall lamp when it is the only direct light.
    dx,dy=(-5,4) if night else (-6,9)
    shaded=art.shade(dx,dy,"7f3924",36 if wet else 68)
    shaded.merge(art)
    return shaded


def wreath(wet):
    # A bent grapevine wreath tied to the back fence. Twine hangs from a
    # real slat. Ellipse follows the slightly right-turned gate plane.
    wreath=Layer()
    def xy(theta,delta=0):
        a=theta*pi/180
        return 960+cos(a)*(17+delta),265+sin(a)*(22+delta)-cos(a)*2
    wreath.line([(948,246),(961,222),(973,248)],"4c392c",230,w=2)
    wreath.line([(950,244),(961,222),(972,246)],"d79c61")
    wreath.oval(961,223,2,2,"49352b")
    wreath.flat(960,222,2,1,"e2b773")
    for i in range(5):
        branch=[xy(a,1.3*sin(i*1.3+a*.08)+i*.7-2) for a in range(0,361,5)]
        wreath.line(branch,("69432d","684835","b9844a","82602c","bb8144")[i],255,1 if i else 3)
    for i,t in enumerate([122,136,155,168,180,187,195,207,215,234,249,254,267,278,293,315,337,351,1,19,32,47,60,73]):
        x,y=xy(t)
        u,v=xy(t-20 if 5<i<11 else t+21,(-1)**i*(7+i%3))
        leaf(wreath,(x,y),(u,v),3.8,[IVY,LEAF,SUN,IVY][i%4],(-1)**i)
    for rank,(t,r,hue,offset) in enumerate([(153,5,PALE,1),(174,7,CREAM,-1),
                (193,5,ROSE,3),(215,4,CREAM,2),(49,6,CREAM,1),(30,4,PALE,0),(297,4,ROSE,0)]):
        bloom(wreath,*xy(t,offset),r,hue,6,.35*rank,.88)
    for t in (22,36,82,104,127,225,240,263,315):
        x,y=xy(t,-2)
        wreath.oval(x,y,1.4,1.5,"9e483c",226)
        wreath.dot(x,y-1,"ffd68d",223)
    # Weathered bow and forked tails.
    wreath.fill([(956,287),(953,297),(949,303),(956,301),(958,306),(961,290),
                 (968,300),(970,296),(974,297),(964,285)],"72433b")
    wreath.fill([(957,285),(953,298),(955,297),(957,302),(960,287),
                 (966,297),(968,294),(971,296),(963,286)],"ac5047")
    wreath.line([(959,286),(955,296)],"ed9272")
    wreath.fill([(960,285),(950,279),(948,281),(949,287),(954,289),(968,280),
                  (971,282),(970,286),(964,287)],"843831")
    wreath.line([(960,285),(952,281),(949,282),(950,286)],"e78a62",255,w=2)
    wreath.line([(961,284),(968,280),(970,282)],"e78a62",255,w=2)
    wreath.flat(958,283,5,5,"873f35")
    wreath.flat(959,284,3,3,"d06a4f")
    shade=wreath.shade(2,3,"694431",106 if not wet else 59)
    shade.merge(wreath)
    tied=Layer()
    # Hang from the adjacent slat, beyond all alpha of the 244x219 flower loop.
    tied.image.alpha_composite(shade.image,dest=(14,0))
    return tied


def cobbles(wet):
    out=Layer(); sprigs=Layer()
    # Small plants confined to hand-picked mortar joints. The centre of the
    # walkway and fixed puddle receivers have no new occluder silhouettes.
    clumps=[(208,421,9),(224,426,7),(265,452,7),(327,454,5),(371,462,8),
            (309,503,10),(332,500,7),(397,530,8),(415,515,4),(477,559,9),
            (625,550,8),(644,560,5),(706,566,9),(779,482,8),(811,499,6),
            (830,533,10),(845,519,8),(703,453,5),(591,456,5)]
    if wet:
        clumps=[(204,423,6),(227,426,5),(266,454,5),(355,460,6),(307,499,5),
                (334,498,8),(410,517,5),(473,559,6),(625,551,5),(646,559,6),
                (696,570,5),(836,531,7),(848,522,8)]
    rng=Random(51697)
    for j,(x,y,s) in enumerate(clumps):
        for i in range(3+s//3):
            ang=(rng.random()-.5)*2.8
            xx=x+round(rng.uniform(-s*.8,s*.8));yy=y+rng.choice([0,1,0,-1])
            f=s*rng.uniform(.51,1.45)
            u=xx+sin(ang)*f;v=yy-cos(ang)*f
            leaf(sprigs,(xx,yy),(u,v),max(1,f/4),rng.choice((IVY,SUN,LEAF)),(-1)**i,218)
            if i==2 and j%3==0:
                bloom(sprigs,u,v-2,3 if j>2 else 2.4,CREAM,5,j,.82,239)
        for i in range(9):
            xx=x+rng.randint(-14,14);yy=y+rng.randint(-1,2)
            sprigs.flat(xx,yy,rng.randint(1,3),1,rng.choice(("9f9a4b","ac9247","ceb151")),179)
    out.merge(sprigs.shade(2,1,"75432f",115))
    out.merge(sprigs)
    # Asymmetrically scattered petals near each planter, with a curled dark
    # side and a low contact shadow. Wet petals lie flat and catch less light.
    for i,(x,y,s) in enumerate(((202,399,3),(216,407,3),(230,410,2),(278,419,3),
            (286,417,2),(314,445,4),(307,451,2),(248,464,3),(360,481,4),
            (345,484,2),(371,509,4),(468,504,3),(453,524,2),(482,538,4),
            (540,482,4),(522,566,3),(727,431,2),(748,426,3),(754,427,2),
            (779,441,3),(836,418,3),(841,423,2),(806,470,4),(795,464,3),
            (759,521,3),(746,518,4),(701,537,2),(694,538,3),(686,543,2))):
        if wet and (i%3==0 or (x>485 and y>445)): continue
        shape=[(x-s,y),(x-s+1,y-1),(x+1,y-1),(x+s,y-2),(x+s-1,y),(x,y+1)]
        if i%2: shape=[(2*x-u,v) for u,v in shape]
        out.fill(shifted(shape,1,2),"6e432e",125)
        out.fill(shape,"c76c61" if i%3 else "db926f",187 if wet else 227)
        out.line([shape[1],shape[2],shape[3]],"ffb8a0" if i%3 else "ffedc3",203 if wet else 247)
        out.dot(x,y,"ffe6c0",212)
    return out


def pots():
    p=Layer()
    # The left and right pots share the same pair of incised glaze marks.
    for x,y in ((79,374),):
        # Right pot is under the animated hydrangea tile, so leave it alone.
        for dy,hue,a in [(0,"7b3a2b",126),(2,"ffc079",144),(9,"8e4c35",147)]:
            p.line([(x-29,y-3+dy),(x-16,y-1+dy),(x,y+dy),(x+19,y-2+dy),
                    (x+31,y-4+dy)],hue,a)
        for i in range(-3,4):
            u=x+i*8;v=y+4-round((i/3)**2*2)
            p.fill([(u-3,v),(u,v-2),(u+3,v),(u,v+2)],"f7bd7b",175)
            p.dot(u,v,"9d452d",212)
    return p


def layers(wet=False,night=False):
    return {'rose-arch':garland(wet,night), 'grapevine':wreath(wet),
            'stone-garden':cobbles(wet), 'terracotta':pots()}
