#include "video.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ambiente.h"
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

static SDL_Surface *alvo;
static bool novo;
static long long tempo_us;

// Geometria atual (muda quando o core manda outro tamanho de quadro).
static unsigned atual_l, atual_a;
static int escala, x0, y0;
static int limpar_bordas; // quadros que ainda limpam a tela toda (troca de tamanho)

// Tabelas 16 bits -> pixel do alvo: 64k entradas de 4 bytes (256 KB), uma
// consulta por pixel em vez de deslocar e mascarar tres canais.
static Uint32 lut565[65536];
static Uint32 lut1555[32768];
static bool xrgb_direto; // alvo ja e 0x00RRGGBB: XRGB8888 copia sem converter

// Linha do jogo ja ampliada na horizontal (ate 640 pixels).
static Uint32 linha[TELA_L];

static bool modo_cheia;
static Uint32 *fundo; // 640x480 no formato do alvo, ou NULL (bordas pretas)

// Tela cheia: linhas do quadro ja ampliadas na horizontal e as tabelas de
// pesos (8 bits) de cada coluna e linha de destino.
#define MAX_LINHAS 480
static Uint32 hbuf[MAX_LINHAS][TELA_L];
static int cheia_dl, cheia_da; // tamanho do destino
static short col0[TELA_L], lin0[TELA_A];
static unsigned char colw[TELA_L], linw[TELA_A]; // peso do pixel seguinte (0..255)

static long long agora_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

void video_iniciar(SDL_Surface *s)
{
    alvo = s;
    const SDL_PixelFormat *f = s->format;
    for (int p = 0; p < 65536; p++) {
        int r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
        lut565[p] = SDL_MapRGB(f, (Uint8)(r << 3 | r >> 2), (Uint8)(g << 2 | g >> 4), (Uint8)(b << 3 | b >> 2));
    }
    for (int p = 0; p < 32768; p++) {
        int r = (p >> 10) & 0x1F, g = (p >> 5) & 0x1F, b = p & 0x1F;
        lut1555[p] = SDL_MapRGB(f, (Uint8)(r << 3 | r >> 2), (Uint8)(g << 3 | g >> 2), (Uint8)(b << 3 | b >> 2));
    }
    xrgb_direto = f->BytesPerPixel == 4 && f->Rmask == 0xFF0000 && f->Gmask == 0xFF00 && f->Bmask == 0xFF;
    atual_l = atual_a = 0;
}

static void pintar_fundo(void)
{
    if (SDL_MUSTLOCK(alvo))
        SDL_LockSurface(alvo);
    for (int y = 0; y < alvo->h; y++) {
        Uint8 *dst = (Uint8 *)alvo->pixels + y * alvo->pitch;
        if (fundo)
            memcpy(dst, fundo + y * TELA_L, (size_t)alvo->w * 4);
        else
            memset(dst, 0, (size_t)alvo->w * 4);
    }
    if (SDL_MUSTLOCK(alvo))
        SDL_UnlockSurface(alvo);
}

void video_limpar(void)
{
    if (alvo)
        pintar_fundo();
}

void video_modo(bool cheia)
{
    modo_cheia = cheia && xrgb_direto && alvo; // o bilinear mistura canais na posicao 0x00RRGGBB
}

