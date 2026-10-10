// Quadro do core -> tela 640x480 em escala inteira, centralizado, sem filtro
// (vizinho mais proximo). GB/GBC 160x144 em 3x, GBA 240x160 em 2x,
// PICO-8 128x128 em 3x. As bordas ficam pretas (o desfoque e o marco 4).
#ifndef INSERT_MOTOR_VIDEO_H
#define INSERT_MOTOR_VIDEO_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL/SDL.h>

#include "libretro.h"

#define TELA_L 640
#define TELA_A 480

// `alvo` e a superficie 640x480 de 32 bits onde o jogo e desenhado.
void video_iniciar(SDL_Surface *alvo);

// `cheia`: a imagem cresce ate encostar num lado da tela, com filtro bilinear
// (Ajustes > Imagem do jogo > Tela cheia). Falso: escala inteira, sem filtro.
void video_modo(bool cheia);

// Pinta a tela toda com o fundo (ou preto), sem jogo.
void video_limpar(void);

// Fundo das bordas: `arquivo` e o insert_fundo.raw do launcher (640x480, tres
// bytes R, G, B por pixel). Sem arquivo, as bordas ficam pretas.
void video_fundo(const char *arquivo);

// Callback retro_video_refresh_t. dados == NULL: o core repetiu o quadro.
void video_refresh(const void *dados, unsigned largura, unsigned altura, size_t pitch);

// true (uma vez) se o ultimo retro_run entregou um quadro novo.
bool video_quadro_novo(void);

// Tempo gasto convertendo e ampliando quadros desde a ultima chamada (us).
long long video_tempo_us(void);

#endif // INSERT_MOTOR_VIDEO_H
