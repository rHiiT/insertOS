// Remapeamento dos controles por sistema (Ajustes > Controles, uma pagina por
// sistema). Edita o <core>.btn que o insertMotor le (docs/motor/controles.md):
// "<botao do Miyoo> = <botao do console>" ou "none". No RetroArch o arquivo
// nao vale (o .rmp dele nao tem apelidos), entao a tela avisa quando o
// sistema ainda abre no RetroArch.
#ifndef INSERT_REMAPEAR_H
#define INSERT_REMAPEAR_H

#include <stdbool.h>

#include <SDL/SDL.h>

#include "biblioteca.h"
#include "interface.h"

// Carrega o mapa do sistema (o .btn do cartao ou, sem ele, o padrao).
void remapear_abrir(sistema_t s);
// Cima/baixo escolhem o botao, esquerda/direita mudam o destino, X volta ao
// padrao. Cada mudanca grava o .btn na hora. true se a tecla foi tratada.
bool remapear_tecla(SDLKey k);
void remapear_desenhar(sistema_t s);

// O sistema abre no insertMotor (core em config/motor_cores.conf)? So ai o
// mapa vale.
bool remapear_motor_ativo(sistema_t s);
// Linhas "botao do Miyoo -> botao do console" do mapa atual, para a tela que
// aparece antes do jogo. false: usar o mapa fixo do RetroArch.
bool remapear_linhas(sistema_t s, atalho_t *saida, int max, int *n);

#endif
