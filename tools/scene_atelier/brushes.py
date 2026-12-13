"""Integer-pixel brushes. Drawing colors are chosen for the sunny reference.
No import of game data, resampling of artwork, or runtime work.
"""
from math import sin, cos, pi, atan2, hypot
from PIL import Image, ImageDraw

SIZE = (1024, 600)


def dye(value, opacity=255):
    if isinstance(value, str):
        value = bytes.fromhex(value.lstrip("#"))
    return (*value[:3], opacity)


def mix(a, b, t):
    return tuple(round(x * (1-t) + y*t) for x, y in zip(dye(a), dye(b)))[:3]


def shifted(nodes, dx, dy):
    return [(round(x+dx), round(y+dy)) for x, y in nodes]


class Layer:
    def __init__(self):
        self.image = Image.new("RGBA", SIZE)
        self.d = ImageDraw.Draw(self.image)

    def dot(self, x, y, color, a=255):
        self.d.point((round(x),round(y)),dye(color,a))

    def line(self, nodes, color, a=255, w=1):
        self.d.line(shifted(nodes,0,0),dye(color,a),width=w)

    def fill(self, nodes, color, a=255):
        self.d.polygon(shifted(nodes,0,0),dye(color,a))

    def flat(self,x,y,width,height,color,a=255):
        x,y=round(x),round(y)
        self.d.rectangle((x,y,x+width-1,y+height-1),dye(color,a))

    def oval(self,x,y,rx,ry,color,a=255):
        self.d.ellipse((round(x-rx),round(y-ry),round(x+rx),round(y+ry)),dye(color,a))

    def merge(self, other):
        self.image.alpha_composite(other.image)

    def shade(self, dx, dy, color, amount):
        # Deliberately stepped, broken contact shadow: no airbrush edge.
        out = Layer()
        shadow = Image.new("RGBA", SIZE, dye(color))
        shadow.putalpha(self.image.getchannel("A").point(lambda x: x*amount//255))
        out.image.alpha_composite(shadow, dest=(dx,dy))
        return out


def leaf(layer, start, end, width, colors, turn=1, a=255):
    """Two unequal facets, off-centre vein, tuft at the tip."""
    x,y=start; u,v=end; dx=u-x; dy=v-y; s=max(1,hypot(dx,dy))
    w=turn*width/s
    def p(t,h): return x+dx*t-dy*w*h, y+dy*t+dx*w*h
    outline=[start,p(.18,-.58),p(.5,-.87),p(.77,-.53),end,
             p(.8,.35),p(.66,.83),p(.37,1),p(.15,.76)]
    edge,body,lit,vein=colors
    layer.fill(outline,edge,a)
    if width >= 2:
        layer.fill([p(.08,.03),p(.31,.7),p(.54,.65),p(.81,.27),p(.93,.04),
                    p(.56,-.09),p(.32,-.02)],body,a)
    layer.fill([p(.08,.03),p(.23,-.46),p(.5,-.63),p(.83,-.27),
                p(.89,0),p(.5,.07)],lit,a)
    if width>=3:
        layer.line([p(.02,.06),p(.35,.13),p(.77,.02)],vein,a)
        if width>=5: layer.line([p(.46,0),p(.64,-.45)],vein,a*3//4)


def bloom(layer, x, y, r, colors, petals=6, theta=0, squash=.9, a=255):
    """Small garden asters / embroidered florets, with gold and russet eyes."""
    base, fold, lit, heart, gold=colors
    for i in range(petals):
        angle=theta+2*pi*i/petals
        xx,yy=cos(angle),sin(angle)
        radius=r*(1.03 if i%3==1 else .92 if i%3==0 else 1)
        def p(t,h): return x+(xx*t-yy*h)*radius,y+(yy*t+xx*h)*radius*squash
        points=[p(.15,.06),p(.46,-.22),p(.78,-.24),p(1,-.12),
                p(.98,.13),p(.76,.24),p(.55,.22)]
        layer.fill(shifted(points,0,1),base,a)
        layer.fill(points,fold,a)
        layer.line([p(.4,-.07),p(.73,-.14),p(.94,-.04)],lit,a,w=2 if r>9 else 1)
        if r>=8: layer.dot(*p(.58,.11),base,a)
    layer.oval(x,y+.4,max(1,r*.26),max(1,r*.22*squash),heart,a)
    if r>=6: layer.flat(x-r*.16,y-r*.12,round(r*.32),2,gold,a)
    else: layer.dot(x,y,gold,a)
