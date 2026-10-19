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

// Navegacao (carrossel, troca de sistema, inserir, ejetar): uma animacao ou
// uma sequencia dela (tecla segurada) vira um unico evento "navegacao" com o
// que ela custou. Nada e gravado por quadro: aqui so se soma.
// tipo: texto fixo de quem chama; t_anim: quando a animacao comecou (a tecla);
// t_quadro: quando o quadro comecou; render_ms: quanto o quadro levou para
// desenhar. Todos os tempos na mesma base (SDL_GetTicks).
void reg_nav_quadro(const char *tipo, unsigned t_anim, unsigned t_quadro, unsigned render_ms);
// Leitura de capa que nao estava no cache (decodificar e compor o cartucho)
void reg_nav_cache(unsigned ms);
// A animacao acabou: grava o evento (nao faz nada se nao havia sequencia)
void reg_nav_fim(void);

#endif
