// Registro de uso no launcher (registro_launcher.h).
#include "registro_launcher.h"

#include <stdio.h>
#include <string.h>

static const char *tela_atual; // sempre um texto fixo de quem chama
static long long tela_desde;

void reg_tela(const char *tela)
{
    // Chamada a cada quadro desenhado: o caso comum (mesma tela) e so comparar ponteiros
    if (tela == tela_atual || (tela_atual && strcmp(tela, tela_atual) == 0))
        return;
    long long agora = registro_inicio();
    if (tela_atual) // a primeira (biblioteca ao abrir) ja esta no launcher_aberto
        registro_resultado(REG_LAUNCHER, "tela_aberta", NULL, agora - tela_desde, "tela=%s anterior=%s", tela,
                           tela_atual);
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
} nav;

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
    registro_escrever(REG_LAUNCHER, "navegacao", "ok", dur, &d);
    memset(&nav, 0, sizeof(nav));
}

void reg_nav_quadro(const char *tipo, unsigned t_anim, unsigned t_quadro, unsigned render_ms)
{
    if (nav.tipo && strcmp(nav.tipo, tipo) != 0)
        reg_nav_fim(); // outra animacao tomou o lugar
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
    else if (t_quadro - nav.ultimo_quadro > nav.pior_intervalo) {
        nav.pior_intervalo = t_quadro - nav.ultimo_quadro;
    }
    nav.ultimo_quadro = t_quadro;
    nav.fim = t_quadro + render_ms;
    nav.quadros++;
    nav.soma_render += render_ms;
    if (render_ms > nav.pior_render)
        nav.pior_render = render_ms;
}
