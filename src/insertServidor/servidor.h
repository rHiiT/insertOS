// O que o insertServidor.c compartilha com os modulos de rotas (rotas_*.c):
// configuracao, a trava e a biblioteca carregada, respostas, campos do
// pedido, status do console e o zip.
#ifndef INSERT_SERVIDOR_H
#define INSERT_SERVIDOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#include <pthread.h>

#include "biblioteca.h"
#include "civetweb.h"

typedef struct {
    const char *roms, *web, *fonte, *estado, *recentes, *chave, *status, *res;
    const char *fotos, *logs, *log, *fuso, *relogio_arq;
    const char *celulares, *resposta, *leases, *endereco; // celulares.c
    bool relogio, portal;
    char capas[MAX_CAMINHO + 8];
    const char *porta;
} servidor_cfg_t;

// Contadores da sessao, para o console mostrar quanto mudou
typedef struct {
    int jogos, capas, saves, apagados;
} feitos_t;

extern servidor_cfg_t cfg;
// Tudo que le ou muda a biblioteca, o PIN ou o status passa por esta trava:
// o CivetWeb atende cada pedido numa thread.
extern pthread_mutex_t trava;
extern feitos_t feitos;
extern jogo_t jogos[MAX_JOGOS];
extern int num_jogos;

// Texto JSON numa memoria que cresce.
typedef struct {
    char *p;
    size_t n, cap;
} buf_t;

void bput(buf_t *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void bstr(buf_t *b, const char *s);

void responder(struct mg_connection *conn, int status, const char *tipo, const char *corpo, size_t n,
               const char *cookie);
int json(struct mg_connection *conn, buf_t *b); // envia e libera `b`
int ok(struct mg_connection *conn);
int erro(struct mg_connection *conn, int status, const char *msg);

bool campo(const char *dados, const char *nome, char *saida, size_t n);
bool campo_opcional(const char *dados, const char *nome, char *saida, size_t n);
bool ler_corpo(struct mg_connection *conn, char *buf, size_t n);

// Com a trava: biblioteca relida, jogo pelo id da pagina (-1 se nao existe).
void reescanear(void);
int jogo_por_id(const char *id);
const char *id_do_jogo(const jogo_t *j);

void registrar_evento(bool muda, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void escrever_status(void);
void anotar(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Envio chegando: vaga no status ("enviando"), o launcher pede confirmacao
// para fechar a tela no meio. -1 sem vaga (o envio segue, so nao aparece).
int envio_ocupar(void);
void envio_arquivo(int vaga, const char *nome);
void envio_liberar(int vaga);

void aleatorio(unsigned char *buf, size_t n);
long long tamanho(const char *caminho);
bool nome_seguro(const char *nome);
const char *validar_save(const jogo_t *j, const char *save, long long tam, char *msg, size_t n);
bool gravar_arquivo(const char *caminho, const char *texto, size_t n, mode_t modo);
char *ler_arquivo_todo(const char *caminho, size_t max);
void hora_local(time_t t, struct tm *tm);

#define MAX_SAVE_BYTES (1 << 20) // saves de GB/GBA tem ate 128 KiB; 1 MiB de folga

// ---------------------------------------------------------------------- zip
//
// Zip "stored" (sem compressao) em streaming: quem chama junta os itens com
// tamanho, CRC32 e data; zip_transmitir manda tudo com Content-Length exato.

typedef struct {
    char caminho[MAX_CAMINHO * 2];
    char nome[MAX_CAMINHO];
    long long inicio, tam, inteiro, mtime;
    long long deslocamento; // do cabecalho local no zip
    uint32_t crc;
    uint16_t hora, data;
    const char *memoria; // conteudo em memoria em vez de `caminho` (LEIAME.txt)
} zip_item_t;

uint32_t crc_somar(uint32_t crc, const unsigned char *p, size_t n);
long long crc_do_arquivo(zip_item_t *z); // de z->inicio, z->tam bytes; devolve quantos leu
void dos_hora(long long t, uint16_t *hora, uint16_t *data);
void zip_transmitir(struct mg_connection *conn, zip_item_t *itens, int n, const char *nome_zip);

#endif
