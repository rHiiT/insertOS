"""Gera as mascaras de icone (Lucide) usadas pelas telas da marca.

Reaproveita o gerador do launcher (`src/insertLauncher/tools/gerar_icones.py`):
mesma versao fixa do Lucide, mesmo limiar, mesmo estilo de pixel. So a lista
de icones muda. A saida fica versionada em `tools/marca/icones/`, assim o
`gerar_marca.py` roda sem rede e sem `rsvg-convert` (a imagem insertos-dev
nao tem).

Requer `rsvg-convert` (pacote librsvg2-bin) e rede.
Uso: python3 -I tools/marca/gerar_icones_marca.py
"""

import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "src/insertLauncher/tools"))

import gerar_icones  # noqa: E402

# icone: tamanhos gerados (24 = traco de 2 px; o resto e ampliado por vizinho)
gerar_icones.ICONES = {
    "power": [24],
    "save": [24],
    "battery-warning": [24],
    "gamepad-2": [24],
    "smartphone": [24],
    "triangle-alert": [24],
}

if __name__ == "__main__":
    gerar_icones.main(Path(__file__).resolve().parent / "icones")
