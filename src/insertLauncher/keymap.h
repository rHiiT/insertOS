// Botoes do Miyoo Mini como teclas SDL (mesmo mapa de src/common/system/keymap_sw.h).
// No PC o prototipo responde as mesmas teclas: espaco = A, Ctrl esq. = B,
// Shift esq. = X, Alt esq. = Y, E/T = L1/R1, Tab/Backspace = L2/R2, Enter = Start,
// Ctrl dir. = Select (o launcher nao usa; o insertMotor passa ao jogo).
#ifndef INSERT_KEYMAP_H__
#define INSERT_KEYMAP_H__

#include <SDL/SDL.h>

#define BTN_UP SDLK_UP
#define BTN_DOWN SDLK_DOWN
#define BTN_LEFT SDLK_LEFT
#define BTN_RIGHT SDLK_RIGHT
#define BTN_A SDLK_SPACE
#define BTN_B SDLK_LCTRL
#define BTN_X SDLK_LSHIFT
#define BTN_Y SDLK_LALT
#define BTN_L1 SDLK_e
#define BTN_R1 SDLK_t
#define BTN_L2 SDLK_TAB
#define BTN_R2 SDLK_BACKSPACE
#define BTN_SELECT SDLK_RCTRL
#define BTN_START SDLK_RETURN
#define BTN_MENU SDLK_ESCAPE

#endif // INSERT_KEYMAP_H__
