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

// Tempo de resposta de cada tela ("tela_pronta"): da tecla (ou do inicio do laco, se a
// tela mudou sem tecla, como as que fecham sozinhas) ate o primeiro quadro da tela nova
// na tela. reg_laco(t) marca essa origem (SDL_GetTicks): chamar no topo do laco e de novo
// quando um evento chegar. reg_apresentada() vai logo depois de apresentar() o quadro.
void reg_laco(unsigned t);
void reg_apresentada(void);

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
// fases: onde o quadro gastou o tempo (ver nav_fases_t); NULL se nao medidas.
typedef struct {
    unsigned eventos;    // do topo do laco ao inicio do quadro: teclas, registro e tudo que roda antes de desenhar
    unsigned desenho;    // do inicio do quadro ate a copia para a tela (inclui o texto)
    unsigned apresentar; // copia para a tela e flip
    unsigned texto;      // dentro do desenho: soma de renderizar e colar os textos
    unsigned espera;     // SDL_Delay entre o quadro anterior e este (o ritmo de ~60 q/s)
} nav_fases_t;
void reg_nav_quadro(const char *tipo, unsigned t_anim, unsigned t_quadro, unsigned render_ms, const nav_fases_t *f);
// Leitura de capa que nao estava no cache (decodificar e compor o cartucho)
void reg_nav_cache(unsigned ms);
// A animacao acabou: grava o evento (nao faz nada se nao havia sequencia)
void reg_nav_fim(void);

#endif
