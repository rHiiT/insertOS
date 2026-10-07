"""Referencia visual do launcher (layout v2): quatro telas, temas escuro e claro.

Espelha o que o launcher desenha em C, com os mesmos tokens de tokens.h, para
revisar o visual sem compilar. Gera docs/ui/biblioteca-v2.png.

Uso: python3 -I preview.py <fonte.otf> <pasta-res> <saida.png>
"""
import sys, json, zlib
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
FONTE = sys.argv[1]; RES = Path(sys.argv[2]); SAIDA = sys.argv[3]
f22 = ImageFont.truetype(FONTE, 22)
Z = dict(b=(255,255,255), z50=(0xfa,0xfa,0xfa), z200=(0xe4,0xe4,0xe7), z300=(0xd4,0xd4,0xd8), z500=(0x71,0x71,0x7a),
         z400=(0xa1,0xa1,0xaa), z700=(0x3f,0x3f,0x46), z800=(0x27,0x27,0x2a), z900=(0x18,0x18,0x1b), z925=(0x0f,0x0f,0x11), z950=(0x09,0x09,0x0b))
TEMAS = {  # mesmos papeis; o escuro espelha o claro
 "claro":  dict(fundo=Z["b"], sup=Z["b"], borda=Z["z200"], texto=Z["z950"], sec=Z["z500"], acao=Z["z900"], acao_t=Z["z50"], sombra=Z["z300"]),
 "escuro": dict(fundo=Z["z950"], sup=Z["z925"], borda=Z["z800"], texto=Z["z50"], sec=Z["z400"], acao=Z["z50"], acao_t=Z["z900"], sombra=Z["z700"]),
}
PALETA = [(0xC8,0x3C,0x2E),(0xE8,0x9A,0x1E),(0x2E,0x8B,0x57),(0x24,0x6B,0xB8),(0x7A,0x3E,0xA8),(0xD9,0x5D,0x8C),(0x1E,0x9A,0x9A),(0xEE,0xD8,0x9E)]
meta = json.loads((RES / "cartuchos.json").read_text())

def cortado(d, x0, y0, x1, y1, cor):
    d.rectangle([x0+2, y0, x1-2, y1], fill=cor); d.rectangle([x0, y0+2, x1, y1-2], fill=cor)

def pilula(d, x0, y0, x1, y1, t, cheia):
    if cheia: cortado(d, x0, y0, x1, y1, t["acao"])
    else: cortado(d, x0, y0, x1, y1, t["borda"]); cortado(d, x0+2, y0+2, x1-2, y1-2, t["sup"])

def botao(d, x, cy, letra, fundo, frente):
    """ABXY: circulo de pixel (sem suavizacao), 22 px."""
    d.ellipse([x, cy-11, x+21, cy+10], fill=fundo)
    d.text((x+11, cy), letra, font=f22, fill=frente, anchor="mm"); return x + 22

def gatilho(d, x, cy, letra, fundo, frente):
    """L/R: retangulo de canto cortado."""
    cortado(d, x, cy-11, x+21, cy+10, fundo)
    d.text((x+11, cy), letra, font=f22, fill=frente, anchor="mm"); return x + 22

