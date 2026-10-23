// Tela do insertMotor: onde o quadro do jogo vira imagem.
//
// No aparelho o quadro fica numa superficie de memoria fisica (MMA) e o
// MI_GFX, o acelerador 2D do SoC, copia para o framebuffer girando 180 graus
// (o painel e montado de cabeca para baixo) e ampliando ate o retangulo final.
// Escrever direto no framebuffer, como o motor fazia, saia de cabeca para baixo
// e gastava a CPU em ampliar. O fundo do launcher e pintado uma vez nas tres
// paginas do framebuffer; so o retangulo do jogo e redesenhado a cada quadro.
// No PC (sem MOTOR_MIYOO) o mesmo contrato roda sobre uma janela SDL.
#ifndef INSERT_MOTOR_TELA_H
#define INSERT_MOTOR_TELA_H

#include <SDL/SDL.h>
#include <stdbool.h>

#define TELA_L 640
#define TELA_A 480

// Depois de SDL_Init(SDL_INIT_VIDEO). `escala_janela` so vale no PC (janela
// ampliada); no aparelho a tela e sempre a do painel. Falso: nao abriu o video.
bool tela_iniciar(int escala_janela);

// Resumo ao ligar: o cartucho do boot ainda gira no framebuffer (boot_animado.h).
// Com `conservar` verdadeiro, tela_iniciar nao apaga a tela e tela_fundo so le o
// arquivo; o fundo sai em tela_pintar_fundo. Chamar antes de tela_iniciar.
void tela_conservar_tela(bool conservar);

// Pinta o fundo que tela_fundo deixou para depois (nada, se ja foi pintado).
// Chamar com o cartucho do boot parado e antes do primeiro tela_apresentar.
void tela_pintar_fundo(void);

// Pinta o fundo (arquivo insert_fundo.raw: 640x480, R G B por pixel) em toda a
// tela; sem arquivo, preto.
void tela_fundo(const char *arquivo);

// Liga o fundo borrado: nas faixas que o jogo nao ocupa, o proprio quadro
// ampliado, borrado e escurecido (borrado.c), no lugar do fundo do launcher.
// Chamar depois de tela_iniciar. Sem memoria para ele, fica o fundo do launcher.
void tela_fundo_borrado(bool ligado);

// Superficie 32 bits (0x00RRGGBB) onde o jogo e desenhado. A anterior deixa de valer.
SDL_Surface *tela_quadro(int largura, int altura);

// Mostra `quadro` no retangulo `destino` da tela, ampliando se for maior ou menor.
void tela_apresentar(SDL_Surface *quadro, const SDL_Rect *destino);

// INSERT_CAPTURA: salva o que esta na tela (so no PC).
bool tela_capturar(const char *arquivo);

void tela_sair(void);

#endif // INSERT_MOTOR_TELA_H
