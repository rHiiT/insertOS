// Menu rapido (docs/ux/menu-rapido.md), como o botao "..." do Steam Deck:
// MENU + A abre um painel a direita, por cima da tela atual, com o que se
// muda no meio do jogo sem sair dele: desempenho (perfil geral ou so deste
// jogo), brilho, volume, bordas do jogo e Wi-Fi, e a bateria no topo.
// Cima/baixo escolhe, esquerda/direita ajusta, B ou MENU + A fecham.
//
// Na biblioteca o launcher desenha o painel sobre a tela dele. No jogo o
// keymon pausa o RetroArch e roda `insertLauncher --menu-rapido`
// (modo_menu_rapido em insertLauncher.c), que desenha o mesmo painel sobre
// a imagem do jogo, direto no framebuffer (fb.h).
#ifndef INSERT_MENU_RAPIDO_H
#define INSERT_MENU_RAPIDO_H

#include <stdbool.h>

#include <SDL/SDL.h>

typedef enum { MR_SEGUE,
               MR_FECHOU,
               MR_RETROARCH } mr_resultado_t; // RETROARCH: abrir os ajustes do RetroArch (so na biblioteca)

// `arq_estado`: estado do launcher (tema e bordas) e, ao lado dele,
// "<estado>.desempenho" com os perfis. `no_jogo`: aberto por cima de um
// jogo; `rom` e o jogo (NULL ou "" sem jogo, como nos ajustes do RetroArch).
// Abre com o MENU segurado (quem abre e o MENU + A).
void menu_rapido_abrir(const char *arq_estado, bool no_jogo, const char *rom);
bool menu_rapido_aberto(void);

// MENU apertado (true) ou solto: com ele segurado, so o A conta (fecha).
void menu_rapido_menu(bool apertado);
mr_resultado_t menu_rapido_tecla(SDLKey k);
// VOL+ / VOL- no jogo (o keymon repassa): mexem no volume do painel.
void menu_rapido_volume(int passo);

// Escurece o que ja esta em `screen` e desenha o painel por cima.
void menu_rapido_desenhar(void);
void menu_rapido_fechar(void);

#endif
