"""Preview da biblioteca: cartuchos com label gerado, uma tela por sistema.

Referencia visual para a implementacao em C. O label gerado segue a regra
do launcher: cor de fundo escolhida pelo hash do nome numa paleta fixa,
nome em Departure Mono 22 px, texto claro ou escuro pelo contraste.

Uso: python3 -I preview.py <fonte.otf> <pasta-dos-moldes> <saida.png>
"""

import json
import sys
import zlib
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

BG = (0x09, 0x09, 0x0B)  # COR_FUNDO (zinc-950)
SURF = (0x0F, 0x0F, 0x11)  # COR_SUPERFICIE
BORDA = (0x27, 0x27, 0x2A)  # COR_BORDA (zinc-800)
TXT = (0xFA, 0xFA, 0xFA)  # COR_TEXTO (zinc-50)
SEC = (0xA1, 0xA1, 0xAA)  # COR_TEXTO_SECUNDARIO (zinc-400)
DIS = (0x3F, 0x3F, 0x46)  # COR_TEXTO_DESABILITADO (zinc-700)
ACAO = (0xFA, 0xFA, 0xFA)  # COR_ACAO (primary)
ACAO_TEXTO = (0x18, 0x18, 0x1B)  # COR_ACAO_TEXTO (primary-foreground)
SOMBRA = (0x00, 0x00, 0x00)
SISTEMA = {
    "gb": ("GB", (0x9B, 0xBC, 0x0F)),
    "gbc": ("GBC", (0x1F, 0xB5, 0xAC)),
    "gba": ("GBA", (0x7B, 0x6C, 0xF0)),
    "pico8": ("PICO-8", (0xFF, 0x77, 0xA8)),
}
# Paleta dos labels gerados: tons saturados de etiqueta impressa.
PALETA_LABEL = [
    (0xC8, 0x3C, 0x2E), (0xE8, 0x9A, 0x1E), (0x2E, 0x8B, 0x57), (0x24, 0x6B, 0xB8),
    (0x7A, 0x3E, 0xA8), (0xD9, 0x5D, 0x8C), (0x1E, 0x9A, 0x9A), (0xEE, 0xD8, 0x9E),
]


