// Environment do libretro: o que o core pergunta ao frontend (formato de
// pixel, pastas, opcoes) e o que ele avisa (geometria, mensagens).
//
// Pastas como o RetroArch do insertOS (static/configs/RetroArch/.retroarch/retroarch.cfg,
// sort_savefiles_enable/sort_savestates_enable): <base>/saves/<core>/ e
// <base>/states/<core>/, onde <core> e o library_name do core e <base> e
// INSERT_SAVES (padrao /mnt/SDCARD/Saves/CurrentProfile, igual ao launcher).
// Opcoes de core: <base>/config/<core>/<jogo>.opt, senao <core>.opt (formato do RA).
#ifndef INSERT_MOTOR_AMBIENTE_H
#define INSERT_MOTOR_AMBIENTE_H

#include <stdbool.h>

#include "libretro.h"

#define MOTOR_CAMINHO 1024

typedef struct {
    enum retro_pixel_format formato;
    struct retro_system_av_info av;
    bool av_mudou;  // SET_SYSTEM_AV_INFO ou SET_GEOMETRY desde a ultima leitura
    char core[128]; // library_name: nome da pasta de saves, estados e opcoes
    char jogo[512]; // nome do arquivo da ROM sem a extensao, como o RA
    char base[MOTOR_CAMINHO];
    char pasta_bios[MOTOR_CAMINHO];
    char pasta_saves[MOTOR_CAMINHO];    // <base>/saves/<core>
    char pasta_estados[MOTOR_CAMINHO];  // <base>/states/<core>
    char arquivo_srm[MOTOR_CAMINHO];    // <pasta_saves>/<jogo>.srm
    char arquivo_rtc[MOTOR_CAMINHO];    // <pasta_saves>/<jogo>.rtc (relogio do cartucho, Gambatte)
    char arquivo_estado[MOTOR_CAMINHO]; // <pasta_estados>/<jogo>.state.auto
} ambiente_t;

extern ambiente_t amb;

// Antes do retro_set_environment: calcula as pastas e le o .opt do jogo ou
// do core (os valores entram quando o core registrar as opcoes).
void ambiente_iniciar(const char *core, const char *rom);
bool ambiente_cb(unsigned cmd, void *data);
void ambiente_liberar(void);

#endif // INSERT_MOTOR_AMBIENTE_H
