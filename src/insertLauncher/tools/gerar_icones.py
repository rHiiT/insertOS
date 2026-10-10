"""Gera os icones do launcher a partir do Lucide (lucide.dev, licenca ISC).

O SDL 1.2 do Miyoo nao desenha SVG, entao cada icone vira um PNG no build.
O PNG e uma mascara: branco com alfa 0 ou 255. O launcher pinta a mascara
com a cor do tema na hora, entao o mesmo arquivo serve aos dois temas.

Estilo: o Lucide e desenhado com traco suave; aqui ele e rasterizado em
24 px e o alfa passa por um limiar, sem meio-tom, para casar com a
Departure Mono. A versao 48 px e a de 24 ampliada 2x por vizinho mais
proximo, mantendo o mesmo pixel.

Requer `rsvg-convert` (pacote librsvg2-bin).
Uso: python3 -I gerar_icones.py <pasta-de-saida>
"""

import io
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

from PIL import Image

VERSAO = "1.52.0"  # fixa: atualizar o Lucide e uma decisao, nao um efeito colateral
URL = f"https://registry.npmjs.org/lucide-static/-/lucide-static-{VERSAO}.tgz"
LIMIAR = 110

# icone: tamanhos gerados
ICONES = {
    "sun": [24],
    "moon": [24],
    "battery-full": [24],
    "battery-medium": [24],
    "battery-low": [24],
    "battery-warning": [24],
    "folder-open": [48],
    "smartphone": [24],
    "wifi": [24],
    "circle-check": [24],
    "frame": [24],
    "gamepad-2": [24],
    "info": [24],
    "wifi-off": [24],
    "wifi-zero": [24],
    "wifi-low": [24],
    "wifi-high": [24],
    "lock": [24],
    "image-down": [24],
    "gauge": [24],
    "volume-2": [24],
    "battery-charging": [24],
    "history": [24],
}


def baixar_pacote():
    """Le o tarball do Lucide em memoria e devolve so os arquivos usados."""
    with urllib.request.urlopen(URL) as resposta:
        dados = resposta.read()
    queridos = {f"package/icons/{n}.svg" for n in ICONES} | {"package/LICENSE"}
    arquivos = {}
    with tarfile.open(fileobj=io.BytesIO(dados), mode="r:gz") as tar:
        for membro in tar.getmembers():
            if membro.name in queridos and membro.isfile():
                arquivos[membro.name] = tar.extractfile(membro).read()
    faltando = queridos - arquivos.keys()
    if faltando:
        sys.exit(f"faltam no Lucide {VERSAO}: {sorted(faltando)}")
    return arquivos


def mascara(svg, px=24):
    png = subprocess.run(
        ["rsvg-convert", "-w", str(px), "-h", str(px)], input=svg, capture_output=True, check=True
    ).stdout
    alfa = Image.open(io.BytesIO(png)).convert("RGBA").getchannel("A")
    alfa = alfa.point(lambda v: 255 if v >= LIMIAR else 0)
    icone = Image.new("RGBA", (px, px), (255, 255, 255, 0))
    icone.putalpha(alfa)
    return icone


def main(saida):
    saida.mkdir(parents=True, exist_ok=True)
    arquivos = baixar_pacote()
    for nome, tamanhos in ICONES.items():
        base = mascara(arquivos[f"package/icons/{nome}.svg"])
        for px in tamanhos:
            img = base if px == 24 else base.resize((px, px), Image.NEAREST)
            img.save(saida / f"{nome}-{px}.png")
    (saida / "LUCIDE-LICENSE.txt").write_bytes(arquivos["package/LICENSE"])
    print(f"{sum(len(t) for t in ICONES.values())} icones do Lucide {VERSAO} em {saida}")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