def luminancia(c):
    def canal(v):
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = (canal(v) for v in c)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def quebrar(texto, fonte, largura, max_linhas):
    linhas, atual = [], ""
    for palavra in texto.split():
        teste = f"{atual} {palavra}".strip()
        if fonte.getlength(teste) <= largura:
            atual = teste
        else:
            if atual:
                linhas.append(atual)
            atual = palavra
    if atual:
        linhas.append(atual)
    if len(linhas) > max_linhas:
        linhas = linhas[:max_linhas]
        linhas[-1] = linhas[-1][: max(1, int(largura // fonte.getlength("M")) - 1)] + "…"
    return linhas


def label_gerado(nome, w, h, fonte):
    fundo = PALETA_LABEL[zlib.crc32(nome.encode()) % len(PALETA_LABEL)]
    texto = (0x09, 0x09, 0x0B) if luminancia(fundo) > 0.18 else (0xFA, 0xFA, 0xFA)
    im = Image.new("RGB", (w, h), fundo)
    d = ImageDraw.Draw(im)
    altura_linha = 22
    linhas = quebrar(nome, fonte, w - 12, max(1, (h - 12) // altura_linha))
    y = (h - len(linhas) * altura_linha) // 2
    for linha in linhas:
        d.text((w // 2, y + altura_linha // 2), linha, font=fonte, fill=texto, anchor="mm")
        y += altura_linha
    return im


def cartucho(molde, meta, nome, fonte):
    im = molde.copy()
    lb = meta["label"]
    im.paste(label_gerado(nome, lb["largura"], lb["altura"], fonte), (lb["x"], lb["y"]))
    return im


def cartucho_vizinho(molde, meta, nome):
    """Vizinho: so a cor do label; texto nesse tamanho seria ilegivel."""
    im = molde.copy()
    lb = meta["label"]
    fundo = PALETA_LABEL[zlib.crc32(nome.encode()) % len(PALETA_LABEL)]
    im.paste(Image.new("RGB", (lb["largura"], lb["altura"]), fundo), (lb["x"], lb["y"]))
    return im


def escurecer(im, fator):
    preto = Image.new("RGBA", im.size, (0, 0, 0, 255))
    escuro = Image.blend(im, preto, 1 - fator)
    escuro.putalpha(im.getchannel("A"))
    return escuro


def tela(sistema, jogos, foco, moldes, meta, f22, f33):
    im = Image.new("RGBA", (640, 480), BG)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 640, 47], fill=SURF)
    d.rectangle([0, 46, 640, 47], fill=BORDA)
    d.text((16, 13), "L1", font=f22, fill=DIS)
    d.text((596, 13), "R1", font=f22, fill=DIS)
    total = sum(d.textlength(r, font=f22) for r, _ in SISTEMA.values()) + (len(SISTEMA) - 1) * 32
    x = (640 - total) // 2  # abas centralizadas
    for chave, (rotulo, cor) in SISTEMA.items():
        w = d.textlength(rotulo, font=f22)
        d.text((x, 13), rotulo, font=f22, fill=TXT if chave == sistema else SEC)
        if chave == sistema:
            d.rectangle([x - 4, 44, x + w + 4, 47], fill=cor)
        x += w + 32

    centro_y = 200
    m = meta[sistema]
    principal = cartucho(moldes[sistema], m["foco"], jogos[foco], f22)
    for nome, cx in ((jogos[foco - 1], 96), (jogos[foco + 1], 544)):
        v = escurecer(cartucho_vizinho(moldes[sistema + "-vizinho"], m["vizinho"], nome), 0.45)
        im.alpha_composite(v, (cx - v.width // 2, centro_y - v.height // 2))
    px, py = 320 - principal.width // 2, centro_y - principal.height // 2
    sombra = Image.new("RGBA", principal.size, SOMBRA + (255,))
    sombra.putalpha(principal.getchannel("A"))
    im.alpha_composite(sombra, (px + 8, py + 8))
    im.alpha_composite(principal, (px, py))

    titulo = quebrar(jogos[foco], f33, 640 - 32, 2)
    y = 332  # topo fixo: o titulo cresce para baixo, longe do cartucho
    for linha in titulo:
        d.text((320, y), linha, font=f33, fill=TXT, anchor="mm")
        y += 36
    d.text((320, y + 4), f"{foco + 1} / {len(jogos)}", font=f22, fill=SEC, anchor="mm")
    d.rectangle([0, 436, 640, 480], fill=SURF)
    d.rectangle([0, 436, 640, 437], fill=BORDA)
    d.rectangle([16, 446, 40, 470], fill=ACAO)
    d.text((28, 458), "A", font=f22, fill=ACAO_TEXTO, anchor="mm")
    d.text((50, 447), "Jogar", font=f22, fill=TXT)
    x_aj = 640 - 16 - d.textlength("Ajustes", font=f22)
    d.rectangle([x_aj - 32, 446, x_aj - 9, 469], outline=SEC, width=2)
    d.text((x_aj - 20, 458), "X", font=f22, fill=SEC, anchor="mm")
    d.text((x_aj, 447), "Ajustes", font=f22, fill=TXT)
    return im


def main(fonte_path, moldes_dir, saida):
    f22 = ImageFont.truetype(fonte_path, 22)
    f33 = ImageFont.truetype(fonte_path, 33)
    meta = json.loads((moldes_dir / "cartuchos.json").read_text())
    moldes = {}
    for k in meta:
        moldes[k] = Image.open(moldes_dir / f"cartucho-{k}.png").convert("RGBA")
        moldes[k + "-vizinho"] = Image.open(moldes_dir / f"cartucho-{k}-vizinho.png").convert("RGBA")
    exemplos = {
        "gb": (["Kirby's Dream Land", "Tetris", "Wario Land"], 1),
        "gbc": (["Pokémon Crystal", "The Legend of Zelda: Oracle of Ages", "Wario Land 3"], 1),
        "gba": (["Metroid Fusion", "Pokémon Emerald", "Advance Wars"], 1),
        "pico8": (["Celeste", "Pico Night Punkin'", "Poom"], 1),
    }
    telas = [tela(s, j, f, moldes, meta, f22, f33) for s, (j, f) in exemplos.items()]
    folha = Image.new("RGBA", (640 * 2 + 16, 480 * 2 + 16), (0x40, 0x40, 0x40, 255))
    for i, t in enumerate(telas):
        folha.alpha_composite(t, ((i % 2) * 656, (i // 2) * 496))
    folha.convert("RGB").save(saida)


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
