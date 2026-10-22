// Registro de uso no launcher (registro_launcher.h).
#include "registro_launcher.h"

#include <SDL/SDL.h>
#include <stdio.h>
#include <string.h>

static const char *tela_atual; // sempre um texto fixo de quem chama
static long long tela_desde;
static unsigned laco_t;                        // origem do laco atual (reg_laco)
static const char *pronta_tela, *pronta_antes; // tela que mudou e ainda nao foi apresentada
static unsigned pronta_t;

void reg_laco(unsigned t)
{
    laco_t = t;
}

void reg_apresentada(void)
{
    if (!pronta_tela)
        return;
    registro_resultado(REG_LAUNCHER, "tela_pronta", NULL, (long long)SDL_GetTicks() - pronta_t, "tela=%s anterior=%s",
                       pronta_tela, pronta_antes);
    pronta_tela = NULL;
}

void reg_tela(const char *tela)
{
    // Chamada a cada quadro desenhado: o caso comum (mesma tela) e so comparar ponteiros
    if (tela == tela_atual || (tela_atual && strcmp(tela, tela_atual) == 0))
        return;
    long long agora = registro_inicio();
    if (tela_atual) { // a primeira (biblioteca ao abrir) ja esta no launcher_aberto
        pronta_tela = tela;
        pronta_antes = tela_atual;
        pronta_t = laco_t;
        registro_resultado(REG_LAUNCHER, "tela_aberta", NULL, agora - tela_desde, "tela=%s anterior=%s", tela,
                           tela_atual);
    }
    tela_atual = tela;
    tela_desde = agora;
}

void reg_imagem_falhou(const char *arquivo, const char *motivo)
{
    static char ultima[512];
    if (strcmp(arquivo, ultima) == 0)
        return;
    snprintf(ultima, sizeof(ultima), "%s", arquivo);
    registro_resultado(REG_LAUNCHER, "erro_imagem", "falha", REGISTRO_SEM_MS, "arquivo=%s motivo=%s", arquivo,
                       motivo && *motivo ? motivo : "desconhecido");
}

// ------------------------------------------------------------- navegacao

static struct {
    const char *tipo; // NULL: sem sequencia aberta
    unsigned quadros, soma_render, pior_render;
    unsigned resposta;       // da tecla ao 1o quadro
    unsigned ultimo_quadro;  // inicio do quadro anterior
    unsigned fim;            // fim do ultimo quadro
    unsigned t_anim;         // inicio da sequencia
    unsigned pior_intervalo; // maior espaco entre inicios de quadros seguidos
    unsigned cache_faltas, cache_soma, cache_pior;
    unsigned pior_eventos, pior_desenho, pior_apresentar, pior_texto;
    unsigned lentos;          // quadros que chegaram mais de NAV_LENTO_MS depois do anterior
    unsigned prev_render;     // o que o quadro anterior gastou para desenhar (explica o intervalo)
    unsigned lentos_gravados; // quadro_lento ja gravados nesta sequencia
} nav;

#define NAV_LENTO_MS 50         // intervalo que conta como quadro lento (o ritmo e 16 ms)
#define NAV_LENTO_DETALHE_MS 80 // intervalo que grava o evento quadro_lento
#define NAV_LENTO_MAX 3         // quadro_lento por sequencia

// Falta de cache antes do 1o quadro da sequencia (a tecla ja carregou o vizinho)
static unsigned cache_pendente_faltas, cache_pendente_soma, cache_pendente_pior;

void reg_nav_cache(unsigned ms)
{
    if (nav.tipo) {
        nav.cache_faltas++;
        nav.cache_soma += ms;
        if (ms > nav.cache_pior)
            nav.cache_pior = ms;
    }
    else {
        cache_pendente_faltas++;
        cache_pendente_soma += ms;
        if (ms > cache_pendente_pior)
            cache_pendente_pior = ms;
    }
}

