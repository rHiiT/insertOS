// Tela de atalhos do MENU segurado (docs/ux/atalhos.md), como o botao Steam
// segurado no Steam Deck: MENU sozinho por ATALHOS_SEGURAR ms mostra todos os
// atalhos; soltar fecha. Outro botao com o MENU vale o combo (brilho,
// screenshot, RetroArch) e a tela nao abre, ou fecha se ja estava aberta.
//
// Na biblioteca, o launcher desenha a tela. No jogo quem desenha e o keymon
// (src/keymon/atalhos_jogo.h), com a imagem que o launcher grava ao inserir
// o cartucho (atalhos_gerar_jogo): um desenho so para os dois lugares.
#ifndef INSERT_ATALHOS_H
#define INSERT_ATALHOS_H

#include <stdbool.h>

// MENU apertado (true) ou solto (false). Repeticoes do MENU segurado nao reiniciam o tempo.
void atalhos_menu(bool apertado);

// Outro botao apertado com o MENU: e combo, a tela fecha e nao abre mais ate soltar.
void atalhos_combo(void);

// A tela esta aberta: o MENU segue sozinho e ja passou o tempo de segurar.
bool atalhos_abertos(void);

void atalhos_desenhar(void);

// Grava "<estado>.atalhos.png", a tela de atalhos do jogo no tema atual, que o
// keymon le de /mnt/SDCARD/.tmp_update/config/insertLauncher.state.atalhos.png.
// Fica no cartao para valer tambem quando o jogo volta sozinho ao religar; so
// e regravada quando o desenho muda (hash em "<estado>.atalhos").
void atalhos_gerar_jogo(const char *arq_estado);

#endif
