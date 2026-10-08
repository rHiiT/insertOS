// Botoes do /dev/input/event0 (codigos do kernel) como teclas do SDL, com o
// mesmo mapa do Onion (keymap_hw.h -> keymap_sw.h, como o _translate_input
// do sdl_direct_fb.h). Usado no menu rapido do jogo, que recebe os eventos
// crus do keymon. Arquivo a parte: o linux/input.h tambem define BTN_A,
// BTN_B..., que o keymap.h do launcher usa com outro sentido.
#ifndef INSERT_ENTRADA_HW_H
#define INSERT_ENTRADA_HW_H

#include <SDL/SDL.h>

typedef enum { HW_BOTAO, // `tecla` diz qual
               HW_VOL_MAIS,
               HW_VOL_MENOS,
               HW_POWER,
               HW_OUTRO } hw_tipo_t;

hw_tipo_t entrada_hw(int codigo, SDLKey *tecla);

#endif
