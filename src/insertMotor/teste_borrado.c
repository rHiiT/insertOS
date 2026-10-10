// Teste do fundo borrado (borrado.c), sem aparelho nem SDL.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "borrado.h"

static int falhas;
#define CONFERE(cond, msg)                                                                                             \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FALHOU: %s (linha %d)\n", msg, __LINE__);                                                          \
            falhas++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static uint32_t saida[640 * 480];

int main(void)
{
    // Quadro de cor lisa (200, 100, 50): a faixa sai com a mesma cor a ~55%
    enum { W = 480, H = 320 };
    static uint32_t q[W * H];
    for (int i = 0; i < W * H; i++)
        q[i] = 200u << 16 | 100u << 8 | 50u;
    memset(saida, 0xAB, sizeof(saida));
    borrado_rect_t jogo = {0, 80, 640, 320}; // GBA em tela cheia, como o motor calcula
    borrado_gerar(q, W, H, W, saida, 640, jogo);
    uint32_t topo = saida[10 * 640 + 320], base = saida[470 * 640 + 5];
    CONFERE(((topo >> 16) & 255) >= 108 && ((topo >> 16) & 255) <= 112, "vermelho da faixa de cima ~110");
    CONFERE(((topo >> 8) & 255) >= 53 && ((topo >> 8) & 255) <= 57, "verde da faixa de cima ~55");
    CONFERE(topo == base, "faixas de cima e de baixo iguais num quadro liso");
    CONFERE(saida[200 * 640 + 300] == 0xABABABABu, "area do jogo fica sem pintar");
    CONFERE(saida[79 * 640 + 639] != 0xABABABABu && saida[400 * 640] != 0xABABABABu, "faixas pintadas ate a borda");

    // Metade esquerda vermelha, direita azul: o borrao deve ter as duas cores e uma
    // transicao no meio (nada de linha dura)
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            q[y * W + x] = x < W / 2 ? 0xFF0000u : 0x0000FFu;
    borrado_gerar(q, W, H, W, saida, 640, jogo);
    uint32_t e = saida[10 * 640 + 20], d = saida[10 * 640 + 620], m = saida[10 * 640 + 320];
    CONFERE((e >> 16) > 100 && (e & 255) < 20, "esquerda vermelha");
    CONFERE((d & 255) > 100 && (d >> 16) < 20, "direita azul");
    CONFERE((m >> 16) > 20 && (m & 255) > 20, "meio mistura as duas cores (borrado)");

    // Faixas laterais (GB: 533x480 em 53 px de cada lado) e quadrado (PICO-8)
    static uint32_t gb[160 * 144];
    for (int i = 0; i < 160 * 144; i++)
        gb[i] = 0x808080u;
    memset(saida, 0xAB, sizeof(saida));
    borrado_rect_t gbr = {53, 0, 533, 480};
    borrado_gerar(gb, 160, 144, 160, saida, 640, gbr);
    CONFERE(saida[240 * 640 + 10] != 0xABABABABu && saida[240 * 640 + 630] != 0xABABABABu, "GB: laterais pintadas");
    CONFERE(saida[240 * 640 + 300] == 0xABABABABu, "GB: centro intacto");

    // Custo do pior caso (pixel perfect do GBA: 480x320 no centro)
    borrado_rect_t pp = {80, 80, 480, 320};
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < 100; i++)
        borrado_gerar(q, W, H, W, saida, 640, pp);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("pior caso (pixel perfect): %.3f ms por fundo no PC\n",
           ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / 100);

    printf(falhas ? "%d falha(s)\n" : "borrado: ok\n", falhas);
    return falhas != 0;
}
