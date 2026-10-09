// Rotas do sistema na pagina "Conectar celular": estado do console (versao,
// bateria, espaco), BIOS do GBA, atualizar o insertOS por um zip, ajustes
// espelhados do launcher (tema, imagem, desempenho) e os arquivos da pagina
// instalavel (manifest e icones). Ver docs/ux/conectar-celular.md.
//
// Opcoes proprias (o resto da linha de comando e do insertServidor.c):
//   --raiz <pasta>  raiz do cartao (/mnt/SDCARD no aparelho). Sem ela, BIOS e
//                   atualizacao ficam desligadas: no PC tudo vai para uma
//                   pasta de teste, nunca para fora dela.
//   --estado, --roms, --web: as mesmas do servidor.
#ifndef INSERT_ROTAS_SISTEMA_H
#define INSERT_ROTAS_SISTEMA_H

#include <pthread.h>
#include <stdbool.h>

#include "civetweb.h"

// Do insertServidor.c: a trava da biblioteca e do status, e o evento que o
// console mostra na tela do Conectar (chamar com a trava).
extern pthread_mutex_t trava;
void registrar_evento(bool muda, const char *fmt, ...);

// Le as opcoes e limpa sobras de uma sessao anterior (atualizacao pela
// metade, BIOS chegando).
void rotas_sistema_iniciar(int argc, char **argv);

// Atende o pedido se a rota for deste modulo: devolve o status HTTP ou 0 se
// nao for. `autenticado`: o pedido tem sessao (as rotas /api/ exigem).
int rotas_sistema(struct mg_connection *conn, bool autenticado);

#endif
