#include "video.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "ambiente.h"

static SDL_Surface *quadro; // superficie do jogo, ja ampliada por `escala`
static SDL_Rect destino;    // onde ela aparece na tela de 640x480
static bool novo;
static bool modo_cheia;
static long long tempo_us;

// Geometria atual (muda quando o core manda outro tamanho de quadro).
static unsigned atual_l, atual_a;
static int escala;

// Tabelas 16 bits -> 0x00RRGGBB: 64k entradas de 4 bytes (256 KB), uma
// consulta por pixel em vez de deslocar e mascarar tres canais.
static Uint32 lut565[65536];
static Uint32 lut1555[32768];

// Linha do jogo ja ampliada na horizontal (ate 640 pixels).
static Uint32 linha[TELA_L];

static long long agora_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

void video_iniciar(void)
{
    for (int p = 0; p < 65536; p++) {
        Uint32 r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
        lut565[p] = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
    }
    for (int p = 0; p < 32768; p++) {
        Uint32 r = (p >> 10) & 0x1F, g = (p >> 5) & 0x1F, b = p & 0x1F;
        lut1555[p] = (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
    }
    atual_l = atual_a = 0;
}

void video_modo(bool cheia)
{
    modo_cheia = cheia;
}

static void nova_geometria(unsigned l, unsigned a)
{
    // Retangulo final: tela cheia = maior tamanho que cabe sem distorcer
    int dl, da;
    if (modo_cheia) {
        bool pela_largura = TELA_L * (int)a < TELA_A * (int)l;
        dl = pela_largura ? TELA_L : (TELA_A * (int)l + (int)a / 2) / (int)a;
        da = pela_largura ? (TELA_L * (int)a + (int)l / 2) / (int)l : TELA_A;
    }
    else {
        dl = da = 0; // pixel perfect: o proprio tamanho ampliado, abaixo
    }
    // Escala inteira do quadro: a maior que cabe no retangulo final (ou na tela)
    int ex = (modo_cheia ? dl : TELA_L) / (int)l, ey = (modo_cheia ? da : TELA_A) / (int)a;
    escala = ex < ey ? ex : ey;
    if (escala < 1) // maior que a tela: corta (nenhum core do insertOS chega aqui)
        escala = 1;
    int ql = (int)l * escala, qa = (int)a * escala;
    if (!modo_cheia) {
        dl = ql;
        da = qa;
    }
    if (dl > TELA_L)
        dl = TELA_L;
    if (da > TELA_A)
        da = TELA_A;
    destino = (SDL_Rect){(Sint16)((TELA_L - dl) / 2), (Sint16)((TELA_A - da) / 2), (Uint16)dl, (Uint16)da};
    quadro = tela_quadro(ql > TELA_L ? TELA_L : ql, qa > TELA_A ? TELA_A : qa);
    atual_l = l;
    atual_a = a;
    fprintf(stderr, "[motor] quadro %ux%u em %dx -> %dx%d, na tela %dx%d em (%d,%d)%s\n", l, a, escala, ql, qa, dl, da,
            destino.x, destino.y, modo_cheia ? " (tela cheia)" : "");
}

// Converte uma linha do core para 0x00RRGGBB, repetindo cada pixel
// `escala` vezes, ate `n` pixels de destino.
static int converter_linha(const void *orig, unsigned l, int n)
{
    int k = 0;
    switch (amb.formato) {
    case RETRO_PIXEL_FORMAT_RGB565: {
        const uint16_t *p = orig;
        for (unsigned x = 0; x < l && k < n; x++)
            for (int e = 0; e < escala && k < n; e++)
                linha[k++] = lut565[p[x]];
        break;
    }
    case RETRO_PIXEL_FORMAT_0RGB1555: {
        const uint16_t *p = orig;
        for (unsigned x = 0; x < l && k < n; x++)
            for (int e = 0; e < escala && k < n; e++)
                linha[k++] = lut1555[p[x] & 0x7FFF];
        break;
    }
    default: { // XRGB8888
        const uint32_t *p = orig;
        for (unsigned x = 0; x < l && k < n; x++) {
            uint32_t v = p[x] & 0xFFFFFF;
            for (int e = 0; e < escala && k < n; e++)
                linha[k++] = v;
        }
        break;
    }
    }
    return k;
}

void video_refresh(const void *dados, unsigned largura, unsigned altura, size_t pitch)
{
    if (!dados || !largura || !altura) // quadro repetido: a tela ja mostra o anterior
        return;
    long long t0 = agora_us();
    if (largura != atual_l || altura != atual_a)
        nova_geometria(largura, altura);
    if (!quadro)
        return;

    for (unsigned y = 0; y < altura; y++) {
        int y_q = (int)y * escala;
        if (y_q >= quadro->h)
            break;
        int n = converter_linha((const Uint8 *)dados + y * pitch, largura, quadro->w);
        for (int e = 0; e < escala && y_q + e < quadro->h; e++)
            memcpy((Uint8 *)quadro->pixels + (y_q + e) * quadro->pitch, linha, (size_t)n * 4);
    }
    novo = true;
    tempo_us += agora_us() - t0;
}

bool video_quadro_novo(void)
{
    bool n = novo;
    novo = false;
    return n;
}

void video_apresentar(void)
{
    if (quadro)
        tela_apresentar(quadro, &destino);
}

long long video_tempo_us(void)
{
    long long t = tempo_us;
    tempo_us = 0;
    return t;
}
