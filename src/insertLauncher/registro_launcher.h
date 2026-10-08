// Registro de uso no launcher (docs/registro.md): a biblioteca comum mais o
// que so o launcher precisa. Tudo e evento (botao, tela que muda, jogo que
// entra), nunca por quadro.
#ifndef INSERT_REGISTRO_LAUNCHER_H
#define INSERT_REGISTRO_LAUNCHER_H

#include "registro/registro.h"

#define REG_LAUNCHER "launcher"

// Tela aberta agora. So grava quando muda ("tela_aberta", com a anterior e
// quanto tempo ela ficou aberta); chamar de novo com a mesma nao custa nada.
void reg_tela(const char *tela);

// Imagem que nao abriu (PNG estragado, formato que o SDL_image do aparelho
// nao le). Grava uma vez por arquivo seguido: o cache do carrossel pede a
// mesma capa de novo a cada volta.
void reg_imagem_falhou(const char *arquivo, const char *motivo);

#endif
