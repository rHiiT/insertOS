// Suporte ao simulador de mesa (tools/simulador): janela ampliada e controle
// USB/Bluetooth no PC. Tudo desligado por padrao; no aparelho nada muda.
//
//   INSERT_ESCALA=2            janela 1280x960 (ampliacao inteira, sem borrar)
//   INSERT_CONTROLE=1          le o primeiro controle e traduz para os botoes do Miyoo
//   INSERT_CONTROLE_MAPA=...   troca o mapa, ex.: "A=1,B=0,L1=4,R1=5,X=3,Y=2,START=7,MENU=8,SELECT=6"
//   INSERT_CONTROLE_DEBUG=1    imprime o numero de cada botao/eixo apertado
//
// Mapa padrao: controle estilo Xbox no Linux (driver xpad). A posicao fisica
// vale mais que a letra: o A do Miyoo fica a direita, como o B do Xbox.
#ifndef INSERT_SIMULADOR_H__
#define INSERT_SIMULADOR_H__

#include <stdlib.h>
#include <string.h>

#include <SDL/SDL.h>

#include "keymap.h"

#define SIM_ZONA_MORTA 16000
#define SIM_REPETE_ATRASO 300 // ms, igual ao SDL_EnableKeyRepeat do teclado
#define SIM_REPETE_INTERVALO 50

typedef enum { SB_A,
               SB_B,
               SB_L1,
               SB_R1,
               SB_X,
               SB_Y,
               SB_START,
               SB_MENU,
               SB_SELECT,
               NUM_SB } sim_botao_t;

static const char *SIM_NOMES[NUM_SB] = {"A", "B", "L1", "R1", "X", "Y", "START", "MENU", "SELECT"};
static const SDLKey SIM_TECLAS[NUM_SB] = {BTN_A, BTN_B, BTN_L1, BTN_R1, BTN_X, BTN_Y, BTN_START, BTN_MENU, BTN_SELECT};
// X do Miyoo = Y do Xbox (em cima); Y = X (esquerda); SELECT = Back
static int sim_mapa[NUM_SB] = {1, 0, 4, 5, 3, 2, 7, 8, 6};
static const int SIM_EIXO_L2 = 2, SIM_EIXO_R2 = 5;

static int sim_escala = 1;
static bool sim_controle = false, sim_debug = false;
static SDLKey sim_direcao = SDLK_UNKNOWN; // direcional segurado (para repetir)
static Uint32 sim_proxima_repeticao = 0;
static bool sim_gatilho[2] = {false, false}; // L2, R2 como eixos

static void sim_ler_mapa(const char *s)
{
    char copia[256];
    snprintf(copia, sizeof(copia), "%s", s);
    for (char *par = strtok(copia, ","); par; par = strtok(NULL, ",")) {
        char *igual = strchr(par, '=');
        if (!igual)
            continue;
        *igual = '\0';
        for (int i = 0; i < NUM_SB; i++)
            if (strcmp(par, SIM_NOMES[i]) == 0)
                sim_mapa[i] = atoi(igual + 1);
    }
}

static void sim_iniciar(void)
{
    const char *e = getenv("INSERT_ESCALA");
    if (e && atoi(e) > 1)
        sim_escala = atoi(e);
    if (getenv("INSERT_CONTROLE") && strcmp(getenv("INSERT_CONTROLE"), "1") == 0) {
        SDL_InitSubSystem(SDL_INIT_JOYSTICK);
        if (SDL_NumJoysticks() > 0 && SDL_JoystickOpen(0)) {
            SDL_JoystickEventState(SDL_ENABLE);
            sim_controle = true;
            fprintf(stderr, "[simulador] controle: %s\n", SDL_JoystickName(0));
        }
        else
            fprintf(stderr, "[simulador] nenhum controle encontrado; use o teclado\n");
        if (getenv("INSERT_CONTROLE_MAPA"))
            sim_ler_mapa(getenv("INSERT_CONTROLE_MAPA"));
        sim_debug = getenv("INSERT_CONTROLE_DEBUG") != NULL;
    }
}

static void sim_tecla(SDLKey k, bool apertada)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = apertada ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = apertada ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.sym = k;
    SDL_PushEvent(&e);
}

