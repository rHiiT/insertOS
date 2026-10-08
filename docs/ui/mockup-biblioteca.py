import sys
from PIL import Image, ImageDraw, ImageFont
F=sys.argv[1]; OUT=sys.argv[2]
def font(px): return ImageFont.truetype(F,px)
BG=(0x16,0x12,0x10); SURF=(0x24,0x1D,0x19); TXT=(0xF3,0xE9,0xDD); SEC=(0xA8,0x9A,0x8C); DIS=(0x5E,0x52,0x49)
LARANJA=(0xFF,0x8A,0x1F); GBA=(0x7B,0x6C,0xF0)
im=Image.new("RGB",(640,480),BG); d=ImageDraw.Draw(im)
f22=font(22); f33=font(33)
# barra de sistemas
d.rectangle([0,0,640,48],fill=SURF)
d.text((16,13),"L1",font=f22,fill=DIS); d.text((600,13),"R1",font=f22,fill=DIS)
tabs=[("GB",SEC),("GBC",SEC),("GBA",TXT),("PICO-8",SEC)]
x=96
for name,col in tabs:
    w=d.textlength(name,font=f22)
    d.text((x,13),name,font=f22,fill=col)
    if name=="GBA": d.rectangle([x-4,44,x+w+4,47],fill=GBA)
    x+=w+40
d.text((500,13),"82%",font=f22,fill=SEC)
# cartuchos (GBA: largo)
def cart(cx,cy,w,h,shade,label):
    sx,sy=cx-w//2,cy-h//2
    if shade>0.9: d.rectangle([sx+8,sy+8,sx+w+8,sy+h+8],fill=(0x0B,0x09,0x08))  # sombra dura
    body=tuple(int(c*shade) for c in (0x4A,0x48,0x52))
    d.rectangle([sx,sy,sx+w,sy+h],fill=body)
    d.rectangle([sx,sy,sx+w,sy+12],fill=tuple(int(c*shade) for c in (0x5A,0x58,0x62)))  # borda superior
    lx,ly,lw,lh=sx+16,sy+28,w-32,h-52
    d.rectangle([lx,ly,lx+lw,ly+lh],fill=tuple(int(c*shade) for c in label))
cart(130,230,120,80,0.45,(0x2E,0x7D,0x52))
cart(510,230,120,80,0.45,(0x9A,0x3B,0x2E))
cart(320,225,240,160,1.0,(0x3C,0x9A,0x5F))
d.text((320,225),"arte",font=f22,fill=(0x16,0x40,0x28),anchor="mm")
# nome e posição
d.text((320,355),"Pokémon Emerald",font=f33,fill=TXT,anchor="mm")
d.text((320,392),"12 / 48",font=f22,fill=SEC,anchor="mm")
# legenda
d.rectangle([0,436,640,480],fill=SURF)
d.rectangle([16,446,40,470],fill=LARANJA); d.text((28,458),"A",font=f22,fill=BG,anchor="mm")
d.text((50,447),"Jogar",font=f22,fill=TXT)
d.text((440,447),"START",font=f22,fill=SEC); d.text((520,447),"Ajustes",font=f22,fill=TXT)
im.resize((1280,960),Image.NEAREST).save(OUT)
