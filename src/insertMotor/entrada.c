#include "entrada.h"

#include <stdio.h>
#include <string.h>

#include "keymap.h"
#include "libretro.h"

#define NUM_BOTOES 16

// Nomes do RA nos .rmp (input_player1_btn_<nome>), na ordem dos
// RETRO_DEVICE_ID_JOYPAD_*: B, Y, SELECT, START, cima, baixo, esq., dir., A, X, L, R, L2, R2, L3, R3.
static const char *NOMES_RMP[NUM_BOTOES] = {"b", "y", "select", "start", "up", "down", "left", "right",
                                            "a", "x", "l", "r", "l2", "r2", "l3", "r3"};

static uint16_t fisico;       // botoes apertados no aparelho (bit = RETRO_DEVICE_ID_JOYPAD_*)
static int remap[NUM_BOTOES]; // botao fisico -> botao do core (-1: desligado)
static uint16_t para_o_core;  // fisico ja remapeado

static void recalcular(void)
{
    para_o_core = 0;
    for (int b = 0; b < NUM_BOTOES; b++)
        if ((fisico & (1u << b)) && remap[b] >= 0)
            para_o_core |= (uint16_t)(1u << remap[b]);
}

static bool ler_rmp(const char *caminho)
{
    FILE *f = fopen(caminho, "r");
    if (!f)
        return false;
    char linha[256];
    while (fgets(linha, sizeof(linha), f)) {
        char nome[32];
        int alvo;
        if (sscanf(linha, " input_player1_btn_%31[^= ] = \"%d\"", nome, &alvo) != 2)
            continue;
        for (int b = 0; b < NUM_BOTOES; b++)
            if (strcmp(nome, NOMES_RMP[b]) == 0)
                remap[b] = alvo >= 0 && alvo < NUM_BOTOES ? alvo : -1;
    }
    fclose(f);
    fprintf(stderr, "[motor] remapeamento de %s\n", caminho);
    return true;
}

// Nome de botao (b, y, select, ..., r3) -> id do libretro; -1 se nao existe.
static int id_do_nome(const char *nome)
{
    for (int b = 0; b < NUM_BOTOES; b++)
        if (strcmp(nome, NOMES_RMP[b]) == 0)
            return b;
    return -1;
}

// Arquivo .btn do insertOS: uma linha "<botao fisico> = <botao do core>" ou
// "<botao fisico> = none". Varios botoes fisicos podem apontar para o mesmo
// botao do core (apelidos: "y = b" faz o Y apertar o B), coisa que o .rmp do
// RA nao diz. Linhas em branco e comentarios (#) sao ignorados; nome errado
// e ignorado com aviso. O MENU nao tem nome aqui: nunca e remapeado.
static bool ler_btn(const char *caminho)
{
    FILE *f = fopen(caminho, "r");
    if (!f)
        return false;
    char linha[256];
    while (fgets(linha, sizeof(linha), f)) {
        char fis[32], dest[32];
        if (linha[strspn(linha, " \t")] == '#' || sscanf(linha, " %31[a-z0-9] = %31s", fis, dest) != 2)
            continue;
        int de = id_do_nome(fis);
        bool nenhum = strcmp(dest, "none") == 0 || strcmp(dest, "nenhum") == 0;
        int para = nenhum ? -1 : id_do_nome(dest);
        if (de < 0 || (para < 0 && !nenhum)) {
            fprintf(stderr, "[motor] %s: linha ignorada: %s", caminho, linha);
            continue;
        }
        remap[de] = para;
    }
    fclose(f);
    fprintf(stderr, "[motor] controles de %s\n", caminho);
    return true;
}

// Em <base>/config/remaps/<core>/ (input_remapping_directory do retroarch.cfg):
// primeiro o .btn do jogo, depois o do core, depois o .rmp do RA (jogo e core).
void entrada_iniciar(const char *base, const char *core, const char *jogo)
{
    for (int b = 0; b < NUM_BOTOES; b++)
        remap[b] = b;
    fisico = para_o_core = 0;
    char arq[3200];
    const char *alvos[2] = {jogo, core};
    for (int i = 0; i < 2; i++) {
        snprintf(arq, sizeof(arq), "%.1000s/config/remaps/%.1000s/%.1000s.btn", base, core, alvos[i]);
        if (ler_btn(arq))
            return;
    }
    for (int i = 0; i < 2; i++) {
        snprintf(arq, sizeof(arq), "%.1000s/config/remaps/%.1000s/%.1000s.rmp", base, core, alvos[i]);
        if (ler_rmp(arq))
            return;
    }
}

// Mesmo mapa do driver do Onion (third-party/RetroArch-patch/src/input/drivers_joypad/sdl_miyoomini_joypad.c).
static int botao_da_tecla(SDLKey tecla)
{
    switch (tecla) {
    case BTN_UP:
        return RETRO_DEVICE_ID_JOYPAD_UP;
    case BTN_DOWN:
        return RETRO_DEVICE_ID_JOYPAD_DOWN;
    case BTN_LEFT:
        return RETRO_DEVICE_ID_JOYPAD_LEFT;
    case BTN_RIGHT:
        return RETRO_DEVICE_ID_JOYPAD_RIGHT;
    case BTN_A:
        return RETRO_DEVICE_ID_JOYPAD_A;
    case BTN_B:
        return RETRO_DEVICE_ID_JOYPAD_B;
    case BTN_X:
        return RETRO_DEVICE_ID_JOYPAD_X;
    case BTN_Y:
        return RETRO_DEVICE_ID_JOYPAD_Y;
    case BTN_L1:
        return RETRO_DEVICE_ID_JOYPAD_L;
    case BTN_R1:
        return RETRO_DEVICE_ID_JOYPAD_R;
    case BTN_L2:
        return RETRO_DEVICE_ID_JOYPAD_L2;
    case BTN_R2:
        return RETRO_DEVICE_ID_JOYPAD_R2;
    case BTN_SELECT:
        return RETRO_DEVICE_ID_JOYPAD_SELECT;
    case BTN_START:
        return RETRO_DEVICE_ID_JOYPAD_START;
    default:
        return -1;
    }
}

bool entrada_tecla(SDLKey tecla, bool apertada)
{
    if (tecla == BTN_MENU)
        return apertada;
    int b = botao_da_tecla(tecla);
    if (b < 0)
        return false;
    if (apertada)
        fisico |= (uint16_t)(1u << b);
    else
        fisico = (uint16_t)(fisico & ~(1u << b));
    recalcular();
    return false;
}

// Os eventos do SDL sao lidos no laco principal, antes de cada retro_run.
void entrada_poll(void) {}

int16_t entrada_estado(unsigned porta, unsigned dispositivo, unsigned indice, unsigned id)
{
    (void)indice;
    if (porta != 0 || (dispositivo & RETRO_DEVICE_MASK) != RETRO_DEVICE_JOYPAD)
        return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
        return (int16_t)para_o_core;
    return id < NUM_BOTOES && (para_o_core & (1u << id)) ? 1 : 0;
}
