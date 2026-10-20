"""Gera as imagens com a marca do insertOS: boot, desligar, bateria,
carregamento, instalador, icone do cartao e icones da pagina do celular.

Substituem as imagens com a marca do Onion. Cada arquivo sai no mesmo
tamanho e modo de cor do original que ele troca (ver `SAIDAS`), porque o
codigo C desenha alguns por cima de outros em posicoes fixas.

Identidade (docs/ui/tokens.md, secao Marca): tema escuro (e o claro, nas telas
do sistema: o bootScreen escolhe pelo tema do launcher), paleta zinc, grade
de pontos do fundo do launcher, Departure Mono em multiplos de 11 px, icones
Lucide em pixel, canto cortado. A marca e o cartucho de Game Boy do launcher
(inserir o cartucho: "insert") com o label zinc, sem cor de fora da paleta.

Entradas (versionadas): a fonte em static/build/.tmp_update/res/fonts, o molde
do cartucho em src/insertLauncher/res e as mascaras de icone em
tools/marca/icones (geradas por gerar_icones_marca.py).

Uso (na raiz do repositorio): python3 -I tools/marca/gerar_marca.py
       ou: make with-dev CMD="python3 -I tools/marca/gerar_marca.py"
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

RAIZ = Path(__file__).resolve().parents[2]
FONTE = RAIZ / "static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf"
# O cartucho de Game Boy da marca. Era o molde do GB no launcher, antes de o
# cartucho 3D ser o unico; ficou aqui so para a marca.
MOLDE = Path(__file__).resolve().parent / "cartucho-gb.png"
MOLDE_LABEL = (28, 44, 168, 160)  # area do label no PNG
ICONES = Path(__file__).resolve().parent / "icones"

# cor: os mesmos valores de src/insertLauncher/tokens.h (tema escuro)
BRANCO = (0xFF, 0xFF, 0xFF)
ZINC_50 = (0xFA, 0xFA, 0xFA)
ZINC_100 = (0xF4, 0xF4, 0xF5)
ZINC_200 = (0xE4, 0xE4, 0xE7)
ZINC_300 = (0xD4, 0xD4, 0xD8)
ZINC_400 = (0xA1, 0xA1, 0xAA)
ZINC_500 = (0x71, 0x71, 0x7A)
ZINC_700 = (0x3F, 0x3F, 0x46)
ZINC_800 = (0x27, 0x27, 0x2A)
ZINC_900 = (0x18, 0x18, 0x1B)
ZINC_925 = (0x0F, 0x0F, 0x11)
ZINC_950 = (0x09, 0x09, 0x0B)
AMBAR_400 = (0xFB, 0xBF, 0x24)
VERMELHO_400 = (0xF8, 0x71, 0x71)
VERMELHO_600 = (0xDC, 0x26, 0x26)
# cor: marca. Label do cartucho escuro com o "OS" claro, como os botoes de
# acao do launcher no tema escuro invertidos (COR_ACAO_TEXTO / COR_ACAO)
COR_LABEL = ZINC_900
COR_LABEL_TEXTO = ZINC_50

# Os COR_* abaixo valem para o tema ativo (usar_tema); as funcoes leem na hora
# da chamada, nao na definicao.
TEMAS = {
    "escuro": dict(fundo=ZINC_950, superficie=ZINC_925, borda=ZINC_800, texto=ZINC_50,
                   texto_secundario=ZINC_400, sombra=ZINC_700, perigo=VERMELHO_400),
    "claro": dict(fundo=BRANCO, superficie=BRANCO, borda=ZINC_200, texto=ZINC_950,
                  texto_secundario=ZINC_500, sombra=ZINC_300, perigo=VERMELHO_600),
}


def usar_tema(nome):
    global COR_FUNDO, COR_SUPERFICIE, COR_BORDA, COR_TEXTO, COR_TEXTO_SECUNDARIO, COR_SOMBRA, COR_PERIGO
    t = TEMAS[nome]
    COR_FUNDO, COR_SUPERFICIE, COR_BORDA = t["fundo"], t["superficie"], t["borda"]
    COR_TEXTO, COR_TEXTO_SECUNDARIO = t["texto"], t["texto_secundario"]
    COR_SOMBRA, COR_PERIGO = t["sombra"], t["perigo"]


usar_tema("escuro")

# tipo, espaco e grade: tokens.h
TIPO_BODY = 22
TIPO_TITULO = 44
TIPO_DISPLAY = 66
GRADE_PASSO = 16
GRADE_PONTO = 2
BORDA = 2
CANTO = 2
SOMBRA_DESLOC = 8
LINHA = 32  # altura de linha do corpo (22 px + respiro)

W, H = 640, 480


# ------------------------------------------------------------- primitivas


def fonte(px):
    return ImageFont.truetype(str(FONTE), px)


def tela(com_grade=True):
    """Fundo do launcher: cor de fundo e grade de pontos na cor da borda."""
    im = Image.new("RGB", (W, H), COR_FUNDO)
    if com_grade:
        d = ImageDraw.Draw(im)
        for y in range(GRADE_PASSO // 2, H, GRADE_PASSO):
            for x in range(GRADE_PASSO // 2, W, GRADE_PASSO):
                d.rectangle([x, y, x + GRADE_PONTO - 1, y + GRADE_PONTO - 1], fill=COR_BORDA)
    return im


def texto(im, xy, s, px=TIPO_BODY, cor=None, ancora="mm"):
    """Texto sem suavizacao: a Departure Mono em multiplo de 11 cai no pixel."""
    cor = COR_TEXTO if cor is None else cor
    d = ImageDraw.Draw(im)
    d.fontmode = "1"
    d.text(xy, s, font=fonte(px), fill=cor, anchor=ancora)


def largura(s, px=TIPO_BODY):
    return int(fonte(px).getlength(s))


def quebrar(s, px, max_w):
    linhas, atual = [], ""
    for palavra in s.split():
        teste = f"{atual} {palavra}".strip()
        if largura(teste, px) <= max_w:
            atual = teste
        else:
            linhas.append(atual)
            atual = palavra
    linhas.append(atual)
    return linhas


def caixa(im, x0, y0, x1, y1, fundo=None, borda=None):
    """Pilula/cartao de contorno com canto cortado (tokens: BORDA, CANTO)."""
    fundo = COR_SUPERFICIE if fundo is None else fundo
    borda = COR_BORDA if borda is None else borda
    d = ImageDraw.Draw(im)
    d.rectangle([x0, y0, x1, y1], fill=borda)
    d.rectangle([x0 + BORDA, y0 + BORDA, x1 - BORDA, y1 - BORDA], fill=fundo)
    for cx, cy in ((x0, y0), (x1 - CANTO + 1, y0), (x0, y1 - CANTO + 1), (x1 - CANTO + 1, y1 - CANTO + 1)):
        d.rectangle([cx, cy, cx + CANTO - 1, cy + CANTO - 1], fill=COR_FUNDO)


def icone(im, nome, centro, escala=2, cor=None):
    """Mascara Lucide de 24 px ampliada por vizinho (escala inteira) e pintada."""
    cor = COR_TEXTO if cor is None else cor
    m = Image.open(ICONES / f"{nome}-24.png").getchannel("A")
    m = m.resize((24 * escala, 24 * escala), Image.NEAREST)
    x, y = centro[0] - m.width // 2, centro[1] - m.height // 2
    im.paste(Image.new("RGB", m.size, cor), (x, y), m)


def botao(im, centro, letra, fundo=None, cor=None):
    """Botao ABXY: circulo de pixel de 22 px com a letra (tokens: BOTAO_TAM)."""
    fundo = COR_TEXTO if fundo is None else fundo
    cor = COR_FUNDO if cor is None else cor
    d = ImageDraw.Draw(im)
    x, y = centro[0] - 11, centro[1] - 11
    d.rectangle([x + 6, y, x + 15, y + 21], fill=fundo)
    d.rectangle([x, y + 6, x + 21, y + 15], fill=fundo)
    d.rectangle([x + 2, y + 2, x + 19, y + 19], fill=fundo)
    texto(im, centro, letra, cor=cor)


# ------------------------------------------------------------------- marca


def cartucho(escala=4, label="OS"):
    """Cartucho de GB do launcher com o label zinc (a marca)."""
    molde = Image.open(MOLDE).convert("RGBA")
    x, y, w, h = MOLDE_LABEL
    lab = Image.new("RGBA", (w, h), COR_LABEL + (255,))
    if label:
        texto(lab, (w // 2, h // 2), label, px=TIPO_DISPLAY, cor=COR_LABEL_TEXTO)
    molde.alpha_composite(lab, (x, y))
    if escala != 4:
        molde = molde.resize((molde.width * escala // 4, molde.height * escala // 4), Image.NEAREST)
    return molde


def colar_cartucho(im, centro, escala=2, sombra=True):
    c = cartucho(escala)
    x, y = centro[0] - c.width // 2, centro[1] - c.height // 2
    if sombra:
        desloc = SOMBRA_DESLOC * escala // 4
        im.paste(Image.new("RGB", c.size, COR_SOMBRA), (x + desloc, y + desloc), c.getchannel("A"))
    im.paste(c.convert("RGB"), (x, y), c.getchannel("A"))
    return c.size


def palavra_marca(im, centro, px=TIPO_TITULO, ancora="mm"):
    """'insertOS': 'insert' no texto, 'OS' no secundario."""
    total = largura("insertOS", px)
    if ancora == "mm":
        x = centro[0] - total // 2
    else:  # "lm": alinhado a esquerda
        x = centro[0]
    texto(im, (x, centro[1]), "insert", px, COR_TEXTO, "lm")
    texto(im, (x + largura("insert", px), centro[1]), "OS", px, COR_TEXTO_SECUNDARIO, "lm")


def marca(im, cy):
    """Cartucho + palavra, centrados em torno de cy."""
    colar_cartucho(im, (W // 2, cy - 44), escala=2)
    palavra_marca(im, (W // 2, cy + 64))


# ------------------------------------------------------------------- telas


def boot():
    # bootScreen.c escreve a versao em (20, 450) e a mensagem em (620, 450)
    im = tela()
    marca(im, 220)
    return im


def boot_fundo():
    """O boot sem o cartucho: o bootScreen desenha por cima o cartucho 3D
    girando, centrado onde o da marca fica (320, 176)."""
    im = tela()
    palavra_marca(im, (W // 2, 220 + 64))
    return im


def aviso(icones, titulo, linhas=(), cor_icone=None):
    """Tela de um aviso: icone(s) 48 px, titulo e linhas secundarias."""
    im = tela()
    passo = 96
    x0 = W // 2 - passo * (len(icones) - 1) // 2
    for i, nome in enumerate(icones):
        icone(im, nome, (x0 + i * passo, 196), cor=cor_icone)
    texto(im, (W // 2, 264), titulo)
    for i, s in enumerate(linhas):
        texto(im, (W // 2, 264 + LINHA * (i + 1)), s, cor=COR_TEXTO_SECUNDARIO)
    return im


def desligando():
    return aviso(["power"], "Desligando…")


def salvando_desligando():
    return aviso(["save", "power"], "Salvando o jogo e desligando…")


def abrindo_jogo():
    # "Carregando" ja e a bateria na tomada (menu rapido); aqui e o jogo
    return aviso(["gamepad-2"], "Abrindo o jogo…")


def salvando_jogo():
    return aviso(["save"], "Salvando o jogo…")


def erro_arquivo():
    # runtime.sh (codigo 404): bootScreen ErroArquivo
    return aviso(["triangle-alert"], "Jogo não encontrado", ["O arquivo não está no cartão."], COR_PERIGO)


def erro_jogo():
    # runtime.sh (jogo morreu): bootScreen ErroJogo "Código do erro: N" (a
    # mensagem do canto inferior e do bootScreen.c, nao da imagem)
    return aviso(["triangle-alert"], "O jogo fechou", ["de forma inesperada."], COR_PERIGO)


def bateria_fraca():
    return aviso(["battery-warning"], "Bateria fraca", ["Conecte o carregador."], COR_PERIGO)


QUADROS_CARGA = 24  # chargingState.c le chargingState0..23
QUADROS_POR_GOMO = 4


def carregando(quadro):
    """Bateria em pixel (unidade de 6 px) enchendo um gomo a cada 4 quadros."""
    im = tela()
    d = ImageDraw.Draw(im)
    u = 6
    bw, bh = 30, 14  # corpo, em unidades
    x0 = W // 2 - (bw + 2) * u // 2
    y0 = 200 - bh * u // 2

    def bloco(x, y, w, h, cor):
        d.rectangle([x0 + x * u, y0 + y * u, x0 + (x + w) * u - 1, y0 + (y + h) * u - 1], fill=cor)

    bloco(0, 0, bw, bh, COR_TEXTO_SECUNDARIO)
    bloco(1, 1, bw - 2, bh - 2, COR_FUNDO)
    bloco(bw, 4, 2, 6, COR_TEXTO_SECUNDARIO)
    gomos = quadro // QUADROS_POR_GOMO  # 0..5
    for g in range(gomos):
        bloco(3 + g * 5, 3, 4, bh - 6, COR_TEXTO)
    texto(im, (W // 2, 300), "Carregando bateria", cor=COR_TEXTO_SECUNDARIO)
    return im


def instalador_fundo():
    # installUI.c: versao em (10, 10), mensagem em y 414, barra em y 470
    im = tela()
    marca(im, 200)
    return im


SLIDES = [
    ("gamepad-2", "Seus jogos viram cartuchos",
     "Escolha com ← e → e aperte A para jogar. L1 e R1 trocam de sistema."),
    ("smartphone", "Coloque seus jogos",
     "Envie pelo celular em Conectar celular ou copie para a pasta Roms do cartão."),
    ("save", "O jogo salva sozinho",
     "No jogo, MENU salva e volta à biblioteca. Insira o cartucho de novo para continuar."),
    ("power", "Botão POWER",
     "Um toque suspende o console. Segure para salvar e desligar."),
]


def slide(i):
    """Dica do primeiro uso, mostrada pelo installUI durante a instalacao."""
    nome, titulo, corpo = SLIDES[i]
    im = tela()
    x0, x1 = 48, W - 48
    txt_x = x0 + 24 + 48 + 24
    linhas = quebrar(corpo, TIPO_BODY, x1 - 24 - txt_x)
    alto = 24 + LINHA + LINHA * len(linhas) + 16 + LINHA + 8
    y0 = 216 - alto // 2
    caixa(im, x0, y0, x1, y0 + alto)
    icone(im, nome, (x0 + 24 + 24, y0 + 24 + 24))
    y = y0 + 24 + LINHA // 2
    texto(im, (txt_x, y), titulo, ancora="lm")
    for s in linhas:
        y += LINHA
        texto(im, (txt_x, y), s, cor=COR_TEXTO_SECUNDARIO, ancora="lm")
    rodape = y0 + alto - 8 - LINHA // 2
    texto(im, (txt_x, rodape), f"{i + 1}/{len(SLIDES)}", cor=COR_TEXTO_SECUNDARIO, ancora="lm")
    texto(im, (x1 - 24, rodape), "← →", cor=COR_TEXTO_SECUNDARIO, ancora="rm")
    return im


def listras():
    """Faixa animada da barra de progresso: diagonais de 8 px, periodo 16.

    O installUI desloca a janela de 640 px em 4 px por quadro e volta a 0 em
    16, por isso o desenho repete a cada 16 px e tem 16 px de sobra (656).
    """
    im = Image.new("RGB", (656, 10), COR_BORDA)
    for y in range(10):
        for x in range(656):
            if (x + y) % 16 < 8:
                im.putpixel((x, y), COR_SOMBRA)
    return im


def firmware():
    # install.sh mostra com `infoPanel -i`: a imagem ocupa a tela inteira
    im = tela()
    icone(im, "triangle-alert", (W // 2, 112), cor=AMBAR_400)
    texto(im, (W // 2, 176), "Firmware desatualizado")
    linhas = [
        "O insertOS precisa do firmware",
        "20220419 da Miyoo ou mais novo.",
        "A instalação não pode continuar.",
    ]
    for i, s in enumerate(linhas):
        texto(im, (W // 2, 176 + LINHA * (i + 1)), s, cor=COR_TEXTO_SECUNDARIO)
    texto(im, (W // 2, 320), "Atualize o firmware em:", cor=COR_TEXTO_SECUNDARIO)
    texto(im, (W // 2, 320 + LINHA), "lemiyoo.cn/upgrade/mini", cor=COR_TEXTO)
    # acao: pilula de contorno com (A) OK, como as do launcher
    w = 12 + 22 + 8 + largura("OK") + 12
    x0, y0 = 12, 452 - 17
    caixa(im, x0, y0, x0 + w - 1, y0 + 33)
    botao(im, (x0 + 12 + 11, 452), "A")
    texto(im, (x0 + 12 + 22 + 8, 452), "OK", ancora="lm")
    return im


def logo_topo():
    """`miyoo-topbar` do tema (148x42): o logo no canto do cabecalho."""
    im = Image.new("RGBA", (148, 42), (0, 0, 0, 0))
    palavra_marca(im, (0, 21), px=TIPO_BODY, ancora="lm")
    return im


def icone_cartao(destino):
    """sdcard.ico (autorun.inf): o cartucho da marca em 16 a 256 px."""
    # 1 px de arte; abaixo de 128 px o "OS" do label vira borrao e sai
    arte = cartucho(4, label="").resize((56, 64), Image.NEAREST)

    def quadrado(img, lado):
        q = Image.new("RGBA", (lado, lado), (0, 0, 0, 0))
        q.alpha_composite(img, ((lado - img.width) // 2, (lado - img.height) // 2))
        return q

    imgs = {
        256: quadrado(cartucho(4), 256),
        128: quadrado(cartucho(2), 128),
        64: quadrado(arte, 64),
    }
    for lado in (48, 32, 16):
        imgs[lado] = quadrado(arte, 64).resize((lado, lado), Image.LANCZOS)
    ordem = [imgs[s] for s in (256, 128, 64, 48, 32, 16)]
    ordem[0].save(destino, format="ICO", sizes=[(s, s) for s in (256, 128, 64, 48, 32, 16)], append_images=ordem[1:])


def icone_app(lado, escala):
    """Icone da pagina do celular na tela inicial (manifest e iPhone).

    Quadrado cheio no fundo do launcher (o iOS pinta de preto o que for
    transparente e arredonda os cantos sozinho), com o cartucho da marca em
    escala inteira no centro. No de 512 o cartucho cabe no circulo de 80% do
    lado, a area segura dos icones "maskable" do Android.
    """
    im = Image.new("RGB", (lado, lado), COR_FUNDO)
    colar_cartucho(im, (lado // 2, lado // 2), escala=escala)
    return im


# ------------------------------------------------------------------ saidas

BOOT = RAIZ / "src/bootScreen/res"
CARGA = RAIZ / "src/chargingState/res"
INSTALADOR = RAIZ / "src/installUI/res"
INSTALADOR_DIST = RAIZ / "static/dist/miyoo/app/.tmp_update/res"
CONECTAR = RAIZ / "src/insertServidor/res/conectar"

# arquivo: (funcao, modo de cor do original)
SAIDAS = {
    BOOT / "bootScreen.png": (boot, "RGBA"),
    BOOT / "bootScreen_fundo.png": (boot_fundo, "RGB"),
    BOOT / "Screen_Off.png": (desligando, "RGBA"),
    BOOT / "Screen_Off_Save.png": (salvando_desligando, "RGB"),
    BOOT / "lowBat.png": (bateria_fraca, "RGBA"),
    BOOT / "Erro_Arquivo.png": (erro_arquivo, "RGB"),
    BOOT / "Erro_Jogo.png": (erro_jogo, "RGB"),
    BOOT / "Screen_Loading.png": (abrindo_jogo, "RGB"),
    BOOT / "Screen_Saving.png": (salvando_jogo, "RGB"),
    INSTALADOR / "waitingBG.png": (instalador_fundo, "RGB"),
    INSTALADOR / "progress_stripes.png": (listras, "RGB"),
    INSTALADOR_DIST / "firmware.png": (firmware, "RGBA"),
    RAIZ / "static/build/miyoo/app/skin/miyoo-topbar.png": (logo_topo, "RGBA"),
    RAIZ / "static/tema-padrao/skin/miyoo-topbar.png": (logo_topo, "RGBA"),
    CONECTAR / "icone-512.png": ((lambda: icone_app(512, 4)), "RGB"),
    CONECTAR / "icone-192.png": ((lambda: icone_app(192, 2)), "RGB"),
    CONECTAR / "apple-touch-icon.png": ((lambda: icone_app(180, 2)), "RGB"),
}
# Telas que o bootScreen mostra no tema claro do launcher: <nome>_claro.png
# ao lado do escuro (o bootScreen escolhe pelo "tema" de insertLauncher.state).
TELAS_DO_SISTEMA = [p for p in SAIDAS if p.parent == BOOT]
for _p in TELAS_DO_SISTEMA:
    _gerar, _modo = SAIDAS[_p]
    SAIDAS[_p.with_name(_p.stem + "_claro.png")] = (_gerar, _modo, "claro")
for _i in range(len(SLIDES)):
    SAIDAS[INSTALADOR / f"installSlide{_i}.png"] = ((lambda i=_i: slide(i)), "RGB")
for _q in range(QUADROS_CARGA):
    SAIDAS[CARGA / f"chargingState{_q}.png"] = ((lambda q=_q: carregando(q)), "RGB")
    # No tema claro do launcher, o chargingState.c le chargingState_claro<N>.png
    SAIDAS[CARGA / f"chargingState_claro{_q}.png"] = ((lambda q=_q: carregando(q)), "RGB", "claro")


def main():
    for caminho, (gerar, modo, *tema) in SAIDAS.items():
        caminho.parent.mkdir(parents=True, exist_ok=True)
        usar_tema(tema[0] if tema else "escuro")
        gerar().convert(modo).save(caminho, optimize=True)
    usar_tema("escuro")
    icone_cartao(RAIZ / "static/build/.tmp_update/res/sdcard.ico")
    print(f"{len(SAIDAS) + 1} arquivos gerados")


if __name__ == "__main__":
    sys.exit(main())
