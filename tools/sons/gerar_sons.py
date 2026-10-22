#!/usr/bin/env python3
"""Gera os sons da interface do insertOS (src/insertLauncher/res/sons/*.wav) no estilo do GBA.

Um mini-APU do Game Boy Advance, sintese propria (sem amostras de terceiros, nada copiado de jogo):

  pulse  : onda quadrada com ciclo de trabalho 12,5 / 25 / 50 / 75 %, afinada pelo registrador de
           11 bits (f = 131072 / (2048 - x)), volume de 4 bits (0 a 15) com envelope em degraus
  wave   : 32 amostras de 4 bits repetidas (o "baixo" e as pancadas graves)
  noise  : LFSR de 15 ou 7 bits (o 7 bits solta um ruido "afinado", metalico)

Cada canal e gerado a 262,144 kHz (8x a taxa do GBA), os canais somam e o resultado desce para
32,768 kHz (a taxa de saida do GBA), e e quantizado em 8 bits (o DAC do GBA tem 9). Depois sobe para
48 kHz por interpolacao linear: o aparelho recebe 48 kHz estereo, sem reamostrar. O degrau de volume
de 4 bits e a quantizacao de 8 bits sao o "granulado" de bits que combina com a interface pixelada.

Cada som e UMA acao (a tabela esta em docs/ux/sons.md). Refazer:
    python3 tools/sons/gerar_sons.py            # grava os WAVs
    python3 tools/sons/gerar_sons.py --previa   # grava tambem /tmp/previa-sons.wav (todos em sequencia)

Hierarquia de volume (pico, fracao de 1.0): mover 0.22 < limite 0.26 < tecla/confirmacoes 0.30-0.34 <
avisos 0.36-0.38 < momentos (boot, inserir, ejetar, sucesso) 0.40-0.45. O volume do sistema manda no resto.
"""
import sys
import wave
from pathlib import Path

import numpy as np

TAXA_SAIDA = 48000
TAXA_GBA = 32768
SOBRE = 8  # canais gerados a 8 x 32768 Hz
TAXA_INTERNA = TAXA_GBA * SOBRE
PASTA = Path(__file__).resolve().parents[2] / "src/insertLauncher/res/sons"
DUTY = {12.5: 0.125, 25: 0.25, 50: 0.5, 75: 0.75}


def amostras(ms):
    return int(TAXA_INTERNA * ms / 1000)


def reg_freq(f):
    """Afinacao do pulse: o registrador de 11 bits (a frequencia sai quantizada, como no hardware)."""
    x = int(round(2048 - 131072 / f))
    x = min(max(x, 0), 2047)
    return 131072 / (2048 - x)


def envelope(n, vol0, passo_ms, sobe=False):
    """Volume de 4 bits em degraus: um degrau a cada `passo_ms` (no GBA: periodo x 15,625 ms)."""
    t = np.arange(n) / TAXA_INTERNA * 1000
    degraus = np.floor(t / passo_ms) if passo_ms > 0 else np.zeros(n)
    v = vol0 + degraus if sobe else vol0 - degraus
    return np.clip(v, 0, 15)


def pulse(f0, ms, duty=50, vol=12, passo_ms=0, f1=None):
    """Canal de pulso. `f1` faz uma varredura (sweep) linear de f0 a f1 ao longo da nota."""
    n = amostras(ms)
    if f1 is None:
        f = np.full(n, reg_freq(f0))
    else:
        f = np.array([reg_freq(x) for x in np.linspace(f0, f1, 24)])
        f = np.repeat(f, int(np.ceil(n / 24)))[:n]
    fase = (np.cumsum(f) / TAXA_INTERNA) % 1.0
    d = DUTY[duty]
    # Media zero, como a saida do GBA (o capacitor de saida bloqueia o DC): um pulso de 25% sem isso
    # carrega um nivel fixo que estala ao ligar e ao desligar a nota.
    onda = np.where(fase < d, 1.0 - d, -d) / max(d, 1.0 - d)
    return onda * envelope(n, vol, passo_ms) / 15


