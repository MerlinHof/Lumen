#!/usr/bin/env python3
"""Regenerate the original 40px monochrome City Builder district atlas.

Requires Pillow; the generated P5 atlas is committed, so normal builds do not
require Python imaging dependencies. Atlas order is part of city/art.h.
"""
from pathlib import Path
from PIL import Image, ImageDraw

SIZE=40
TRANSPARENT=254
INK=25
PALE=236
PAPER=249
DARK=86

class Plate:
    def __init__(self):
        self.img=Image.new("L",(SIZE,SIZE),TRANSPARENT)
        self.d=ImageDraw.Draw(self.img)

    def poly(self,pts,fill=PAPER,border=INK):
        self.d.polygon(pts,fill,border)

    def line(self,pts,ink=INK,width=1):
        self.d.line(pts,ink,width)

    def rect(self,x,y,w,h,fill,border=None):
        self.d.rectangle((x,y,x+w-1,y+h-1),fill,border)

    def ellipse(self,x,y,w,h,fill,border=None):
        self.d.ellipse((x,y,x+w-1,y+h-1),fill,border)

    def slab(self,park=False):
        self.poly([(2,27),(24,17),(38,24),(38,28),(16,38),(2,31)],133)
        self.poly([(2,27),(24,17),(38,24),(16,35)],219 if park else PAPER)
        self.line([(16,35),(16,38)])
        self.line([(5,28),(16,33),(35,24)],177)
        for x,y in [(8,30),(19,34),(24,31),(30,29),(35,27)]:
            self.line([(x,y),(x+1,y+1)],125)

    def block(self,x,y,w,h,dx=8,dy=4,face=PAPER,roof=203,side=182):
        self.poly([(x+w,y),(x+w+dx,y-dy),(x+w+dx,y+h-dy),(x+w,y+h)],side)
        self.poly([(x,y),(x+dx,y-dy),(x+w+dx,y-dy),(x+w,y)],roof)
        self.poly([(x,y),(x+w,y),(x+w,y+h),(x,y+h)],face)
        for yy in range(y+4,y+h,4):
            self.line([(x+w+1,yy),(x+w+dx-1,yy-dy+1)],129)

    def windows(self,x,y,num,rows,stride=5,step=5):
        for row in range(rows):
            for col in range(num):
                xx,yy=x+col*stride,y+row*step
                self.rect(xx,yy,3,3,DARK)
                self.line([(xx,yy+2),(xx+2,yy+2)],180)

    def gable(self,x,y,w,h,dx=7,dy=4,facade=PALE,roof=142):
        peak=(x+w//2,y-8)
        side=[(peak[0]+dx,peak[1]-dy),(x+w+dx,y-dy),(x+w,y),peak]
        self.block(x,y,w,h,dx,dy,facade)
        self.poly(side,roof)
        self.poly([(x-1,y),peak,(x+w+1,y)],PAPER)
        self.line([(peak[0]+3,peak[1]+1),(x+w+3,y-1)],72)
        self.line([(peak[0]+5,peak[1]-1),(x+w+5,y-2)],188)
        self.rect(peak[0]-1,y-4,2,2,DARK)
        self.rect(x+w//2-2,y+h-5,4,5,85)
        self.rect(x+2,y+2,3,3,DARK)

    def tree(self,x,y,tall=False):
        h=12 if tall else 10
        self.line([(x,y-3),(x,y+2)],DARK)
        self.ellipse(x-4,y-h,9,h,213,INK)
        self.line([(x-2,y-3),(x+1,y-6),(x+1,y-8)],130)
        self.line([(x+1,y-5),(x+3,y-6)],130)

    def cross(self,x,y,size,ink=INK):
        c=size//2
        self.rect(x+c-1,y,3,size,ink)
        self.rect(x,y+c-1,size,3,ink)


def housing(g,level,variant):
    g.slab()
    if level==0:
        g.gable(8+variant,21,15,8,7,4,233,128 if variant else 141)
        g.tree(31,25)
        g.line([(15,30),(15,33),(17,34)],168)
    elif level==1:
        g.gable(18,16,12,8,5,3,230,127)
        g.gable(6,23,14,8,5,3,242,164 if variant else 132)
    else:
        g.block(20,12,11,15,5,3,235,165,163)
        g.windows(22,14,2,2)
        g.block(7,11,14,20,6,4,249,199,164)
        g.windows(9,14,3,3,4,5)
        g.rect(12,26,4,5,DARK)
        if variant:
            g.line([(9,7),(9,3),(13,3)],INK)
        else:
            g.tree(29,31)


def shops(g,level,variant):
    g.slab()
    y=19-4*level
    g.block(7,y,22,29-y,6,4,248,200,163)
    if level:
        g.windows(9,y+2,4,1+int(level==2),5,4)
        g.line([(8,22),(28,22)],INK)
    g.poly([(6,23),(29,23),(31,26),(5,26)],225)
    for x in range(7,30,4):
        g.line([(x,24),(x-1,25)],INK,2)
    g.rect(8,27,6,2,118)
    g.rect(18,27,4,3,66)
    g.rect(24,27,4,2,118)
    if variant:
        g.rect(27,y-7,5,3,PALE,INK)
        g.line([(29,y-4),(29,y-2)])


def parks(g,level,variant):
    g.slab(True)
    g.poly([(7,27),(20,21),(32,24),(23,29),(16,32)],247,143)
    if variant:
        g.ellipse(17,21,9,7,198,INK)
        g.ellipse(19,22,5,3,246,120)
        g.line([(21,22),(21,19)],INK)
    else:
        g.line([(16,32),(20,27),(20,22)],149,2)
        g.line([(17,27),(22,25)],86,2)
    g.tree(10,26,True)
    g.tree(29,25,True)
    g.tree(16,23)
    if level:
        g.tree(31,29)
    if level==2:
        g.tree(6,30)


def factory(g,level,variant):
    g.slab()
    for col in range(1+level):
        x,y=25+3*col,19-col*2
        g.poly([(x,y),(x+1,y-11),(x+4,y-12),(x+5,y)],117)
        g.line([(x+1,y-8),(x+4,y-9)],227)
    g.block(6,20,23,10,7,4,229,191,139)
    for x in (6,13,20):
        g.poly([(x,20),(x+5,14),(x+11,11),(x+8,17),(x+7,20)],174)
        g.poly([(x,20),(x+5,14),(x+6,20)],224)
    g.windows(8,23,3,1,7)
    if variant:
        g.line([(5,33),(24,33),(34,28)],93)
        g.line([(7,34),(22,34),(33,29)],113)


def power(g,level,variant):
    g.slab()
    for x,y in [(20,20),(27,17)][:1+int(level!=0 or variant)]:
        g.poly([(x-3,y),(x-2,y-6),(x-4,y-13),(x+6,y-13),(x+4,y-6),(x+5,y)],194)
        g.ellipse(x-4,y-15,11,4,130,INK)
        g.line([(x+3,y-10),(x+2,y-5),(x+3,y-1)],125)
    g.block(7,21,18,8,6,3,242,185,158)
    g.poly([(16,22),(11,26),(15,26),(14,29),(19,24),(16,24)],INK)
    g.line([(24,31),(29,30),(35,26)],142)
    if level==2:
        g.line([(5,29),(6,12),(7,29)],INK)
        g.line([(3,17),(9,17)],INK)
        g.line([(4,21),(8,21)],130)


def clinic(g,level,variant):
    g.slab()
    y=18-4*level
    g.block(7,y,23,29-y,5,4,247,224,195)
    g.cross(14,y+2,9)
    g.rect(24,23,4,6,110)
    g.rect(9,25,3,2,120)
    if level:
        g.windows(9,y+2,1,1)
        g.windows(25,y+3,1,1)
    if variant:
        g.poly([(10,27),(23,27),(28,25),(28,27),(23,30),(10,30)],218)
        g.line([(12,30),(12,32)])
        g.line([(22,30),(22,32)])
    else:
        g.line([(24,30),(21,32),(21,34)],147)


def render():
    styles=(housing,shops,parks,factory,power,clinic)
    atlas=Image.new("L",(SIZE,SIZE*len(styles)*6),TRANSPARENT)
    row=0
    for style in styles:
        for level in range(3):
            for variant in range(2):
                g=Plate()
                style(g,level,variant)
                atlas.paste(g.img,(0,SIZE*row))
                row+=1
    return atlas


if __name__=="__main__":
    import sys
    file=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent / "assets/city-districts.pgm"
    atlas=render()
    with file.open("wb") as target:
        target.write(f"P5\n{atlas.width} {atlas.height}\n255\n".encode())
        target.write(atlas.tobytes())
