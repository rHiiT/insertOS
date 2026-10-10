// Quadro do core -> superficie do jogo, com escala inteira e sem filtro
// (vizinho mais proximo): GB/GBC 160x144 em 3x, GBA 240x160 em 2x, PICO-8
// 128x128 em 3x. A tela (tela.c) mostra essa superficie no retangulo final:
// no modo pixel perfect ela cabe exata (480x432, 480x320, 384x384); na tela
// cheia o MI_GFX amplia o resultado ate encostar num lado de 640x480 (GB
// 533x480, GBA 640x427, PICO-8 480x480), como o RetroArch fazia (escala
// inteira por software e o resto pelo acelerador).
#ifndef INSERT_MOTOR_VIDEO_H
#define INSERT_MOTOR_VIDEO_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL/SDL.h>

#include "libretro.h"
#include "tela.h"

void video_iniciar(void);

// `cheia`: a imagem cresce ate encostar num lado da tela, mantendo a
// proporcao (Ajustes > Imagem do jogo > Tela cheia). Falso: escala inteira.
void video_modo(bool cheia);

// Callback retro_video_refresh_t. dados == NULL: o core repetiu o quadro.
void video_refresh(const void *dados, unsigned largura, unsigned altura, size_t pitch);

// true (uma vez) se o ultimo retro_run entregou um quadro novo.
bool video_quadro_novo(void);

// Manda o ultimo quadro para a tela (tela_apresentar).
void video_apresentar(void);

// Tempo gasto convertendo e ampliando quadros desde a ultima chamada (us).
long long video_tempo_us(void);

#endif // INSERT_MOTOR_VIDEO_H
