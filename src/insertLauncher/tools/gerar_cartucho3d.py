"""Converte o modelo 3D do cartucho (.obj) no cabecalho C do launcher.

O launcher nao le .obj: a malha vira uma tabela de triangulos em
`cartucho3d_modelo.h`, e a textura vai para `res/cartucho-3d.png`.

Modelo de origem: cartucho e caixa de Game Boy de leafthief (https://leafthief.itch.io/gbcartridge).
O arquivo traz tres pecas (caixa, cartucho deitado, cartucho em pe); so a
peca escolhida (`--peca`, padrao 2: o cartucho em pe) entra.

Normalizacao: a peca fica centrada na origem, com altura 1, y para cima e a
frente (a face do label) voltada para +z, que e onde fica a camera. Cada
triangulo sai com a normal para fora (regra da mao direita), para o launcher
descartar as faces de costas.

UV: em pixels da textura, com y para baixo (o .obj usa y para cima).

Uso: python3 -I gerar_cartucho3d.py <modelo.obj> <textura.png> <pasta-do-launcher>
     [--peca N] [--label x,y,w,h]
"""

import argparse
import shutil
from pathlib import Path

from PIL import Image

# Area do label na textura (pixels): o quadrado cinza-claro da frente do cartucho.
LABEL_PADRAO = "20,91,29,28"


def ler_pecas(caminho):
    """Separa o .obj em pecas: cada bloco de `v` depois de faces comeca uma nova."""
    verts, uvs, pecas = [], [], []
    atual = None
    for linha in Path(caminho).read_text().splitlines():
        p = linha.split()
        if not p:
            continue
        if p[0] == "v":
            if atual is None or atual["faces"]:
                atual = {"faces": []}
                pecas.append(atual)
            verts.append(tuple(float(x) for x in p[1:4]))
        elif p[0] == "vt":
            uvs.append(tuple(float(x) for x in p[1:3]))
        elif p[0] == "f":
            face = []
            for canto in p[1:]:
                idx = canto.split("/")
                face.append((int(idx[0]) - 1, int(idx[1]) - 1))
            atual["faces"].append(face)
    return verts, uvs, pecas


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cruz(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def ponto(a, b):
    return sum(x * y for x, y in zip(a, b))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("obj")
    ap.add_argument("textura")
    ap.add_argument("launcher")
    ap.add_argument("--peca", type=int, default=2)
    ap.add_argument("--label", default=LABEL_PADRAO)
    a = ap.parse_args()

    verts, uvs, pecas = ler_pecas(a.obj)
    peca = pecas[a.peca]
    usados = sorted({v for f in peca["faces"] for v, _ in f})
    xs = [verts[i][0] for i in usados]
    ys = [verts[i][1] for i in usados]
    zs = [verts[i][2] for i in usados]
    centro = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2)
    altura = max(ys) - min(ys)

    # A frente do cartucho original olha para -z: girar 180 graus em y
    # (x e z trocam de sinal) a deixa de frente para a camera.
    def pos(i):
        x, y, z = sub(verts[i], centro)
        return (-x / altura, y / altura, -z / altura)

    tex = Image.open(a.textura)
    lado = tex.size[0]

    tris = []
    for f in peca["faces"]:
        for k in range(1, len(f) - 1):  # leque: quad vira dois triangulos
            t = [f[0], f[k], f[k + 1]]
            p = [pos(v) for v, _ in t]
            n = cruz(sub(p[1], p[0]), sub(p[2], p[0]))
            meio = tuple(sum(c) / 3 for c in zip(*p))
            if ponto(n, meio) < 0:  # normal para dentro: inverte a ordem
                t[1], t[2] = t[2], t[1]
                p[1], p[2] = p[2], p[1]
            linha = []
            for (_, vt), q in zip(t, p):
                u, v = uvs[vt]
                linha.append((*q, u * lado, (1 - v) * lado))
            tris.append(linha)

    lx, ly, lw, lh = (int(x) for x in a.label.split(","))
    destino = Path(a.launcher)
    shutil.copyfile(a.textura, destino / "res" / "cartucho-3d.png")
    with open(destino / "cartucho3d_modelo.h", "w") as out:
        out.write("// Gerado por tools/gerar_cartucho3d.py: nao editar a mao.\n")
        out.write('// Modelo de cartucho de Game Boy de leafthief (https://leafthief.itch.io/gbcartridge).\n')
        out.write("#ifndef INSERT_CARTUCHO3D_MODELO_H\n#define INSERT_CARTUCHO3D_MODELO_H\n\n")
        out.write(f"#define C3D_TEXTURA_LADO {lado}\n")
        out.write(f"#define C3D_LABEL_X {lx}\n#define C3D_LABEL_Y {ly}\n")
        out.write(f"#define C3D_LABEL_W {lw}\n#define C3D_LABEL_H {lh}\n")
        larg = (max(xs) - min(xs)) / altura
        prof = (max(zs) - min(zs)) / altura
        out.write(f"#define C3D_LARGURA {larg:.6f}f // altura = 1\n")
        out.write(f"#define C3D_PROFUNDIDADE {prof:.6f}f\n")
        out.write(f"#define C3D_NUM_TRI {len(tris)}\n\n")
        out.write("// Cada canto: x, y, z (altura 1, frente para +z) e u, v em pixels da textura.\n")
        out.write("static const float C3D_TRI[C3D_NUM_TRI][3][5] = {\n")
        for t in tris:
            cantos = ", ".join("{" + ", ".join(f"{c:.6f}f" for c in canto) + "}" for canto in t)
            out.write(f"    {{{cantos}}},\n")
        out.write("};\n\n#endif\n")
    print(f"{len(tris)} triangulos, textura {lado}px, largura {larg:.3f}, profundidade {prof:.3f}")


if __name__ == "__main__":
    main()