def chip(d, cy, itens, t, cheia=False, x=None, direita=None, centro=None):
    larg = 12 + sum((22 if k in ("botao", "gatilho") else v.width if k == "icone" else d.textlength(v, font=f22)) + 8 for k, v in itens) + 4
    if centro is not None: x = int(centro - larg / 2)
    if direita is not None: x = int(direita - larg)
    pilula(d, x, cy-17, x+larg, cy+17, t, cheia)
    txt = t["acao_t"] if cheia else t["texto"]
    # dentro de pilula cheia, o botao inverte (fundo da pilula vira a letra)
    bf, bl = (t["acao_t"], t["acao"]) if cheia else (t["acao"], t["acao_t"])
    cx = x + 12
    for k, v in itens:
        if k == "botao": cx = botao(d, cx, cy, v, bf, bl) + 8
        elif k == "gatilho": cx = gatilho(d, cx, cy, v, bf, bl) + 8
        elif k == "icone":
            d._image.paste(Image.new("RGB", v.size, t["sec"]), (cx, cy - v.height // 2), v); cx += v.width + 8
        else:
            d.text((cx, cy), v, font=f22, fill=txt, anchor="lm"); cx += d.textlength(v, font=f22) + 8

def label(img, lb, nome, texto=True, fonte_label=None):
    cor = PALETA[zlib.crc32(nome.encode()) % len(PALETA)]
    d = ImageDraw.Draw(img); x0, y0, w, h = lb["x"], lb["y"], lb["largura"], lb["altura"]
    d.rectangle([x0, y0, x0+w-1, y0+h-1], fill=cor)
    if not texto: return
    linhas, atual = [], ""
    for p in nome.split():
        tst = (atual + " " + p).strip()
        if d.textlength(tst, font=f22) <= w - 16: atual = tst
        else: linhas.append(atual); atual = p
    linhas.append(atual); linhas = linhas[:4]
    y = y0 + (h - len(linhas) * 22) // 2 + 11
    for l in linhas: d.text((x0 + w // 2, y), l, font=f22, fill=(0x09,0x09,0x0b), anchor="mm"); y += 22

def desbotar(im, fundo, lado):
    out = im.copy(); px = out.load(); w, h = im.size
    for x in range(w):
        k = x / (w - 1); k = 1 - k if lado == "esq" else k; peso = 0.25 + 0.65 * k
        for y in range(h):
            r, g, b, a = px[x, y]
            if a: px[x, y] = (int(r + (fundo[0]-r)*peso), int(g + (fundo[1]-g)*peso), int(b + (fundo[2]-b)*peso), a)
    return out

def tela(tema, sistema, sigla, jogos):
    t = TEMAS[tema]
    im = Image.new("RGBA", (640, 480), t["fundo"] + (255,)); d = ImageDraw.Draw(im)
    for y in range(8, 480, 16):
        for x in range(8, 640, 16): d.rectangle([x, y, x+1, y+1], fill=t["borda"])
    chip(d, 26, [("texto", "12:45")], t, x=12)
    chip(d, 26, [("gatilho", "L"), ("texto", sigla), ("gatilho", "R")], t, centro=320)
    chip(d, 26, [("icone", Image.open(RES / "icones/battery-medium-24.png").getchannel("A")), ("texto", "76%")], t, direita=628)
    m = meta[sistema]; cy = 196
    for nome, cx, lado in ((jogos[0], 72, "esq"), (jogos[2], 568, "dir")):
        v = Image.open(RES / f"cartucho-{sistema}-vizinho.png").convert("RGBA"); label(v, m["vizinho"]["label"], nome, texto=False)
        v = desbotar(v, t["fundo"], lado); im.alpha_composite(v, (cx - v.width // 2, cy - v.height // 2))
    foco = Image.open(RES / f"cartucho-{sistema}.png").convert("RGBA"); label(foco, m["foco"]["label"], jogos[1])
    s = Image.new("RGBA", foco.size, t["sombra"] + (255,)); s.putalpha(foco.getchannel("A"))
    im.alpha_composite(s, (320 - foco.width // 2 + 8, cy - foco.height // 2 + 8)); im.alpha_composite(foco, (320 - foco.width // 2, cy - foco.height // 2))
    chip(d, 356, [("botao", "A"), ("texto", jogos[1])], t, cheia=True, centro=320)
    chip(d, 452, [("botao", "X"), ("texto", "Ajustes")], t, x=12)
    return im.convert("RGB")

telas = [tela("escuro", "gba", "GBA", ("Metroid Fusion", "Advance Wars", "Golden Sun")),
         tela("claro", "gba", "GBA", ("Metroid Fusion", "Advance Wars", "Golden Sun")),
         tela("escuro", "gb", "GB", ("Dr. Mario", "Kirby's Dream Land", "Tetris")),
         tela("claro", "pico8", "PICO-8", ("celeste", "poom", "porklike"))]
o = Image.new("RGB", (1296, 976), (120, 120, 120))
for i, im in enumerate(telas): o.paste(im, ((i % 2) * 656, (i // 2) * 496))
o.save(SAIDA)
