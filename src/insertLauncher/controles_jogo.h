// Mapa dos controles de cada sistema: qual botao do Miyoo vira qual botao do
// console original (docs/ux/atalhos.md#mapa-dos-controles-por-sistema).
// Aparece ao inserir o cartucho, antes do jogo abrir, e em Ajustes > Controles.
#ifndef INSERT_CONTROLES_JOGO_H
#define INSERT_CONTROLES_JOGO_H

#include <stdbool.h>

#include <SDL/SDL.h>

#include "biblioteca.h"

typedef enum { CJ_NADA,
               CJ_JOGAR,
               CJ_VOLTAR } cj_resposta_t;

// Tela antes do jogo. `contar` falso: sem contagem, so A ou B fecham (capturas
// de teste com INSERT_CAPTURA, que nao podem depender do relogio).
void controles_jogo_abrir(sistema_t s, bool contar);
bool controles_jogo_aberto(void);
// A contagem precisa de quadros: enquanto ela anda, o launcher nao dorme.
bool controles_jogo_contando(void);
// A joga, B volta a biblioteca, qualquer outro botao para a contagem (para ler
// com calma). A tela fecha sozinha em CJ_JOGAR e CJ_VOLTAR.
cj_resposta_t controles_jogo_tecla(SDLKey k);
// O tempo acabou: fecha a tela e devolve true uma vez (hora de jogar).
bool controles_jogo_esgotou(void);
void controles_jogo_desenhar(void);

// So o corpo (as duas colunas do mapa), para Ajustes > Controles.
void desenhar_mapa_controles(sistema_t s);
// Nome do sistema por extenso ("Game Boy Advance").
const char *nome_do_sistema(sistema_t s);

#endif
