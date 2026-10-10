// Capturas de tela do jogo (MENU + R1): conta nas Opcoes e mostra uma por vez,
// em tela cheia, com apagar. Ver docs/ux/capturas.md.
#ifndef INSERT_CAPTURAS_H
#define INSERT_CAPTURAS_H

#include <stdbool.h>

#include <SDL/SDL.h>

#include "biblioteca.h"

// Ao abrir as Opcoes: lista as capturas do jogo (<Screenshots>/<arquivo da
// ROM sem extensao>_NNN.png; pasta trocada por INSERT_CAPTURAS). Pasta
// ausente = nenhuma.
void capturas_carregar(const jogo_t *j);
int capturas_total(void);

// Visualizador, por cima das Opcoes: abre na mais recente. <-/-> e L1/R1
// trocam (param nas pontas), A esconde ou mostra o HUD, X apaga (com
// confirmacao), B volta. Apagada a ultima, fecha sozinho.
bool capturas_abrir(void);
bool capturas_aberta(void);
void capturas_tecla(SDLKey k);
void capturas_desenhar(void);
void capturas_fechar(void);

#endif
