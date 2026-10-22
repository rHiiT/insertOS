#!/usr/bin/env python3
"""Gera os sons da interface do insertOS (src/insertLauncher/res/sons/*.wav).

Sintese propria (sem amostras de terceiros): timbres de sino suaves com ataque
rapido e decaimento exponencial, no espirito dos sons de interface de consoles
Nintendo, sem copiar nenhum. WAV PCM 16 bits, estereo, 48 kHz (o que o /dev/dsp
do aparelho aceita sem reamostrar). Refazer: python3 tools/sons/gerar_sons.py

Hierarquia (pico em fracao de 1.0; o volume do sistema manda no resto):
  mover (o mais frequente) 0.22 < voltar/confirmar 0.32 < sistema 0.34 < inserir/ejetar 0.45
"""
import struct
import sys
import wave
from pathlib import Path

import numpy as np

TAXA = 48000
PASTA = Path(__file__).resolve().parents[2] / "src/insertLauncher/res/sons"
rng = np.random.default_rng(1985)  # fixo: o mesmo arquivo a cada execucao


def t(ms):
    return np.arange(int(TAXA * ms / 1000)) / TAXA


def env(n, ataque_ms, tau_ms):
    """Ataque linear curto e decaimento exponencial (tau = constante de tempo)."""
    x = np.arange(n) / TAXA
    e = np.exp(-x / (tau_ms / 1000))
    a = max(1, int(TAXA * ataque_ms / 1000))
    e[:a] *= np.linspace(0, 1, a)
    return e


def sino(freq, ms, tau_ms, parciais=((1, 1.0), (2, 0.22), (3.01, 0.07)), glide=0.0):
    """Sino: fundamental + parciais, com ligeira subida de afinacao no ataque (glide em Hz)."""
    x = t(ms)
    f = freq + glide * np.exp(-x / 0.012)
    fase = 2 * np.pi * np.cumsum(f) / TAXA
    s = sum(a * np.sin(fase * p) for p, a in parciais)
    return s * env(len(x), 1.5, tau_ms)


def ruido_filtrado(ms, f0, f1, q=2.0, tau_ms=60):
    """Ruido por um passa-faixa biquad cuja frequencia vai de f0 a f1 (o 'sopro')."""
    n = int(TAXA * ms / 1000)
    x = rng.standard_normal(n)
    y = np.zeros(n)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(n):
        f = f0 + (f1 - f0) * i / n
        w = 2 * np.pi * f / TAXA
        al = np.sin(w) / (2 * q)
        b0, b2, a0 = al, -al, 1 + al
        a1, a2 = -2 * np.cos(w), 1 - al
        yi = (b0 * x[i] + b2 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, x[i], y1, yi
        y[i] = yi
    return y * env(n, 6, tau_ms)


def passa_alta(x, corte=2500):
    """Passa-alta de 1 polo (o estalo do 'clack')."""
    rc = 1 / (2 * np.pi * corte)
    a = rc / (rc + 1 / TAXA)
    y = np.zeros_like(x)
    for i in range(1, len(x)):
        y[i] = a * (y[i - 1] + x[i] - x[i - 1])
    return y


def posicionar(base, trecho, ms):
    """Soma `trecho` em `base` a partir de `ms`; cresce `base` se precisar."""
    i = int(TAXA * ms / 1000)
    if len(base) < i + len(trecho):
        base = np.pad(base, (0, i + len(trecho) - len(base)))
    base[i : i + len(trecho)] += trecho
    return base


def eco(x, atraso_ms=70, ganho=0.22, vezes=3):
    """Cauda curta (3 repeticoes que caem): da corpo sem virar reverb pesado."""
    d = int(TAXA * atraso_ms / 1000)
    y = np.pad(x, (0, d * vezes))
    for k in range(1, vezes + 1):
        y[k * d : k * d + len(x)] += x * ganho**k
    return y


def finalizar(x, pico, fade_ms=8):
    """Normaliza ao pico, aplica fade de saida (sem clique no fim) e vira estereo."""
    x = x / np.max(np.abs(x)) * pico
    f = int(TAXA * fade_ms / 1000)
    x[-f:] *= np.linspace(1, 0, f)
    st = np.stack([x, x], axis=1)
    return (st * 32767).astype("<i2")


def gravar(nome, x):
    with wave.open(str(PASTA / f"{nome}.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(TAXA)
        w.writeframes(x.tobytes())
    print(f"{nome}.wav  {len(x) / TAXA * 1000:5.0f} ms  {len(x) * 4 / 1024:5.1f} KiB")


def main():
    PASTA.mkdir(parents=True, exist_ok=True)

    # mover: tique curto e redondo, 3 variacoes de afinacao (sobe/desce uma terca) para nao cansar
    for i, f in enumerate((1318.5, 1480.0, 1244.5), start=1):
        x = sino(f, 90, 14, parciais=((1, 1.0), (2, 0.18)))
        gravar(f"mover{i}", finalizar(x, 0.22))

    # confirmar (A): duas notas subindo (Mi6 -> Si6), a segunda com cauda de sino
    x = sino(1318.5, 60, 28)
    x = posicionar(x, sino(1975.5, 260, 85), 55)
    gravar("confirmar", finalizar(eco(x, 90, 0.18, 2), 0.32))

    # voltar (B): duas notas descendo, mais curtas e foscas (so fundamental + um parcial leve)
    x = sino(1174.7, 55, 24, parciais=((1, 1.0), (2, 0.10)))
    x = posicionar(x, sino(783.99, 150, 45, parciais=((1, 1.0), (2, 0.10))), 50)
    gravar("voltar", finalizar(x, 0.32))

    # sistema (L1/R1): sopro que sobe + tique no fim (o cartucho passa de uma pilha a outra)
    x = ruido_filtrado(150, 700, 2600, q=2.5, tau_ms=70)
    x = posicionar(x * 0.6, sino(1568.0, 80, 18, parciais=((1, 1.0), (2, 0.15))), 105)
    gravar("sistema", finalizar(x, 0.34))

    # inserir: pancada seca (corpo grave + estalo) e, logo depois, o sino de "pronto"
    corpo = np.sin(2 * np.pi * np.cumsum(150 * np.exp(-t(90) / 0.03) + 60) / TAXA) * env(len(t(90)), 1, 22)
    estalo = passa_alta(rng.standard_normal(len(t(30)))) * env(len(t(30)), 0.5, 5)
    ressonancia = sino(920, 70, 14, parciais=((1, 1.0), (2.4, 0.2)))
    x = corpo * 0.9
    x = posicionar(x, estalo * 0.55, 0)
    x = posicionar(x, ressonancia * 0.25, 4)
    x = posicionar(x, sino(1318.5, 90, 35) * 0.5, 85)
    x = posicionar(x, sino(1975.5, 300, 100) * 0.55, 120)
    gravar("inserir", finalizar(eco(x, 100, 0.16, 2), 0.45))

    # ejetar: sopro que desce + estalo fraco e um tom caindo (o cartucho sai e se solta)
    x = ruido_filtrado(130, 2200, 500, q=2.0, tau_ms=55) * 0.5
    queda = np.sin(2 * np.pi * np.cumsum(620 - 300 * np.minimum(t(140) / 0.14, 1)) / TAXA) * env(len(t(140)), 2, 40)
    x = posicionar(x, queda * 0.6, 20)
    x = posicionar(x, passa_alta(rng.standard_normal(len(t(18)))) * env(len(t(18)), 0.5, 4) * 0.35, 0)
    gravar("ejetar", finalizar(x, 0.45))


if __name__ == "__main__":
    sys.exit(main())
