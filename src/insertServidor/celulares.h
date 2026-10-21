// Celulares permitidos e portal cativo (celulares.c).
//
// Na rede do console, o celular e reconhecido pelo MAC (tabela ARP), nao por
// cookie: vale igual na janela de login de rede do sistema e no navegador,
// que nao dividem cookies. Um celular novo pede para entrar e o console
// mostra "A Permitir / B Recusar"; permitido, fica guardado no cartao e nas
// proximas vezes entra direto. O PIN segue valendo e tambem guarda o celular.
//
// Salvo celulares_iniciar e celulares_ler_resposta, tudo aqui e chamado com
// a `trava` do servidor (servidor.h).
#ifndef INSERT_CELULARES_H
#define INSERT_CELULARES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "civetweb.h"

#define TAM_MAC 18 // "aa:bb:cc:dd:ee:ff"

typedef enum {
    PEDIDO_ESPERANDO, // o console mostra o pedido (ou o de outro celular, antes)
    PEDIDO_RECUSADO,  // B no console: nao pergunta de novo nesta sessao
} pedido_t;

// arq_permitidos: lista guardada no cartao (um MAC por linha, com o nome);
// arq_resposta: onde o launcher escreve "permitir <mac>" ou "recusar <mac>";
// arq_leases: dhcp.leases do dnsmasq, so para o nome do celular. Qualquer um
// pode ser NULL. INSERT_ARP troca o /proc/net/arp (testes no PC).
void celulares_iniciar(const char *arq_permitidos, const char *arq_resposta, const char *arq_leases);

// MAC de quem fez o pedido, pela tabela ARP; false fora da rede do console.
// Sem a trava (so le arquivos).
bool celular_mac(struct mg_connection *conn, char *mac, size_t n);

bool celular_permitido(const char *mac);
void celular_permitir(const char *mac); // guarda no cartao (PIN certo ou A no console)
pedido_t celular_pedir(const char *mac);

// Celular permitido abriu a pagina nesta sessao. Devolve true na primeira
// vez (o servidor anota "Celular conectado").
bool celular_visitou(const char *mac);
int celulares_na_sessao(void);

// Linhas pedido= e pedido_nome= do arquivo de status do launcher.
void celulares_status(FILE *f);

// Laco principal do servidor, sem a trava: aplica a resposta do console.
void celulares_ler_resposta(void);

// Portal cativo: pedido a um nome que nao e o do console (o DNS da rede
// aponta todos para ele). Celular que ainda nao abriu a pagina nesta sessao
// vai para ela (o sistema mostra a janela de login de rede); depois, os
// testes de internet do iOS, Android e Windows respondem "online" e a janela
// pode fechar sem derrubar a rede. Sem a trava.
int portal_cativo(struct mg_connection *conn, const char *uri, const char *endereco);

#endif
