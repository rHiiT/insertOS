// Teclado na tela (docs/ux/wifi.md): direcional escolhe a tecla, A digita,
// B apaga (com o campo vazio, B volta), Y poe espaco, L/R trocam entre
// minusculas, maiusculas e simbolos, START confirma. So ASCII imprimivel.
//
// Uma tela por vez: quem abre repassa as teclas para teclado_tecla() e
// desenha com teclado_desenhar() ate ela devolver TECLADO_OK ou TECLADO_CANCELA.
#ifndef INSERT_TECLADO_H
#define INSERT_TECLADO_H

#include <SDL/SDL.h>

#define TECLADO_MAX 128

typedef enum { TECLADO_SEGUE,
               TECLADO_OK,
               TECLADO_CANCELA } teclado_resultado_t;

// `titulo` vai no topo; `rotulo`, sobre o campo ("Senha de Casa"); `acao`, na
// pilula do START ("Conectar"). O texto precisa ter de `min` a `max` caracteres
// para confirmar (max ate TECLADO_MAX - 1).
void teclado_abrir(const char *titulo, const char *rotulo, const char *acao, const char *inicial, int min, int max);
teclado_resultado_t teclado_tecla(SDLKey k);
void teclado_desenhar(void);
const char *teclado_texto(void);

// Opcional, logo apos teclado_abrir: seleciona o texto inicial (realce). O
// primeiro caractere digitado o substitui e B/Apagar limpa tudo de uma vez;
// mover o foco entre as teclas mantem a selecao. Sem chamar, nada muda.
void teclado_selecionar_tudo(void);

#endif
