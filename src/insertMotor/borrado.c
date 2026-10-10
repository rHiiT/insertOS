#include "borrado.h"

#include <string.h>

#define TELA_L 640
#define TELA_A 480
#define ESCURO 140 // 140/256 ~ 55% do brilho: o jogo continua sendo o destaque

static uint8_t mini[3][BORRADO_A][BORRADO_L];
static uint8_t tmp[3][BORRADO_A][BORRADO_L];

// Posicao de cada coluna da tela na miniatura: indice da esquerda e peso (0..255)
// do vizinho da direita. Igual em toda chamada, feita uma vez.
static int pronto;
static int col0[TELA_L], col_peso[TELA_L];
static int lin0[TELA_A], lin_peso[TELA_A];

static void posicao(int p, int n, int *i0, int *peso)
{
    // centro do pixel da tela em coordenadas da miniatura, em 1/256
    long u = ((long)(2 * p + 1) * n * 256) / (2 * (n == BORRADO_L ? TELA_L : TELA_A)) - 128;
    if (u < 0)
        u = 0;
    long max = (long)(n - 1) * 256;
    if (u > max)
        u = max;
    *i0 = (int)(u >> 8);
    *peso = (int)(u & 255);
    if (*i0 >= n - 1) {
        *i0 = n - 2;
        *peso = 255;
    }
}

static void preparar(void)
{
    for (int x = 0; x < TELA_L; x++)
        posicao(x, BORRADO_L, &col0[x], &col_peso[x]);
    for (int y = 0; y < TELA_A; y++)
        posicao(y, BORRADO_A, &lin0[y], &lin_peso[y]);
    pronto = 1;
}

// Miniatura: o quadro e esticado ate cobrir a tela (corta o que sobra) e cada
// ponto da miniatura e a media de 3x3 amostras do trecho que ele cobre.
static void reduzir(const uint32_t *q, int w, int h, int pitch)
{
    // escala "cobrir": (largura da tela / w) ou (altura / h), a maior
    long cobre_x = (long)w * TELA_A >= (long)h * TELA_L; // quadro mais largo que a tela: sobra nas laterais
    long sw = cobre_x ? ((long)h * TELA_L) / TELA_A : w; // largura visivel do quadro
    long sh = cobre_x ? h : ((long)w * TELA_A) / TELA_L;
    long x0 = (w - sw) / 2, y0 = (h - sh) / 2;
    for (int my = 0; my < BORRADO_A; my++) {
        for (int mx = 0; mx < BORRADO_L; mx++) {
            unsigned r = 0, g = 0, b = 0;
            for (int j = 0; j < 3; j++) {
                long sy = y0 + (sh * (my * 3 + j) + sh / 2) / (BORRADO_A * 3);
                if (sy >= h)
                    sy = h - 1;
                for (int i = 0; i < 3; i++) {
                    long sx = x0 + (sw * (mx * 3 + i) + sw / 2) / (BORRADO_L * 3);
                    if (sx >= w)
                        sx = w - 1;
                    uint32_t c = q[sy * pitch + sx];
                    r += (c >> 16) & 255;
                    g += (c >> 8) & 255;
                    b += c & 255;
                }
            }
            mini[0][my][mx] = (uint8_t)(r / 9);
            mini[1][my][mx] = (uint8_t)(g / 9);
            mini[2][my][mx] = (uint8_t)(b / 9);
        }
    }
}

// Borrao: duas passadas de media 3x3 separavel (horizontal e vertical), com a
// borda repetida, e depois o escurecimento.
static void borrar(void)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int c = 0; c < 3; c++) {
            for (int y = 0; y < BORRADO_A; y++)
                for (int x = 0; x < BORRADO_L; x++) {
                    int a = mini[c][y][x > 0 ? x - 1 : 0], b = mini[c][y][x], d = mini[c][y][x < BORRADO_L - 1 ? x + 1 : x];
                    tmp[c][y][x] = (uint8_t)((a + b + b + d + 2) / 4);
                }
            for (int y = 0; y < BORRADO_A; y++)
                for (int x = 0; x < BORRADO_L; x++) {
                    int a = tmp[c][y > 0 ? y - 1 : 0][x], b = tmp[c][y][x], d = tmp[c][y < BORRADO_A - 1 ? y + 1 : y][x];
                    mini[c][y][x] = (uint8_t)((a + b + b + d + 2) / 4);
                }
        }
    }
    for (int c = 0; c < 3; c++)
        for (int y = 0; y < BORRADO_A; y++)
            for (int x = 0; x < BORRADO_L; x++)
                mini[c][y][x] = (uint8_t)((mini[c][y][x] * ESCURO) >> 8);
}

void borrado_gerar(const uint32_t *quadro, int largura, int altura, int pitch_px, uint32_t *saida, int saida_pitch_px,
                   borrado_rect_t jogo)
{
    if (!quadro || largura < 1 || altura < 1)
        return;
    if (!pronto)
        preparar();
    reduzir(quadro, largura, altura, pitch_px);
    borrar();

    // Ampliacao linear: primeiro na vertical (uma linha de 80 pontos por linha da
    // tela), depois na horizontal so nos pixels fora do jogo.
    int linha[3][BORRADO_L];
    for (int y = 0; y < TELA_A; y++) {
        int dentro_y = y >= jogo.y && y < jogo.y + jogo.h;
        if (dentro_y && jogo.x <= 0 && jogo.x + jogo.w >= TELA_L)
            continue; // a linha toda e do jogo
        int y0 = lin0[y], fy = lin_peso[y];
        for (int c = 0; c < 3; c++)
            for (int x = 0; x < BORRADO_L; x++)
                linha[c][x] = (mini[c][y0][x] * (256 - fy) + mini[c][y0 + 1][x] * fy) >> 8;
        uint32_t *dst = saida + (long)y * saida_pitch_px;
        for (int x = 0; x < TELA_L; x++) {
            if (dentro_y && x >= jogo.x && x < jogo.x + jogo.w) {
                x = jogo.x + jogo.w - 1; // salta o trecho do jogo
                continue;
            }
            int x0 = col0[x], fx = col_peso[x];
            uint32_t r = (uint32_t)((linha[0][x0] * (256 - fx) + linha[0][x0 + 1] * fx) >> 8);
            uint32_t g = (uint32_t)((linha[1][x0] * (256 - fx) + linha[1][x0 + 1] * fx) >> 8);
            uint32_t b = (uint32_t)((linha[2][x0] * (256 - fx) + linha[2][x0 + 1] * fx) >> 8);
            dst[x] = r << 16 | g << 8 | b;
        }
    }
}