def wave_ch(f0, ms, tabela, vol=15, passo_ms=0, f1=None):
    """Canal de onda: `tabela` tem 32 niveis de 4 bits (0 a 15); f1 faz a varredura de f0 a f1."""
    n = amostras(ms)
    f = np.linspace(f0, f1 if f1 is not None else f0, n)
    fase = (np.cumsum(f) / TAXA_INTERNA) % 1.0
    idx = (fase * 32).astype(int) % 32
    onda = (np.asarray(tabela)[idx] - 7.5) / 7.5
    return onda * envelope(n, vol, passo_ms) / 15


TRIANGULO = list(range(16)) + list(range(15, -1, -1))  # o baixo macio
ONDA_SERRA = list(range(16)) * 2  # mais ranhuda


def noise(ms, hz0, hz1=None, curto=False, vol=12, passo_ms=0, semente=0x7FFF):
    """Ruido do LFSR (15 bits, ou 7 bits com curto=True). `hz0` e `hz1` sao a taxa de passos do LFSR."""
    n = amostras(ms)
    hz = np.linspace(hz0, hz1 if hz1 is not None else hz0, n)
    fase = np.cumsum(hz) / TAXA_INTERNA
    passos = fase.astype(int)
    lfsr = semente
    bits = np.empty(passos[-1] + 2)
    for i in range(len(bits)):
        b = (lfsr ^ (lfsr >> 1)) & 1
        lfsr = (lfsr >> 1) | (b << (6 if curto else 14))
        if curto:
            lfsr &= 0x7F
        bits[i] = 1.0 if (lfsr & 1) == 0 else -1.0
    return bits[passos] * envelope(n, vol, passo_ms) / 15


def na(base, trecho, ms):
    """Soma `trecho` em `base` a partir de `ms`, crescendo `base` se precisar."""
    i = amostras(ms)
    if len(base) < i + len(trecho):
        base = np.pad(base, (0, i + len(trecho) - len(base)))
    base[i : i + len(trecho)] += trecho
    return base


def nota(base, f, ms_inicio, ms, **kw):
    return na(base, pulse(f, ms, **kw), ms_inicio)


def renderizar(x, pico, fade_ms=6):
    """Mistura -> 32,768 kHz -> 8 bits -> 48 kHz estereo, normalizado ao pico (o granulado fica)."""
    x = x / max(np.max(np.abs(x)), 1e-9)
    # 262 kHz -> 32,768 kHz: media de blocos (filtro caixa), como o GBA amostra os canais
    n = len(x) // SOBRE * SOBRE
    x = x[:n].reshape(-1, SOBRE).mean(axis=1)
    x = x / max(np.max(np.abs(x)), 1e-9)
    x = np.round(x * 127) / 127  # 8 bits: o degrau do DAC
    # 32,768 kHz -> 48 kHz por interpolacao linear
    destino = np.arange(int(len(x) * TAXA_SAIDA / TAXA_GBA)) * TAXA_GBA / TAXA_SAIDA
    x = np.interp(destino, np.arange(len(x)), x)
    f = int(TAXA_SAIDA * fade_ms / 1000)
    x[-f:] *= np.linspace(1, 0, f)  # sem clique no fim
    x = x / max(np.max(np.abs(x)), 1e-9) * pico
    est = np.stack([x, x], axis=1)
    return (est * 32767).astype("<i2")


