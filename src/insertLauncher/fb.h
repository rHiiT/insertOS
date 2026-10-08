// Desenho direto no /dev/fb0, sem SDL_SetVideoMode: o caminho do menu rapido
// por cima do jogo (menu_rapido.h). E o que o Onion ja faz no infoPanel, no
// bootScreen e no GameSwitcher (src/common/utils/sdl_direct_fb.h): com o
// RetroArch parado, um segundo programa nao inicia o video do SDL (MI_GFX,
// MI_SYS) e nao mexe na geometria do fb; so le e escreve os pixels.
//
// A tela do Miyoo e montada de cabeca para baixo (como no screenshot.h) e o
// fb tem varios buffers (yres_virtual = n x yres): a leitura vem do buffer
// que esta na tela; a escrita vai para todos, entao o que estiver na tela
// mostra o desenho.
//
// Um arquivo comum no lugar do fb (teste no PC) vale como fb de 640x480 com
// um buffer so, se tiver o tamanho certo.
#ifndef INSERT_FB_H
#define INSERT_FB_H

#include <stdbool.h>

#include <SDL/SDL.h>

bool fb_abrir(const char *dispositivo);
// Copia o que esta na tela para `destino` (640x480, 32 bits), ja desvirado.
bool fb_ler(SDL_Surface *destino);
// Escreve `origem` (640x480, 32 bits) em todos os buffers.
void fb_escrever(SDL_Surface *origem);
void fb_fechar(void);

#endif
