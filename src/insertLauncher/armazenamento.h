// Ajustes > Armazenamento (docs/ux/armazenamento.md): cada jogo da biblioteca
// com o espaco que ocupa a ROM, os saves e estados, e as capturas de tela.
// So mostra: apagar continua nas Opcoes do jogo (Y), com as tres opcoes.
#ifndef INSERT_ARMAZENAMENTO_H
#define INSERT_ARMAZENAMENTO_H

#include <stdbool.h>

#include <SDL/SDL.h>

// Le o cartao (espaco livre/total em `roms`) e as capturas de tela; o espaco
// de cada jogo so e medido quando a linha aparece.
void armazenamento_abrir(const char *roms);
bool armazenamento_tecla(SDLKey k); // false = a tela fechou
void armazenamento_desenhar(void);

#endif
