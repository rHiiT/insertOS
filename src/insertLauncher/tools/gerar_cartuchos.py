"""Gera os moldes de cartucho do launcher em pixel art.

Cada cartucho e desenhado numa grade de "pixels de arte" e ampliado 4x sem
suavizacao (escala inteira: o pixel art nao borra). A saida e um PNG por sistema mais `cartuchos.json` com o
retangulo do label em pixels de tela, que o launcher usa para compor o
label de cada jogo uma unica vez e salvar no cache.

Uso: python3 -I gerar_cartuchos.py <pasta-de-saida>
"""

import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

ESCALA = 4  # cartucho em foco
ESCALA_VIZINHO = 2  # vizinhos: escala inteira menor, sem borrar o pixel art
CONTORNO = (0x1A, 0x18, 0x1E)


def tons(base, claro, escuro):
    return {"base": base, "claro": claro, "escuro": escuro}


def corpo(d, w, h, t, chanfro=0):
    """Corpo com contorno, luz em cima/esquerda e sombra embaixo/direita."""
    pontos = [(0, 0), (w - 1 - chanfro, 0), (w - 1, chanfro), (w - 1, h - 1), (0, h - 1)]
    d.polygon(pontos, fill=t["base"], outline=CONTORNO)
    d.line([(1, 1), (w - 2 - chanfro, 1)], fill=t["claro"])
    d.line([(1, 1), (1, h - 2)], fill=t["claro"])
    d.line([(1, h - 2), (w - 2, h - 2)], fill=t["escuro"])
    d.line([(w - 2, chanfro + 1), (w - 2, h - 2)], fill=t["escuro"])
    if chanfro:
        d.line([(w - 1 - chanfro, 1), (w - 2, chanfro)], fill=t["escuro"])


def rebaixo(d, x0, y0, x1, y1, t):
    """Area rebaixada onde o label e colado: sombra em cima, luz embaixo."""
    d.rectangle([x0, y0, x1, y1], fill=t["escuro"])
    d.line([(x0, y1), (x1, y1)], fill=t["claro"])
    d.line([(x1, y0), (x1, y1)], fill=t["claro"])


def estrias(d, x0, x1, y, n, t):
    for i in range(n):
        d.line([(x0, y + i * 2), (x1, y + i * 2)], fill=t["escuro"])


def gb(t, aba=False):
    """Game Boy (DMG): 56x64, canto superior direito chanfrado.

    `aba=True` desenha a saliencia no topo dos cartuchos exclusivos de GBC.
    """
    w, h, topo = 56, 64, 3 if aba else 0
    im = Image.new("RGBA", (w, h + topo), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if aba:
        d.rectangle([8, 0, 31, topo], fill=t["base"], outline=CONTORNO)
        d.line([(9, 1), (30, 1)], fill=t["claro"])
    sub = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    corpo(ImageDraw.Draw(sub), w, h, t, chanfro=6)
    im.alpha_composite(sub, (0, topo))
    d = ImageDraw.Draw(im)
    oy = topo
    # relevo do logo e seta de insercao
    d.rectangle([6, oy + 4, 30, oy + 6], fill=t["escuro"])
    d.polygon([(40, oy + 4), (46, oy + 4), (43, oy + 7)], fill=t["escuro"])
    label = (7, oy + 11, 48, oy + 50)
    rebaixo(d, label[0] - 1, label[1] - 1, label[2] + 1, label[3] + 1, t)
    estrias(d, 10, 45, oy + 55, 3, t)
    return im, label


def insert(t):
    """insert: o corpo do Game Boy (mesma largura, 56) esticado para o label em 2:3.

    A janela do label tem 42x63 pixels de arte (168x252 de tela no 4x): a
    proporcao 2:3 das capas verticais do SteamGridDB (600x900), na largura
    do label do Game Boy. A cor e a do GB (o insert herda o cinza dele).
    """
    w, h = 56, 82
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    corpo(d, w, h, t, chanfro=6)
    d.rectangle([6, 3, 30, 5], fill=t["escuro"])
    d.polygon([(40, 3), (46, 3), (43, 6)], fill=t["escuro"])
    label = (7, 8, 48, 70)
    rebaixo(d, label[0] - 1, label[1] - 1, label[2] + 1, label[3] + 1, t)
    estrias(d, 10, 45, 74, 3, t)
    return im, label


def gba(t):
    """Game Boy Advance: 58x36, saliencia central no topo."""
    w, h, topo = 58, 36, 2
    im = Image.new("RGBA", (w, h + topo), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle([18, 0, 39, topo], fill=t["base"], outline=CONTORNO)
    sub = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    corpo(ImageDraw.Draw(sub), w, h, t)
    im.alpha_composite(sub, (0, topo))
    d = ImageDraw.Draw(im)
    oy = topo
    estrias(d, 4, 14, oy + 3, 2, t)
    estrias(d, 43, 53, oy + 3, 2, t)
    label = (5, oy + 8, 52, oy + 31)
    rebaixo(d, label[0] - 1, label[1] - 1, label[2] + 1, label[3] + 1, t)
    return im, label


def pico8():
    """PICO-8: inspirado no cartucho dos arquivos `.p8.png`.

    A janela do label tem 32x32 pixels de arte: 128 px de tela no 4x, o
    tamanho exato do label nativo do PICO-8 (128x128), que entra 1:1.
    """
    w, h = 40, 50
    t = tons((0x3A, 0x3A, 0x48), (0x5A, 0x5A, 0x6C), (0x22, 0x22, 0x2C))
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    corpo(d, w, h, t)
    # entalhes do topo e faixa de titulo embaixo
    for x in (4, 17, 30):
        d.rectangle([x, 0, x + 5, 2], fill=CONTORNO)
    label = (4, 4, 35, 35)
    rebaixo(d, label[0] - 1, label[1] - 1, label[2] + 1, label[3] + 1, t)
    d.rectangle([4, 39, 35, 45], fill=(0xFF, 0xF1, 0xE8), outline=CONTORNO)
    return im, label


SISTEMAS = {
    "gb": lambda: gb(tons((0x9E, 0x9C, 0xA2), (0xC0, 0xBE, 0xC4), (0x72, 0x70, 0x78))),
    "gbc": lambda: gb(tons((0x3E, 0x5E, 0x66), (0x5E, 0x86, 0x8E), (0x26, 0x3C, 0x42)), aba=True),
    "gba": lambda: gba(tons((0x6E, 0x6E, 0x78), (0x90, 0x90, 0x9A), (0x4C, 0x4C, 0x56))),
    "pico8": pico8,
    "insert": lambda: insert(tons((0x9E, 0x9C, 0xA2), (0xC0, 0xBE, 0xC4), (0x72, 0x70, 0x78))),
}


def main(saida):
    saida.mkdir(parents=True, exist_ok=True)
    meta = {}
    for nome, gerar in SISTEMAS.items():
        arte, (x0, y0, x1, y1) = gerar()
        meta[nome] = {}
        for sufixo, escala in (("", ESCALA), ("-vizinho", ESCALA_VIZINHO)):
            im = arte.resize((arte.width * escala, arte.height * escala), Image.NEAREST)
            im.save(saida / f"cartucho-{nome}{sufixo}.png")
            meta[nome][sufixo.strip("-") or "foco"] = {
                "largura": im.width,
                "altura": im.height,
                "label": {
                    "x": x0 * escala,
                    "y": y0 * escala,
                    "largura": (x1 - x0 + 1) * escala,
                    "altura": (y1 - y0 + 1) * escala,
                },
            }
    (saida / "cartuchos.json").write_text(json.dumps(meta, indent=2) + "\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
