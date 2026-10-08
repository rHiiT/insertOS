// Horas jogadas e ultima partida de cada jogo, lidas do banco do playActivity
// do Onion (o runtime.sh o chama ao abrir e ao fechar cada jogo). So leitura,
// comum ao launcher e ao insertServidor. Sem SDL.
#ifndef INSERT_ATIVIDADE_H
#define INSERT_ATIVIDADE_H

#include <stdbool.h>
#include <stddef.h>

// Chama `cb` para cada jogo com tempo registrado: `id` relativo a pasta de
// ROMs ("GB/Tetris.gb", como o playActivity grava), segundos jogados e
// quando terminou a ultima partida (segundos desde 1970). Um jogo pode
// aparecer mais de uma vez (o playActivity repete a ROM se o caminho mudou):
// quem chama soma. Devolve false sem banco (ou sem a libsqlite3).
typedef void (*cada_atividade_fn)(const char *id, long long segundos, long long ultima, void *dados);
bool atividade_listar(cada_atividade_fn cb, void *dados);

// Total de um jogo; false se ele nunca foi jogado (ou nao ha banco).
bool atividade_do_jogo(const char *id, long long *segundos, long long *ultima);

// "45 min", "2 h 15 min", "12 h". Menos de 1 min: "" (nada a mostrar).
void formatar_horas(long long segundos, char *saida, size_t n);

// "jogado hoje", "jogado ontem", "jogado há 3 dias", "jogado há 2 meses"...
// pelos dias do calendario local. `agora` e o relogio de quem mostra.
void formatar_ultima(long long ultima, long long agora, char *saida, size_t n);

#endif
