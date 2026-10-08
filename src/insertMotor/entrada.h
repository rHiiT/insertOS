// Botoes do Miyoo -> RetroPad, 1:1 (mesma posicao fisica). Sem turbo e sem
// hotkeys: MENU so encerra o jogo. Os remapeamentos do RA (.rmp) valem
// igual, para os botoes que o insertOS desliga (X/Y/L2/R2 no GBA, por exemplo)
// continuarem desligados.
#ifndef INSERT_MOTOR_ENTRADA_H
#define INSERT_MOTOR_ENTRADA_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL/SDL.h>

// Le <base>/config/remaps/<core>/<jogo>.rmp, senao <core>.rmp.
void entrada_iniciar(const char *base, const char *core, const char *jogo);

// Tecla SDL do Miyoo (ou do PC) apertada/solta. Devolve true se for o MENU.
bool entrada_tecla(SDLKey tecla, bool apertada);

void entrada_poll(void);
int16_t entrada_estado(unsigned porta, unsigned dispositivo, unsigned indice, unsigned id);

#endif // INSERT_MOTOR_ENTRADA_H
