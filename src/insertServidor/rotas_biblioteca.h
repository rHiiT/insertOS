// Rotas da pagina do celular sobre cada jogo e os saves: nome de exibicao,
// ocultar, nota e manual, horas jogadas, versoes do save e backup de todos
// os saves (docs/ux/conectar-celular.md).
#ifndef INSERT_ROTAS_BIBLIOTECA_H
#define INSERT_ROTAS_BIBLIOTECA_H

#include "servidor.h"

// Ao iniciar o servidor: limpa sobras de um backup enviado e nao restaurado.
void rotas_biblioteca_iniciar(void);

// Atende o pedido se a rota for deste modulo (a sessao ja foi conferida).
// Devolve o status HTTP, ou 0 se a rota nao e daqui.
int rotas_biblioteca(struct mg_connection *conn, const char *metodo, const char *uri, const char *query);

// Campos a mais de cada jogo em /api/biblioteca, com a trava: extras_iniciar
// uma vez por pedido (le as horas de todos), extras_json para cada jogo.
void extras_iniciar(void);
void extras_json(buf_t *b, const jogo_t *j);

#endif