static void sim_mudar_direcao(SDLKey nova)
{
    if (nova == sim_direcao)
        return;
    if (sim_direcao != SDLK_UNKNOWN)
        sim_tecla(sim_direcao, false);
    sim_direcao = nova;
    if (nova != SDLK_UNKNOWN) {
        sim_tecla(nova, true);
        sim_proxima_repeticao = SDL_GetTicks() + SIM_REPETE_ATRASO;
    }
}

// Converte um evento de controle em teclas do Miyoo (empilhadas na fila do
// SDL). Devolve true quando o evento original deve ser descartado.
static bool sim_traduzir(const SDL_Event *ev)
{
    if (!sim_controle)
        return false;
    switch (ev->type) {
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
        if (sim_debug)
            fprintf(stderr, "[simulador] botao %d\n", ev->jbutton.button);
        for (int i = 0; i < NUM_SB; i++)
            if (ev->jbutton.button == sim_mapa[i])
                sim_tecla(SIM_TECLAS[i], ev->type == SDL_JOYBUTTONDOWN);
        return true;
    case SDL_JOYHATMOTION: {
        Uint8 v = ev->jhat.value;
        sim_mudar_direcao(v & SDL_HAT_LEFT    ? BTN_LEFT
                          : v & SDL_HAT_RIGHT ? BTN_RIGHT
                          : v & SDL_HAT_UP    ? BTN_UP
                          : v & SDL_HAT_DOWN  ? BTN_DOWN
                                              : SDLK_UNKNOWN);
        return true;
    }
    case SDL_JOYAXISMOTION: {
        int eixo = ev->jaxis.axis, v = ev->jaxis.value;
        if (sim_debug && abs(v) > SIM_ZONA_MORTA)
            fprintf(stderr, "[simulador] eixo %d = %d\n", eixo, v);
        if (eixo == SIM_EIXO_L2 || eixo == SIM_EIXO_R2) {
            int g = eixo == SIM_EIXO_R2;
            bool apertado = v > 0; // gatilho: repouso em -32768
            if (apertado != sim_gatilho[g]) {
                sim_gatilho[g] = apertado;
                sim_tecla(g ? BTN_R2 : BTN_L2, apertado);
            }
        }
        else if (eixo == 0)
            sim_mudar_direcao(v < -SIM_ZONA_MORTA ? BTN_LEFT : v > SIM_ZONA_MORTA ? BTN_RIGHT
                                                                                  : SDLK_UNKNOWN);
        else if (eixo == 1 && sim_direcao != BTN_LEFT && sim_direcao != BTN_RIGHT)
            sim_mudar_direcao(v < -SIM_ZONA_MORTA ? BTN_UP : v > SIM_ZONA_MORTA ? BTN_DOWN
                                                                                : SDLK_UNKNOWN);
        return true;
    }
    default:
        return false;
    }
}

// Repete o direcional segurado no controle, como o teclado faz sozinho.
// Devolve true enquanto ha direcao segurada: o launcher nao pode dormir.
static bool sim_repetir(void)
{
    if (sim_direcao == SDLK_UNKNOWN)
        return false;
    if (SDL_GetTicks() >= sim_proxima_repeticao) {
        sim_tecla(sim_direcao, true);
        sim_proxima_repeticao = SDL_GetTicks() + SIM_REPETE_INTERVALO;
    }
    return true;
}

// Copia `screen` (640x480) para `video` ampliando por vizinho mais proximo.
__attribute__((unused)) static void sim_ampliar(SDL_Surface *screen, SDL_Surface *video)
{
    int e = sim_escala;
    SDL_LockSurface(screen);
    SDL_LockSurface(video);
    for (int y = 0; y < screen->h; y++) {
        Uint32 *orig = (Uint32 *)((Uint8 *)screen->pixels + y * screen->pitch);
        for (int dy = 0; dy < e; dy++) {
            Uint32 *dest = (Uint32 *)((Uint8 *)video->pixels + (y * e + dy) * video->pitch);
            for (int x = 0; x < screen->w; x++)
                for (int dx = 0; dx < e; dx++)
                    dest[x * e + dx] = orig[x];
        }
    }
    SDL_UnlockSurface(video);
    SDL_UnlockSurface(screen);
}

#endif // INSERT_SIMULADOR_H__