void video_fundo(const char *arquivo)
{
    free(fundo);
    fundo = NULL;
    FILE *f = arquivo ? fopen(arquivo, "rb") : NULL;
    if (!f)
        return;
    Uint8 *rgb = malloc(TELA_L * TELA_A * 3);
    fundo = malloc(TELA_L * TELA_A * sizeof(Uint32));
    if (rgb && fundo && fread(rgb, 3, TELA_L * TELA_A, f) == TELA_L * TELA_A) {
        for (int i = 0; i < TELA_L * TELA_A; i++)
            fundo[i] = SDL_MapRGB(alvo->format, rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    }
    else {
        free(fundo);
        fundo = NULL;
    }
    free(rgb);
    fclose(f);
}

// Pesos de um eixo: o pixel de destino i cai em (i + 0,5) * orig / dest - 0,5
// do original (centro com centro), preso a [0, orig - 1].
static void tabela_eixo(short *indice, unsigned char *peso, int dest, int orig)
{
    for (int i = 0; i < dest; i++) {
        long pos = ((2L * i + 1) * orig * 128) / dest - 128; // em 1/256 de pixel
        if (pos < 0)
            pos = 0;
        if (pos > (long)(orig - 1) * 256)
            pos = (long)(orig - 1) * 256;
        indice[i] = (short)(pos >> 8);
        peso[i] = (unsigned char)(pos & 0xFF);
    }
}

// a * (256 - w) + b * w, canal a canal (R e B juntos, G a parte).
static inline Uint32 misturar(Uint32 a, Uint32 b, unsigned w)
{
    unsigned iw = 256 - w;
    Uint32 rb = (((a & 0xFF00FF) * iw + (b & 0xFF00FF) * w) >> 8) & 0xFF00FF;
    Uint32 g = (((a & 0x00FF00) * iw + (b & 0x00FF00) * w) >> 8) & 0x00FF00;
    return rb | g;
}

// dst = a * (1 - w/256) + b * w/256 para n pixels, byte a byte. No ARM, 4
// pixels por vez com NEON: a - b em 16 bits vezes o peso de 7 bits, sem
// estourar o s16 (255 * 128 = 32640).
static void misturar_linhas(Uint32 *dst, const Uint32 *a, const Uint32 *b, int n, unsigned w)
{
    int i = 0;
#ifdef __ARM_NEON
    int16_t w7 = (int16_t)((w + 1) >> 1); // 0..128
    for (; i + 4 <= n; i += 4) {
        uint8x16_t va = vld1q_u8((const uint8_t *)(a + i));
        uint8x16_t vb = vld1q_u8((const uint8_t *)(b + i));
        int16x8_t dl = vreinterpretq_s16_u16(vsubl_u8(vget_low_u8(vb), vget_low_u8(va)));
        int16x8_t dh = vreinterpretq_s16_u16(vsubl_u8(vget_high_u8(vb), vget_high_u8(va)));
        dl = vshrq_n_s16(vmulq_n_s16(dl, w7), 7);
        dh = vshrq_n_s16(vmulq_n_s16(dh, w7), 7);
        int16x8_t al = vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(va)));
        int16x8_t ah = vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(va)));
        uint8x8_t rl = vqmovun_s16(vaddq_s16(al, dl));
        uint8x8_t rh = vqmovun_s16(vaddq_s16(ah, dh));
        vst1q_u8((uint8_t *)(dst + i), vcombine_u8(rl, rh));
    }
#endif
    for (; i < n; i++)
        dst[i] = misturar(a[i], b[i], w);
}

static void nova_geometria(unsigned l, unsigned a)
{
    if (modo_cheia && a <= MAX_LINHAS) {
        // Maior tamanho que cabe sem distorcer (GB 533x480, GBA 640x427, PICO-8 480x480)
        bool pela_largura = 640 * (int)a < 480 * (int)l;
        cheia_dl = pela_largura ? 640 : (480 * (int)l + (int)a / 2) / (int)a;
        cheia_da = pela_largura ? (640 * (int)a + (int)l / 2) / (int)l : 480;
        x0 = (TELA_L - cheia_dl) / 2;
        y0 = (TELA_A - cheia_da) / 2;
        tabela_eixo(col0, colw, cheia_dl, (int)l);
        tabela_eixo(lin0, linw, cheia_da, (int)a);
        escala = 0; // 0: caminho da tela cheia
        atual_l = l;
        atual_a = a;
        limpar_bordas = 2;
        fprintf(stderr, "[motor] quadro %ux%u em tela cheia bilinear -> %dx%d em (%d,%d)\n", l, a, cheia_dl, cheia_da,
                x0, y0);
        return;
    }
    int ex = TELA_L / (int)l, ey = TELA_A / (int)a;
    escala = ex < ey ? ex : ey;
    if (escala < 1) // maior que a tela: corta no centro (nenhum core do insertOS chega aqui)
        escala = 1;
    x0 = (TELA_L - (int)l * escala) / 2;
    y0 = (TELA_A - (int)a * escala) / 2;
    atual_l = l;
    atual_a = a;
    limpar_bordas = 2; // as duas paginas, se a superficie tiver buffer duplo
    fprintf(stderr, "[motor] quadro %ux%u em %dx -> %dx%d em (%d,%d)\n", l, a, escala, (int)l * escala,
            (int)a * escala, x0, y0);
}