void reg_nav_fim(void)
{
    if (!nav.tipo) {
        cache_pendente_faltas = cache_pendente_soma = cache_pendente_pior = 0; // leitura fora de animacao (abrir)
        return;
    }
    unsigned dur = nav.fim - nav.t_anim;
    registro_dados_t d;
    registro_dados_iniciar(&d);
    registro_dados_texto(&d, "tipo", nav.tipo);
    registro_dados_int(&d, "quadros", nav.quadros);
    registro_dados_int(&d, "resposta_ms", nav.resposta);
    registro_dados_real(&d, "render_medio_ms", (double)nav.soma_render / nav.quadros);
    registro_dados_int(&d, "render_pior_ms", nav.pior_render);
    registro_dados_int(&d, "intervalo_pior_ms", nav.pior_intervalo);
    registro_dados_int(&d, "cache_faltas", nav.cache_faltas);
    registro_dados_int(&d, "cache_ms", nav.cache_soma);
    registro_dados_int(&d, "cache_pior_ms", nav.cache_pior);
    registro_dados_int(&d, "lentos", nav.lentos);
    registro_dados_int(&d, "eventos_pior_ms", nav.pior_eventos);
    registro_dados_int(&d, "desenho_pior_ms", nav.pior_desenho);
    registro_dados_int(&d, "apresentar_pior_ms", nav.pior_apresentar);
    registro_dados_int(&d, "texto_pior_ms", nav.pior_texto);
    registro_escrever(REG_LAUNCHER, "navegacao", "ok", dur, &d);
    memset(&nav, 0, sizeof(nav));
}

void reg_nav_quadro(const char *tipo, unsigned t_anim, unsigned t_quadro, unsigned render_ms, const nav_fases_t *f)
{
    if (nav.tipo && strcmp(nav.tipo, tipo) != 0)
        reg_nav_fim(); // outra animacao tomou o lugar
    unsigned intervalo = 0;
    if (!nav.tipo) {
        nav.tipo = tipo;
        nav.t_anim = t_anim;
        nav.resposta = t_quadro - t_anim;
        nav.ultimo_quadro = t_quadro;
        nav.cache_faltas = cache_pendente_faltas;
        nav.cache_soma = cache_pendente_soma;
        nav.cache_pior = cache_pendente_pior;
        cache_pendente_faltas = cache_pendente_soma = cache_pendente_pior = 0;
    }
    else {
        intervalo = t_quadro - nav.ultimo_quadro;
        if (intervalo > nav.pior_intervalo)
            nav.pior_intervalo = intervalo;
        if (intervalo > NAV_LENTO_MS)
            nav.lentos++;
    }
    if (f) {
        if (f->eventos > nav.pior_eventos)
            nav.pior_eventos = f->eventos;
        if (f->desenho > nav.pior_desenho)
            nav.pior_desenho = f->desenho;
        if (f->apresentar > nav.pior_apresentar)
            nav.pior_apresentar = f->apresentar;
        if (f->texto > nav.pior_texto)
            nav.pior_texto = f->texto;
        // O intervalo ate este quadro = render do anterior + espera entre os dois + o que rodou antes de
        // desenhar este. "resto" e o que nenhuma fase explica (deve ser ~0).
        if (intervalo > NAV_LENTO_DETALHE_MS && nav.lentos_gravados < NAV_LENTO_MAX) {
            nav.lentos_gravados++;
            int resto = (int)intervalo - (int)(nav.prev_render + f->espera + f->eventos);
            registro_evento(REG_LAUNCHER, "quadro_lento",
                            "tipo=%s intervalo_ms=%u eventos_ms=%u render_anterior_ms=%u espera_ms=%u "
                            "desenho_ms=%u apresentar_ms=%u texto_ms=%u resto_ms=%d",
                            tipo, intervalo, f->eventos, nav.prev_render, f->espera, f->desenho, f->apresentar,
                            f->texto, resto);
        }
    }
    nav.prev_render = render_ms;
    nav.ultimo_quadro = t_quadro;
    nav.fim = t_quadro + render_ms;
    nav.quadros++;
    nav.soma_render += render_ms;
    if (render_ms > nav.pior_render)
        nav.pior_render = render_ms;
}
