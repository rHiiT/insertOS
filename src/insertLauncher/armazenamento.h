// Ajustes > Armazenamento (docs/ux/armazenamento.md): cada jogo da biblioteca
// com o espaco que ocupa a ROM, os saves e estados, e as capturas de tela.
// A abre a confirmacao de apagar (a mesma das Opcoes do jogo): so o jogo, so o
// save, so as capturas ou jogo e save.
#ifndef INSERT_ARMAZENAMENTO_H
#define INSERT_ARMAZENAMENTO_H

#include <stdbool.h>

#include <SDL/SDL.h>

// Le o cartao (espaco livre/total em `roms`) e as capturas de tela; o espaco
// de cada jogo so e medido quando a linha aparece.
void armazenamento_abrir(const char *roms);
bool armazenamento_tecla(SDLKey k); // false = a tela fechou
void armazenamento_desenhar(void);

int armazenamento_jogo(void);        // indice em jogos[] da linha selecionada; -1 sem jogos
void armazenamento_recarregar(void); // depois de apagar algo: refaz a lista e as medidas, mantendo a selecao
// Apaga as capturas de tela do jogo (<Screenshots>/<jogo>_NNN.png)
void armazenamento_apagar_capturas(const char *rom);

#endif