// Converte uma linha do core para o formato do alvo, repetindo cada pixel
// `escala` vezes. Devolve quantos pixels do alvo a linha ocupa.
static int converter_linha(const void *orig, unsigned l, int pula, int n)
{
    int k = 0;
    switch (amb.formato) {
    case RETRO_PIXEL_FORMAT_RGB565: {
        const uint16_t *p = orig;
        for (unsigned x = pula; x < l && k < n; x++)
            for (int e = 0; e < escala && k < n; e++)
                linha[k++] = lut565[p[x]];
        break;
    }
    case RETRO_PIXEL_FORMAT_0RGB1555: {
        const uint16_t *p = orig;
        for (unsigned x = pula; x < l && k < n; x++)
            for (int e = 0; e < escala && k < n; e++)
                linha[k++] = lut1555[p[x] & 0x7FFF];
        break;
    }
    default: { // XRGB8888
        const uint32_t *p = orig;
        for (unsigned x = pula; x < l && k < n; x++) {
            uint32_t c = p[x];
            Uint32 v = xrgb_direto ? (c & 0xFFFFFF)
                                   : SDL_MapRGB(alvo->format, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c);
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
    if (!dados || !alvo || !largura || !altura) // quadro repetido: a tela ja mostra o anterior
        return;
    long long t0 = agora_us();
    if (largura != atual_l || altura != atual_a)
        nova_geometria(largura, altura);

    if (SDL_MUSTLOCK(alvo))
        SDL_LockSurface(alvo);
    if (limpar_bordas > 0) {
        pintar_fundo();
        limpar_bordas--;
    }

    if (escala == 0) { // tela cheia
        int sl = (int)largura;
        escala = 1; // converter_linha copia um pixel por pixel do core
        for (unsigned y = 0; y < altura; y++) {
            converter_linha((const Uint8 *)dados + y * pitch, largura, 0, sl);
            Uint32 *h = hbuf[y];
            for (int x = 0; x < cheia_dl; x++) {
                int i = col0[x];
                h[x] = colw[x] && i + 1 < sl ? misturar(linha[i], linha[i + 1], colw[x]) : linha[i];
            }
        }
        escala = 0;
        for (int y = 0; y < cheia_da; y++) {
            int i = lin0[y];
            Uint32 *dst = (Uint32 *)((Uint8 *)alvo->pixels + (y0 + y) * alvo->pitch) + x0;
            if (linw[y] && i + 1 < (int)altura) {
                misturar_linhas(dst, hbuf[i], hbuf[i + 1], cheia_dl, linw[y]);
            }
            else
                memcpy(dst, hbuf[i], (size_t)cheia_dl * 4);
        }
        if (SDL_MUSTLOCK(alvo))
            SDL_UnlockSurface(alvo);
        novo = true;
        tempo_us += agora_us() - t0;
        return;
    }

    // Recorte quando o quadro passa da tela (so com escala 1 e quadro grande).
    int dx = x0, dy = y0, pula_x = 0, pula_y = 0;
    if (dx < 0) {
        pula_x = -dx;
        dx = 0;
    }
    if (dy < 0) {
        pula_y = -dy;
        dy = 0;
    }
    int largura_max = TELA_L - dx;
    for (unsigned y = (unsigned)pula_y; y < altura; y++) {
        int y_tela = dy + ((int)y - pula_y) * escala;
        if (y_tela >= TELA_A)
            break;
        const Uint8 *orig = (const Uint8 *)dados + y * pitch;
        int n = converter_linha(orig, largura, pula_x, largura_max);
        for (int e = 0; e < escala && y_tela + e < TELA_A; e++)
            memcpy((Uint8 *)alvo->pixels + (y_tela + e) * alvo->pitch + dx * 4, linha, (size_t)n * 4);
    }
    if (SDL_MUSTLOCK(alvo))
        SDL_UnlockSurface(alvo);

    novo = true;
    tempo_us += agora_us() - t0;
}

bool video_quadro_novo(void)
{
    bool n = novo;
    novo = false;
    return n;
}

long long video_tempo_us(void)
{
    long long t = tempo_us;
    tempo_us = 0;
    return t;
}
