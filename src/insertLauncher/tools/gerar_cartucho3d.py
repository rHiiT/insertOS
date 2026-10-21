"""Converte o modelo 3D do cartucho (.obj) no cabecalho C do launcher.

O launcher nao le .obj: a malha vira uma tabela de triangulos em
`src/common/cartucho3d/cartucho3d_modelo.h` (o launcher e o bootScreen usam),
e a textura vai para `res/cartucho-3d.png` do launcher.

Tambem desenha `res/cartucho-3d-frente.png`: o cartucho de frente, no tamanho
e com a mesma conta do launcher (render_3d_frente). A pagina do celular o usa
na previa da capa (/api/cartucho); o retangulo do label e a cor do rebaixo
vazio saem no fim, para conferir com as constantes de index.html.

Modelo de origem: cartucho e caixa de Game Boy de leafthief (https://leafthief.itch.io/gbcartridge).
O arquivo traz tres pecas (caixa, cartucho deitado, cartucho em pe); so a
peca escolhida (`--peca`, padrao 2: o cartucho em pe) entra.

Normalizacao: a peca fica centrada na origem, com altura 1, y para cima e a
frente (a face do label) voltada para +z, que e onde fica a camera. Cada
triangulo sai com a normal para fora (regra da mao direita), para o launcher
descartar as faces de costas.

UV: em pixels da textura, com y para baixo (o .obj usa y para cima).

Uso: python3 -I gerar_cartucho3d.py <modelo.obj> <textura.png> <pasta-do-launcher>
     (no launcher: `make res`, com o modelo de tools/cartucho-3d.obj)
     [--peca N] [--label x,y,w,h]
"""

import argparse
import shutil
from pathlib import Path

from PIL import Image

# Area do label na textura (pixels): o quadrado cinza-claro da frente do cartucho.
LABEL_PADRAO = "20,91,29,28"

# Iguais ao launcher: CARTUCHO_3D_ALTURA (tokens.h), C3D_CAMERA e
# C3D_SEM_LABEL_SOMBRA (cartucho3d.c).
ALTURA = 248
CAMERA = 4.0
SEM_LABEL_SOMBRA = 85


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
    destino = Path(a.launcher).resolve()
    textura = destino / "res" / "cartucho-3d.png"
    if Path(a.textura).resolve() != textura.resolve():
        shutil.copyfile(a.textura, textura)
    with open(destino.parent / "common" / "cartucho3d" / "cartucho3d_modelo.h", "w") as out:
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
    desenhar_frente(tris, tex.convert("RGBA"), larg, (lx, ly, lw, lh), destino / "res" / "cartucho-3d-frente.png")


def desenhar_frente(tris, tex, larg, label, saida):
    """O cartucho de frente, como render_3d_frente no launcher. De frente so a
    face da frente aparece (as laterais ficam de perfil), e ela esta toda a
    mesma distancia da camera: a textura mapeia sem correcao de perspectiva."""
    # os mesmos numeros que o cabecalho guarda (6 casas)
    tris = [[tuple(round(c, 6) for c in canto) for canto in t] for t in tris]
    larg = round(larg, 6)
    w = int(ALTURA * larg + 0.5) + ALTURA // 16
    h = ALTURA + ALTURA // 16
    cx, cy = w // 2, h // 2
    foco = ALTURA * CAMERA
    zf = max(c[2] for t in tris for c in t)
    frente = [t for t in tris if all(abs(c[2] - zf) < 1e-6 for c in t)]
    lx, ly, lw, lh = label
    img = Image.new("RGBA", (w, h))
    px, tx = img.load(), tex.load()
    caixa = [w, h, -1, -1]
    for t in frente:
        p = [(cx + c[0] * foco / (CAMERA - c[2]), cy - c[1] * foco / (CAMERA - c[2]), c[3], c[4]) for c in t]
        area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1])
        x0, x1 = int(min(q[0] for q in p)), int(max(q[0] for q in p)) + 1
        y0, y1 = int(min(q[1] for q in p)), int(max(q[1] for q in p)) + 1
        for y in range(max(y0, 0), min(y1, h - 1) + 1):
            for x in range(max(x0, 0), min(x1, w - 1) + 1):
                sx, sy = x + 0.5, y + 0.5
                l0 = ((p[2][0] - p[1][0]) * (sy - p[1][1]) - (p[2][1] - p[1][1]) * (sx - p[1][0])) / area
                l1 = ((p[0][0] - p[2][0]) * (sy - p[2][1]) - (p[0][1] - p[2][1]) * (sx - p[2][0])) / area
                l2 = 1 - l0 - l1
                if min(l0, l1, l2) < -1e-4:
                    continue
                u = min(max(int(l0 * p[0][2] + l1 * p[1][2] + l2 * p[2][2]), 0), tex.width - 1)
                v = min(max(int(l0 * p[0][3] + l1 * p[1][3] + l2 * p[2][3]), 0), tex.height - 1)
                px[x, y] = tx[u, v][:3] + (255,)
                if lx <= u < lx + lw and ly <= v < ly + lh:
                    caixa = [min(caixa[0], x), min(caixa[1], y), max(caixa[2], x), max(caixa[3], y)]
    img.save(saida)
    r, g, b = tex.load()[lx - 4, ly + lh // 2][:3]
    vazio = tuple(c * SEM_LABEL_SOMBRA // 100 for c in (r, g, b))
    print(f"frente {w}x{h}: label [{caixa[0]}, {caixa[1]}, {caixa[2] - caixa[0] + 1}, {caixa[3] - caixa[1] + 1}],"
          f" rebaixo vazio #{vazio[0]:02X}{vazio[1]:02X}{vazio[2]:02X}")


if __name__ == "__main__":
    main()
