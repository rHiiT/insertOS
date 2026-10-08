// Capas do SteamGridDB buscadas pelo proprio console, com o Wi-Fi de casa
// ligado em Ajustes. A chave da API e cadastrada pelo celular (Conectar
// celular, aba Ajustes) e fica no cartao. Fluxo e textos: docs/ux/imagem-do-jogo.md.
//
// A tela e uma camada por cima das Opcoes do jogo ou dos Ajustes: enquanto
// sgdb_aberto(), o laco principal manda as teclas para sgdb_tecla e desenha
// com sgdb_atualizar + sgdb_desenhar. A rede nao trava a tela: o curl roda
// em outro processo e um timer acorda o laco para ler a resposta.
#ifndef ORANGE_SGDB_H
#define ORANGE_SGDB_H

#include <stdbool.h>

#include <SDL/SDL.h>

// Opcoes do jogo > Buscar capa: busca pelo nome, lista os jogos se o nome
// for ambiguo e mostra as capas sobre o cartucho; A aplica.
void sgdb_abrir_jogo(int idx, const char *arq_capas);

// Ajustes > Buscar capas: a primeira capa do melhor resultado para cada jogo
// sem capa (pula PICO-8, jogos com imagem e capa escolhida a mao). B para.
void sgdb_abrir_lote(void);

bool sgdb_aberto(void);
void sgdb_atualizar(void); // le o curl e avanca o fluxo; a cada quadro
void sgdb_desenhar(void);
void sgdb_tecla(SDLKey k);

// Devolve true uma vez depois que a tela aplicou uma capa e fechou: as
// Opcoes refazem a previa do cartucho.
bool sgdb_trocou_capa(void);

// Fecha a tela e mata o curl em andamento (tambem ao desligar).
void sgdb_fechar(void);

#endif
