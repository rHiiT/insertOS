// Registro de uso no insertServidor (docs/registro.md). Cada pedido da
// pagina que muda algo (POST) ou baixa algo do console vira um evento,
// gravado ao terminar: o nome sai da rota, o resultado do status HTTP e o
// motivo do texto de erro que a pagina mostra. Quem atende o pedido pode
// acrescentar detalhes (quantos arquivos, bytes, nome do jogo). Nunca o PIN,
// a senha do Wi-Fi ou a chave do SteamGridDB.
//
// O CivetWeb atende cada pedido numa thread: o evento em montagem e da
// thread (__thread), sem trava.
#ifndef INSERT_REGISTRO_SERVIDOR_H
#define INSERT_REGISTRO_SERVIDOR_H

#include "registro/registro.h"

void reg_pedido_comecar(void);
void reg_pedido_texto(const char *chave, const char *valor);
void reg_pedido_int(const char *chave, long long valor);
// Troca o resultado que viria do status (ex.: "recusado" num envio com 200)
void reg_pedido_resultado(const char *resultado);
void reg_pedido_terminar(const char *metodo, const char *uri, int status);

// Servidor no ar e parado (com o que a sessao fez)
void reg_servidor_aberto(const char *porta);
void reg_servidor_fechado(int jogos, int capas, int saves, int apagados);

#endif
