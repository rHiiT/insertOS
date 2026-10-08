// Nota e horas jogadas do jogo nas Opcoes (Y). A nota e escrita pelo
// celular (Conectar celular, painel do jogo) e aqui so se le: senhas, dicas,
// onde a pessoa parou. As horas vem do playActivity (atividade.h).
#ifndef INSERT_JOGO_INFO_H
#define INSERT_JOGO_INFO_H

#include <stdbool.h>

#include <SDL/SDL.h>

#include "biblioteca.h"

// Ao abrir as Opcoes: le as horas jogadas e se o jogo tem nota.
void info_carregar(const jogo_t *j);
bool info_tem_nota(void);

// "12 h · jogado há 3 dias" em cor secundaria a partir de (x, cy), em uma
// linha ou, se nao couber em `w`, duas. Nada se o jogo nunca foi jogado.
void info_desenhar_atividade(int x, int cy, int w);

// Tela da nota, por cima das Opcoes: texto quebrado em linhas, ↑/↓ rolam
// (L1/R1 uma tela inteira), B volta.
bool nota_abrir(void);
bool nota_aberta(void);
void nota_tecla(SDLKey k);
void nota_desenhar(void);
void nota_fechar(void);

#endif
