// Tela de atalhos do MENU segurado. Ver atalhos.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "atalhos.h"
#include "interface.h"

static bool menu = false, combo = false;
static Uint32 menu_t0;
static SDL_TimerID temporizador;

// Acorda o launcher (que dorme em SDL_WaitEvent) quando o tempo de segurar acaba.
static Uint32 tempo_esgotado(Uint32 intervalo, void *param)
{
    (void)intervalo;
    (void)param;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
    return 0; // uma vez so
}

void atalhos_menu(bool apertado)
{
    if (apertado == menu)
        return; // repeticao do MENU segurado
    menu = apertado;
    combo = false;
    if (temporizador) {
        SDL_RemoveTimer(temporizador);
        temporizador = NULL;
    }
    if (apertado) {
        menu_t0 = SDL_GetTicks();
        temporizador = SDL_AddTimer(ATALHOS_SEGURAR, tempo_esgotado, NULL);
    }
}

void atalhos_combo(void) { combo = true; }

bool atalhos_abertos(void) { return menu && !combo && SDL_GetTicks() - menu_t0 >= ATALHOS_SEGURAR; }

static void rodape(void)
{
    item_t dica[] = {{IT_TEXTO, "Solte o MENU para fechar", 0, COR_TEXTO_SECUNDARIO}};
    chip(320, BASE_CY, ANCORA_CENTRO, 0, dica, 1);
}

void atalhos_desenhar(void)
{
    desenhar_fundo();
    desenhar_topo("Atalhos", NULL);
    desenhar_tabela_atalhos(false);
    rodape();
}

// FNV-1a dos pixels: muda com o tema, o texto ou o desenho.
static Uint32 hash_tela(void)
{
    Uint32 h = 2166136261u;
    SDL_LockSurface(screen);
    for (int y = 0; y < screen->h; y++) {
        const Uint8 *p = (const Uint8 *)screen->pixels + y * screen->pitch;
        for (int i = 0; i < screen->w * 4; i++)
            h = (h ^ p[i]) * 16777619u;
    }
    SDL_UnlockSurface(screen);
    return h;
}

void atalhos_gerar_jogo(const char *arq_estado)
{
    if (!arq_estado)
        return;
    // Sem relogio nem bateria no topo: a imagem e mostrada horas depois
    desenhar_fundo();
    item_t titulo[] = {{IT_TEXTO, "Atalhos", 0, 0}};
    chip(320, TOPO_CY, ANCORA_CENTRO, 0, titulo, 1);
    desenhar_tabela_atalhos(true);
    rodape();

    char png[MAX_CAMINHO + 16], marca[MAX_CAMINHO + 16], atual[16] = "", novo[16];
    snprintf(png, sizeof(png), "%s.atalhos.png", arq_estado);
    snprintf(marca, sizeof(marca), "%s.atalhos", arq_estado);
    snprintf(novo, sizeof(novo), "%08x", (unsigned)hash_tela());
    ler_arquivo(marca, atual, sizeof(atual));
    FILE *f = fopen(png, "rb");
    if (f)
        fclose(f);
    if (f && strcmp(atual, novo) == 0)
        return; // o cartao ja tem esta imagem

    Uint8 *rgba = malloc(640 * 480 * 4);
    if (!rgba)
        return;
    SDL_LockSurface(screen);
    for (int y = 0; y < 480; y++) {
        const Uint32 *linha = (const Uint32 *)((const Uint8 *)screen->pixels + y * screen->pitch);
        for (int x = 0; x < 640; x++) {
            Uint8 *px = rgba + (y * 640 + x) * 4;
            SDL_GetRGB(linha[x], screen->format, &px[0], &px[1], &px[2]);
            px[3] = 255;
        }
    }
    SDL_UnlockSurface(screen);
    bool ok = salvar_png(png, rgba, 640, 480);
    free(rgba);
    f = ok ? fopen(marca, "w") : NULL;
    if (f) {
        fputs(novo, f);
        fclose(f);
    }
}