def gravar(nome, pcm, quiet=False):
    with wave.open(str(PASTA / f"{nome}.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(TAXA_SAIDA)
        w.writeframes(pcm.tobytes())
    if not quiet:
        print(f"{nome:10s} {len(pcm) / TAXA_SAIDA * 1000:5.0f} ms  {len(pcm) * 4 / 1024:6.1f} KiB")


def sons():
    """Cada entrada: nome -> (mistura, pico). Notas: Mi6 1318,5 | Fa#6 1480 | Si6 1975,5 | Do6 1046,5."""
    s = {}

    # mover: tique de uma nota so (cursor, letra, ajuste fino)
    s["mover"] = (pulse(1318.5, 34, duty=25, vol=10, passo_ms=15.6), 0.22)

    # sistema: o "segundo tique", uma segunda acima (Fa#6): L1/R1 troca de pilha
    s["sistema"] = (pulse(1480.0, 44, duty=25, vol=11, passo_ms=15.6), 0.26)

    # confirmar (A): Mi6 -> Si6, a segunda com o brilho de uma oitava acima mais fraca
    x = nota(np.zeros(1), 1318.5, 0, 62, duty=50, vol=12, passo_ms=31)
    x = nota(x, 1975.5, 58, 190, duty=50, vol=12, passo_ms=46.9)
    x = nota(x, 3951.0, 58, 90, duty=12.5, vol=5, passo_ms=15.6)
    s["confirmar"] = (x, 0.32)

    # voltar (B) e fechar painel: duas notas descendo, mais foscas (pulse 75%)
    x = nota(np.zeros(1), 1174.7, 0, 52, duty=75, vol=11, passo_ms=31)
    x = nota(x, 783.99, 50, 150, duty=75, vol=11, passo_ms=31)
    s["voltar"] = (x, 0.30)

    # abrir: Do6 Mi6 Sol6 subindo rapido, a ultima segura (abre um painel ou uma tela)
    x = nota(np.zeros(1), 1046.5, 0, 38, duty=25, vol=11, passo_ms=31)
    x = nota(x, 1318.5, 36, 38, duty=25, vol=11, passo_ms=31)
    x = nota(x, 1568.0, 72, 130, duty=25, vol=12, passo_ms=31)
    s["abrir"] = (x, 0.32)

    # ligar: La5 -> Mi6 (alternar para ligado: Sons, Wi-Fi, tema claro, tela cheia)
    x = nota(np.zeros(1), 880.0, 0, 46, duty=50, vol=12, passo_ms=31)
    x = nota(x, 1318.5, 44, 120, duty=50, vol=12, passo_ms=31)
    s["ligar"] = (x, 0.32)

    # desligar: o inverso, Mi6 -> La5 (alternar para desligado)
    x = nota(np.zeros(1), 1318.5, 0, 46, duty=50, vol=12, passo_ms=31)
    x = nota(x, 880.0, 44, 120, duty=50, vol=12, passo_ms=31)
    s["desligar"] = (x, 0.30)

    # aviso: dois bipes finos e iguais (pulse 12,5%): pede confirmacao antes de apagar
    x = nota(np.zeros(1), 987.8, 0, 62, duty=12.5, vol=12, passo_ms=0)
    x = nota(x, 987.8, 100, 78, duty=12.5, vol=12, passo_ms=15.6)
    s["aviso"] = (x, 0.36)

    # apagar: ruido curto que cai (o item sumiu) e um tom grave que desce
    x = noise(150, 24000, 2500, curto=False, vol=13, passo_ms=26)
    x = na(x, wave_ch(220, 130, TRIANGULO, vol=13, passo_ms=26, f1=75), 0)
    s["apagar"] = (x, 0.34)

    # sucesso: arpejo Do6 Mi6 Sol6 Do7, o ultimo longo com eco de oitava (acabou bem)
    x = nota(np.zeros(1), 1046.5, 0, 52, duty=25, vol=12, passo_ms=31)
    x = nota(x, 1318.5, 50, 52, duty=25, vol=12, passo_ms=31)
    x = nota(x, 1568.0, 100, 52, duty=25, vol=12, passo_ms=31)
    x = nota(x, 2093.0, 150, 260, duty=25, vol=13, passo_ms=46.9)
    x = nota(x, 4186.0, 150, 110, duty=12.5, vol=5, passo_ms=15.6)
    s["sucesso"] = (x, 0.42)

    # erro: dois zumbidos graves (pulse 50% em Re#3), nao deu / nao pode
    x = nota(np.zeros(1), 155.6, 0, 84, duty=50, vol=13, passo_ms=0)
    x = nota(x, 155.6, 118, 120, duty=50, vol=13, passo_ms=31)
    x = na(x, noise(30, 9000, curto=True, vol=7, passo_ms=15.6), 0)
    s["erro"] = (x, 0.36)

    # inserir: pancada (ruido + grave que cai), o clique de encaixe e o jingle Mi6 -> Si6
    x = noise(34, 30000, 9000, curto=False, vol=15, passo_ms=15.6)
    x = na(x, wave_ch(165, 120, TRIANGULO, vol=15, passo_ms=31, f1=52), 0)
    x = na(x, noise(14, 14000, curto=True, vol=9, passo_ms=15.6), 58)
    x = nota(x, 1318.5, 92, 70, duty=25, vol=12, passo_ms=31)
    x = nota(x, 1975.5, 150, 300, duty=25, vol=13, passo_ms=62.5)
    x = nota(x, 3951.0, 150, 120, duty=12.5, vol=5, passo_ms=15.6)
    s["inserir"] = (x, 0.45)

    # ejetar: estalo e um tom que cai (o cartucho sai e se solta), sopro de ruido por cima
    x = noise(120, 28000, 6000, curto=False, vol=9, passo_ms=26)
    x = na(x, pulse(1180, 150, duty=25, vol=12, passo_ms=31, f1=520), 8)
    x = na(x, noise(16, 12000, curto=True, vol=8, passo_ms=15.6), 0)
    s["ejetar"] = (x, 0.42)

    # limite: o direcional bateu no fim da lista; um "tum" baixo e seco (nao e erro, so nao ha mais)
    x = nota(np.zeros(1), 196.0, 0, 46, duty=50, vol=10, passo_ms=15.6)
    x = na(x, noise(14, 7000, curto=True, vol=7, passo_ms=15.6), 0)
    s["limite"] = (x, 0.26)

    # boot: a subida do ligar do console (Do5 Mi5 Sol5 Do6) e o acorde final Mi6+Sol6 sobre um grave
    x = nota(np.zeros(1), 523.25, 0, 66, duty=25, vol=11, passo_ms=31)
    x = nota(x, 659.25, 64, 66, duty=25, vol=11, passo_ms=31)
    x = nota(x, 784.0, 128, 66, duty=25, vol=11, passo_ms=31)
    x = nota(x, 1046.5, 192, 80, duty=25, vol=12, passo_ms=31)
    x = nota(x, 1318.5, 270, 420, duty=50, vol=12, passo_ms=62.5)
    x = nota(x, 1568.0, 270, 420, duty=25, vol=9, passo_ms=62.5)
    x = na(x, wave_ch(130.8, 520, TRIANGULO, vol=13, passo_ms=62.5), 0)
    s["boot"] = (x, 0.40)

    # adeus (desligar o aparelho): a descida Sol5 Mi5 Do5 Sol4 e o grave que some
    x = nota(np.zeros(1), 784.0, 0, 78, duty=50, vol=12, passo_ms=31)
    x = nota(x, 659.25, 76, 78, duty=50, vol=12, passo_ms=31)
    x = nota(x, 523.25, 152, 78, duty=50, vol=12, passo_ms=31)
    x = nota(x, 392.0, 228, 300, duty=50, vol=12, passo_ms=62.5)
    x = na(x, wave_ch(130.8, 480, TRIANGULO, vol=12, passo_ms=62.5, f1=98), 152)
    s["adeus"] = (x, 0.38)

    # suspender: duas notas descendo, discretas (a tela vai apagar)
    x = nota(np.zeros(1), 880.0, 0, 70, duty=75, vol=10, passo_ms=31)
    x = nota(x, 659.25, 68, 170, duty=75, vol=10, passo_ms=46.9)
    s["suspender"] = (x, 0.30)

    # acordar: o inverso, duas notas subindo
    x = nota(np.zeros(1), 659.25, 0, 70, duty=25, vol=10, passo_ms=31)
    x = nota(x, 880.0, 68, 170, duty=25, vol=11, passo_ms=46.9)
    s["acordar"] = (x, 0.30)
    return s


def main():
    PASTA.mkdir(parents=True, exist_ok=True)
    previa = []
    for nome, (mistura, pico) in sons().items():
        pcm = renderizar(mistura, pico)
        gravar(nome, pcm)
        previa.append((nome, pcm))
    if "--previa" in sys.argv:
        silencio = np.zeros((int(TAXA_SAIDA * 0.45), 2), dtype="<i2")
        corpo = np.concatenate([np.concatenate([p, silencio]) for _, p in previa])
        with wave.open("/tmp/previa-sons.wav", "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(TAXA_SAIDA)
            w.writeframes(corpo.tobytes())
        print("previa: /tmp/previa-sons.wav (" + ", ".join(n for n, _ in previa) + ")")


if __name__ == "__main__":
    sys.exit(main())
