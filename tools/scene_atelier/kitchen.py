"""Kitchen handwork. Coordinates in the native V6 plates, not a scaled mockup.

The table linen is wholly inside the opaque apron-and-top region in
lw_v6_room_asset_table_alpha. No dinner is baked into the table. The two
place-mat centres are the same as the runtime bowls; they read empty before
serving and after the table is cleared.
"""
from math import cos, pi, sin
from random import Random

from brushes import Layer, bloom, leaf, mix


def mats():
    plate = Layer()
    for index, x in enumerate((643, 754)):
        y = 460
        # Braided rush. An elliptic perspective on the same plane as the table.
        plate.oval(x+1, y+2, 28, 10, "a25d36", 133)
        plate.oval(x, y, 28, 10, "a5633a", 217)
        plate.oval(x, y, 27, 9, "e3a960", 251)
        plate.oval(x, y-1, 24, 8, "f4c380")
        plate.oval(x, y, 19, 6, "d79c5d")
        plate.oval(x, y, 17, 5, "edb874")
        for i in range(41):
            a = 2*pi*(i+.18*index)/41
            x0, y0 = x+27*cos(a), y+9*sin(a)
            x1, y1 = x+23*cos(a+.06), y+7.2*sin(a+.06)
            plate.line([(x0+1, y0+1), (x1+1, y1+1)], "925b3d", 125)
            plate.line([(x0, y0), (x1, y1)], "ffda92" if i%5 else "fff1c4", 176)
        for i in range(34):
            a = 2*pi*(i+.5)/34
            plate.dot(x+20*cos(a), y+6*sin(a), "ffc87d" if i%2 else "bc733e", 197)
        # One different thread through each basket, never a UI selection.
        for k in range(7):
            a = (k-3)*.14 + (pi+.06 if index == 0 else -.06)
            plate.line([(x+27*cos(a), y+9*sin(a)), (x+23*cos(a+.04), y+8*sin(a+.04))],
                       "ac644e" if index == 0 else "919250", 165)
    return plate


def runner():
    cloth = Layer()
    centre = 699
    rng = Random(72188)
    # A distant rolled edge and a narrow shaded drop in front of the apron.
    for y in range(442, 485):
        r = 18 + round(4*min(30, y-442)/30)
        left, right = centre-r, centre+r
        top = y < 472
        cloth.flat(left-1, y+1, 2*r+4, 1, "743e2a", 118)
        shade = .06 if top else (.38 if y == 472 else .46)
        linen = mix("fff0ca", "965444", shade+.05)
        cloth.flat(left, y, r*2+1, 1, linen)
        if y % 3 == 0:
            cloth.flat(left+2, y, r*2-3, 1, "c5835b", 42)
        for sign in (-1, 1):
            edge = centre+sign*r
            cloth.dot(edge, y, "8f5040", 217)
            cloth.dot(edge-sign, y, "fff1bf" if top else "f4bf8c")
            for i in (3, 4, 7):
                ink = "bb635b" if i == 3 else "df8b73" if i == 4 else "8e934f"
                cloth.dot(edge-sign*i, y, mix(ink, "854635", shade))
            if y%3 == 0:
                cloth.dot(edge-sign*5, y, "c98c68")
                cloth.flat(edge-sign*9, y, 2, 1, "a49c57", 144)
        for _ in range(4):
            x = centre+rng.randint(-r+10, r-10)
            cloth.flat(x, y, rng.choice([1,2]), 1, "bb7142" if rng.randrange(2) else "ffeccb", 49)
    cloth.line([(681,442), (717,442)], "e7b67c", 180)
    cloth.line([(678,471), (720,471)], "fff8d6", 226)
    # The rose-grid emblem shares the rose/red thread of the sofa pillows.
    for side in (-1,1):
        for x,y,u,v,r in [(4,457,10,454,2.3),(7,458,12,460,2),(4,461,8,464,2.3)]:
            leaf(cloth, (centre+side*x,y), (centre+side*u,v), r,
                 ("777342","969356","a7aa65","d8cf80"), side, 228)
        cloth.line([(centre,460),(centre+side*7,457),(centre+side*10,454)],"807c43",192)
    bloom(cloth,centre,457,6.5,("a25047","d97563","ffa788","aa5041","edb25f"),7,.23,.55)
    bloom(cloth,centre-1,457,3.7,("a95545","efa27d","ffbc94","b76445","ffd583"),5,.7,.57)
    for x in range(678,721,4):
        y = 484+rng.randint(1,4)
        cloth.line([(x,484),(x-1,y)],"874e37",214)
        cloth.line([(x+1,484),(x,y)],"f6c68e")
        cloth.dot(x,y,"ffe1a0")
    cloth.flat(678,482,43,1,"99584b")
    cloth.flat(678,483,43,1,"f3c496")
    for x in range(681,718,7):
        cloth.line([(x-3,478),(x,475),(x+3,478),(x,481),(x-3,478)],"b46854")
        cloth.dot(x,478,"f7cd8e")
    return cloth


def postcard():
    # A tiny original landscape on the fridge, held by two ceramic magnets.
    # Stepped rows put the picture at a slight angle to the handle.
    p = Layer()
    def at(u,v):
        return 731+u+round(v*.1), 252+v-round(u*.095)
    for v in range(26):
        x,y=at(0,v)
        p.line([(x+2,y+2), (x+39,y-2)], "694037", 120)
        for u in range(38):
            colour = "fff1ce" if 0<u<37 and v not in (0,25) else "b88759"
            if 3<=u<=34 and 3<=v<=19:
                colour = "9ab9b6" if v<8 else "c6d5b9" if v<12 else "f8c980"
                if (u-26)**2+(v-8)**2<10: colour="fff5cc"
                if v>11+int(sin(.33*u)*2): colour="8f9990"
                if v>14+int(sin(.23*u-.85)*2): colour="80924e"
                if v>16+int(cos(.24*u-1)*2): colour="647242"
                if v>17 and u%5==1: colour="ef9e73"
            p.dot(*at(u,v),colour)
    for u,v,ink,r in [(4,1,"c25a4d",4),(35,22,"b9924b",2)]:
        x,y=at(u,v)
        p.oval(x+1,y+1,r,r,"784838",225)
        p.oval(x,y,r,r,ink)
        p.flat(x-1,y-2,2,1,"fff2b7",214)
    return p


def towel():
    # Woven hanging towel over the oven rail. No covered controls or dial.
    t = Layer()
    t.fill([(241,356),(267,356),(268,380),(264,386),(239,386)],"693b2f",140)
    for y in range(353,384):
        u=237-round((y-353)/15)
        for x in range(u,u+27):
            off=x-u
            check=((off//4)%2+(y//4)%2)
            c=("fff0ca","f1c6aa","dc9281")[check]
            depth= .19 if off in (1,2,7,15,16,23) else .06
            if y<356:depth+=.1
            if y in (377,378,381):c="ac5a54"
            if y==382:c="ffdda7"
            if off in (0,26) or y==383:c="954d3e"
            t.dot(x,y,mix(c,"86382d",depth))
    t.line([(238,352),(260,352),(264,353)],"a96447")
    t.line([(238,353),(261,353)],"ffeca8")
    return t


def layers():
    return {'rush-mats':mats(), 'tea-rose-runner':runner(),
            'fridge-postcard':postcard(), 'rail-linen':towel()}
