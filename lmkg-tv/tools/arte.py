#!/usr/bin/env python3
"""arte.py: os icones do menu (assets/icones.bin, 11 mascaras de 48x48) e o icone do aplicativo (sce_sys/icon0.png). Desenhos proprios."""
import math, os
from PIL import Image, ImageDraw, ImageFilter
S=16; N=48*S
def novo(): i=Image.new('L',(N,N),0); return i,ImageDraw.Draw(i)
def P(*v): return [x*S for x in v]
def traco(d,pts,w=3.4,fecha=False):
    q=[(x*S,y*S) for x,y in pts]
    if fecha: q=q+[q[0]]
    d.line(q,fill=255,width=int(w*S),joint='curve')
    for x,y in q: r=w*S/2; d.ellipse((x-r,y-r,x+r,y+r),fill=255)
def rr(d,x0,y0,x1,y1,r,w=3.4): d.rounded_rectangle(P(x0,y0,x1,y1),r*S,outline=255,width=int(w*S))
def tri(d,cx,cy,r): d.polygon([(S*(cx-r*.6),S*(cy-r)),(S*(cx-r*.6),S*(cy+r)),(S*(cx+r),S*cy)],fill=255)
def busca(d): d.ellipse(P(7,7,31,31),outline=255,width=int(3.6*S)); traco(d,[(28.5,28.5),(40,40)],4.2)
def filme(d): rr(d,7,18,41,41,5); tri(d,23,29.5,5.5); traco(d,[(8,15),(37,7)]); traco(d,[(17,12.5),(20,18)]); traco(d,[(27,9.8),(30,18)])
def serie(d): rr(d,7,7,35,30,5); tri(d,20,18.5,5); traco(d,[(41,14),(41,33),(38,36),(14,36)])
def tv(d): rr(d,6,15,42,39,5); traco(d,[(16,6),(24,15),(32,6)]); d.ellipse(P(33,20,36.6,23.6),fill=255); traco(d,[(17,43),(31,43)])
def guia(d): rr(d,7,10,41,41,5); traco(d,[(7,20),(41,20)],3); traco(d,[(16,6),(16,13)]); traco(d,[(32,6),(32,13)]); traco(d,[(14,27),(24,27)],3); traco(d,[(29,27),(34,27)],3); traco(d,[(14,34),(18,34)],3); traco(d,[(23,34),(34,34)],3)
def ajuste(d):
    for k in range(8):
        a=k*math.pi/4; traco(d,[(24+11*math.cos(a),24+11*math.sin(a)),(24+17*math.cos(a),24+17*math.sin(a))],6.4)
    d.ellipse(P(10.5,10.5,37.5,37.5),fill=255); d.ellipse(P(18,18,30,30),fill=0)
def estrela(d): d.polygon([(S*(24+(18 if k%2==0 else 7.6)*math.sin(k*math.pi/5)),S*(25-(18 if k%2==0 else 7.6)*math.cos(k*math.pi/5))) for k in range(10)],fill=255)
def celular(d): rr(d,13,5,35,43,5); traco(d,[(21,37),(27,37)],2.6)
def play(d): tri(d,22,24,15)
def lista(d):
    for y in (13,24,35): d.ellipse(P(7,y-2.6,12.2,y+2.6),fill=255); traco(d,[(19,y),(40,y)])
def pausa(d): d.rounded_rectangle(P(12,9,20,39),2*S,fill=255); d.rounded_rectangle(P(28,9,36,39),2*S,fill=255)
base=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); out=b''
for f in (busca,filme,serie,tv,guia,ajuste,estrela,celular,play,lista,pausa):
    i,d=novo(); f(d); out+=i.resize((48,48),Image.LANCZOS).tobytes()
open(base+'/assets/icones.bin','wb').write(out)
# o icone: uma tela com ondas de sinal
Z=1024; im=Image.new('RGB',(Z,Z))
px=im.load()
for y in range(Z):
    for x in range(Z):
        t=(x+y)/(2*Z); px[x,y]=(int(38+t*70),int(20+t*22),int(58+t*10))
d=ImageDraw.Draw(im); g=Image.new('L',(Z,Z),0); e=ImageDraw.Draw(g); e.rounded_rectangle((180,330,844,780),70,fill=255); im.paste((255,138,76),(0,0),g.filter(ImageFilter.GaussianBlur(50)).point(lambda v:v//2)); d=ImageDraw.Draw(im)
d.rounded_rectangle((180,330,844,780),70,fill=(255,138,76)); d.rounded_rectangle((222,372,802,738),40,fill=(24,16,34)); d.polygon([(450,450),(450,660),(632,555)],fill=(255,255,255))
for r,w in ((90,30),(170,30)): d.arc((512-r,300-r,512+r,300+r),215,325,fill=(255,206,170),width=w)
d.ellipse((490,278,534,322),fill=(255,206,170)); d.rounded_rectangle((380,820,644,852),16,fill=(255,138,76))
os.makedirs(base+'/sce_sys',exist_ok=True); im.resize((512,512),Image.LANCZOS).save(base+'/sce_sys/icon0.png')
