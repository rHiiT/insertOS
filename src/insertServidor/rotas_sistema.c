// Rotas do sistema na pagina "Conectar celular". Ver rotas_sistema.h e
// docs/ux/conectar-celular.md.
//
// A atualizacao do insertOS pelo celular saiu na alpha.7 (os testes sao
// internos e tecnicos: o zip vai direto no cartao).

#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "biblioteca.h"
#include "rotas_sistema.h"

#define BIOS_TAM 16384                              // a BIOS do GBA tem 16 KB
#define BIOS_MD5 "a860e8c0b6d573d191e4ec7db1b1e4f6" // a original (mesmo valor do .info do gpSP)

static struct {
    const char *raiz, *estado, *roms, *web;
} sis;

// ---------------------------------------------------------------- utilidades

typedef struct {
    char *p;
    size_t n, cap;
} texto_t;

static void tput(texto_t *b, const char *fmt, ...)
{
    for (;;) {
        va_list ap;
        va_start(ap, fmt);
        int k = vsnprintf(b->p ? b->p + b->n : NULL, b->p ? b->cap - b->n : 0, fmt, ap);
        va_end(ap);
        if (b->p && (size_t)k < b->cap - b->n) {
            b->n += k;
            return;
        }
        b->cap = (b->cap + k + 1) * 2;
        b->p = realloc(b->p, b->cap);
    }
}

static void tstr(texto_t *b, const char *s)
{
    tput(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\')
            tput(b, "\\%c", c);
        else if (c < 0x20)
            tput(b, "\\u%04x", c);
        else
            tput(b, "%c", c);
    }
    tput(b, "\"");
}

static void responder(struct mg_connection *conn, int status, const char *tipo, const char *corpo, size_t n)
{
    char tam[24];
    snprintf(tam, sizeof(tam), "%zu", n);
    mg_response_header_start(conn, status);
    mg_response_header_add(conn, "Content-Type", tipo, -1);
    mg_response_header_add(conn, "Content-Length", tam, -1);
    mg_response_header_add(conn, "Cache-Control", "no-store", -1);
    mg_response_header_send(conn);
    mg_write(conn, corpo, n);
}

static int json(struct mg_connection *conn, texto_t *b)
{
    responder(conn, 200, "application/json; charset=utf-8", b->p ? b->p : "{}", b->p ? b->n : 2);
    free(b->p);
    return 200;
}

// Erros em texto curto, em portugues: a pagina mostra como esta.
static int erro(struct mg_connection *conn, int status, const char *msg)
{
    responder(conn, status, "text/plain; charset=utf-8", msg, strlen(msg));
    return status;
}

static bool ler_corpo(struct mg_connection *conn, char *buf, size_t n)
{
    size_t k = 0;
    int r;
    while (k + 1 < n && (r = mg_read(conn, buf + k, n - 1 - k)) > 0)
        k += r;
    buf[k] = '\0';
    return k + 1 < n;
}

// Campo do corpo (form-urlencoded). Ausente: false e `saida` vazio.
static bool campo(const char *dados, const char *nome, char *saida, size_t n)
{
    *saida = '\0';
    return dados && mg_get_var(dados, strlen(dados), nome, saida, n) >= 0;
}

static void evento(const char *msg)
{
    pthread_mutex_lock(&trava);
    registrar_evento(false, "%s", msg);
    pthread_mutex_unlock(&trava);
}

// Primeira linha de um arquivo, sem o fim de linha. Ausente: vazio.
static void primeira_linha(const char *caminho, char *saida, size_t n)
{
    *saida = '\0';
    FILE *f = fopen(caminho, "r");
    if (!f)
        return;
    if (fgets(saida, n, f))
        saida[strcspn(saida, "\r\n")] = '\0';
    fclose(f);
}

// ------------------------------------------------------------ estado do console

static void versao_atual(char *saida, size_t n)
{
    char caminho[MAX_CAMINHO + 64];
    *saida = '\0';
    if (!sis.raiz)
        return;
    snprintf(caminho, sizeof(caminho), "%s/.tmp_update/onionVersion/version.txt", sis.raiz);
    primeira_linha(caminho, saida, n);
}

// 0 a 100, ou -1 sem informacao. Do batmon do Onion (/tmp/percBat), como o
// launcher; INSERT_BATERIA troca por um numero ou outro arquivo (PC).
static int bateria(void)
{
    const char *fonte = getenv("INSERT_BATERIA");
    if (fonte && *fonte >= '0' && *fonte <= '9') {
        int n = atoi(fonte);
        return n > 100 ? 100 : n;
    }
    FILE *f = fopen(fonte ? fonte : "/tmp/percBat", "r");
    int nivel = -1;
    if (f) {
        if (fscanf(f, "%d", &nivel) != 1 || nivel < 0)
            nivel = -1;
        else if (nivel > 100)
            nivel = 100;
        fclose(f);
    }
    return nivel;
}

// Na tomada? A mesma consulta do battery_isCharging do Onion: o axp_test no
// Mini Plus (lento: abre um processo), o GPIO 59 no Mini. Guardada por 5 s.
// No PC, INSERT_CARREGANDO=1.
static bool carregando(void)
{
    static pthread_mutex_t t = PTHREAD_MUTEX_INITIALIZER;
    static time_t lido;
    static bool valor;
    const char *e = getenv("INSERT_CARREGANDO");
    if (e)
        return strcmp(e, "1") == 0;
    pthread_mutex_lock(&t);
    if (time(NULL) - lido >= 5) {
        lido = time(NULL);
        char modelo[16];
        primeira_linha("/tmp/deviceModel", modelo, sizeof(modelo));
        valor = false;
        if (strcmp(modelo, "354") == 0 && access("/customer/app/axp_test", X_OK) == 0) {
            FILE *p = popen("cd /customer/app/ ; ./axp_test", "r");
            char buf[128];
            int carga = 0;
            if (p && fgets(buf, sizeof(buf), p)) {
                char *c = strstr(buf, "\"charging\":");
                if (c)
                    carga = atoi(c + 11);
            }
            if (p)
                pclose(p);
            valor = carga == 3;
        }
        else if (strcmp(modelo, "283") == 0) {
            char v[4];
            primeira_linha("/sys/devices/gpiochip0/gpio/gpio59/value", v, sizeof(v));
            valor = v[0] == '1';
        }
    }
    bool r = valor;
    pthread_mutex_unlock(&t);
    return r;
}

// Espaco do cartao (da raiz ou, sem ela, da pasta de ROMs). INSERT_ESPACO_LIVRE
// (bytes) finge pouco espaco nos testes.
static void espaco(long long *livre, long long *total)
{
    struct statvfs v;
    *livre = *total = -1;
    if (statvfs(sis.raiz ? sis.raiz : sis.roms, &v) == 0) {
        *livre = (long long)v.f_bavail * (long long)v.f_frsize;
        *total = (long long)v.f_blocks * (long long)v.f_frsize;
    }
    const char *e = getenv("INSERT_ESPACO_LIVRE");
    if (e && *e)
        *livre = atoll(e);
}

// ------------------------------------------------------------------ ajustes
//
// Os mesmos arquivos do console, no mesmo formato:
// - estado do launcher (--estado): linhas "tema\t<escuro|claro>" e
//   "imagem\t<pixel|cheia>" entre as outras (carregar_estado). O launcher
//   grava o que tem na memoria ao abrir o Conectar e rele ao fechar.

static void ler_aparencia(char *tema, size_t nt, char *imagem, size_t nb)
{
    snprintf(tema, nt, "escuro");
    snprintf(imagem, nb, "pixel");
    FILE *f = fopen(sis.estado, "r");
    char linha[MAX_CAMINHO + 16];
    while (f && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\n")] = '\0';
        if (strncmp(linha, "tema\t", 5) == 0) // como o launcher: o que nao e "claro" e escuro
            snprintf(tema, nt, "%s", strcmp(linha + 5, "claro") == 0 ? "claro" : "escuro");
        else if (strncmp(linha, "imagem\t", 7) == 0)
            snprintf(imagem, nb, "%s", strcmp(linha + 7, "cheia") == 0 ? "cheia" : "pixel");
    }
    if (f)
        fclose(f);
}

// Troca (ou acrescenta) a linha "<chave>\t..." do estado, sem mexer nas outras.
static bool gravar_aparencia(const char *chave, const char *valor)
{
    char tmp[MAX_CAMINHO + 16], linha[MAX_CAMINHO + 16];
    size_t n = strlen(chave);
    snprintf(tmp, sizeof(tmp), "%s.celular", sis.estado);
    FILE *ent = fopen(sis.estado, "r"), *sai = fopen(tmp, "w");
    if (!sai) {
        if (ent)
            fclose(ent);
        return false;
    }
    bool gravou = false;
    while (ent && fgets(linha, sizeof(linha), ent)) {
        if (strncmp(linha, chave, n) == 0 && linha[n] == '\t') {
            if (gravou)
                continue;
            snprintf(linha, sizeof(linha), "%s\t%s\n", chave, valor);
            gravou = true;
        }
        fputs(linha, sai);
    }
    if (ent)
        fclose(ent);
    if (!gravou)
        fprintf(sai, "%s\t%s\n", chave, valor);
    if (fclose(sai) != 0 || rename(tmp, sis.estado) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

static void ajustes_json(texto_t *b)
{
    char tema[16], imagem[16];
    ler_aparencia(tema, sizeof(tema), imagem, sizeof(imagem));
    tput(b, "\"ajustes\":{\"tema\":\"%s\",\"imagem\":\"%s\"}", tema, imagem);
}

static int api_ajustes(struct mg_connection *conn)
{
    char corpo[256], tema[16], imagem[16];
    if (!ler_corpo(conn, corpo, sizeof(corpo)))
        return erro(conn, 400, "Pedido inválido.");
    bool t = campo(corpo, "tema", tema, sizeof(tema)), b = campo(corpo, "imagem", imagem, sizeof(imagem));
    if (!t && !b)
        return erro(conn, 400, "Pedido inválido.");
    if ((t && strcmp(tema, "escuro") != 0 && strcmp(tema, "claro") != 0) ||
        (b && strcmp(imagem, "pixel") != 0 && strcmp(imagem, "cheia") != 0))
        return erro(conn, 400, "Ajuste inválido.");
    pthread_mutex_lock(&trava);
    bool feito = (!t || gravar_aparencia("tema", tema)) && (!b || gravar_aparencia("imagem", imagem));
    if (feito && t)
        registrar_evento(false, "Tema: %s", tema);
    if (feito && b)
        registrar_evento(false, "Imagem do jogo: %s", imagem);
    pthread_mutex_unlock(&trava);
    if (!feito)
        return erro(conn, 500, "Não deu para gravar o ajuste no cartão.");
    texto_t r = {0};
    tput(&r, "{");
    ajustes_json(&r);
    tput(&r, "}");
    return json(conn, &r);
}

// ------------------------------------------------------------------ md5
//
// RFC 1321, so para conferir a BIOS (16 KB). Nada de seguranca depende dele:
// e o valor que a comunidade usa para reconhecer a BIOS original.

typedef struct {
    uint32_t h[4];
    uint64_t n;
    unsigned char bloco[64];
} md5_t;

static const uint32_t MD5_K[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
static const unsigned char MD5_R[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                                        5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
                                        4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                                        6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

static void md5_bloco(md5_t *m, const unsigned char *p)
{
    uint32_t w[16], a = m->h[0], b = m->h[1], c = m->h[2], d = m->h[3];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[i * 4] | (uint32_t)p[i * 4 + 1] << 8 | (uint32_t)p[i * 4 + 2] << 16 |
               (uint32_t)p[i * 4 + 3] << 24;
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) {
            f = (b & c) | (~b & d);
            g = i;
        }
        else if (i < 32) {
            f = (d & b) | (~d & c);
            g = (5 * i + 1) % 16;
        }
        else if (i < 48) {
            f = b ^ c ^ d;
            g = (3 * i + 5) % 16;
        }
        else {
            f = c ^ (b | ~d);
            g = (7 * i) % 16;
        }
        uint32_t t = d;
        d = c;
        c = b;
        uint32_t x = a + f + MD5_K[i] + w[g];
        b = b + (x << MD5_R[i] | x >> (32 - MD5_R[i]));
        a = t;
    }
    m->h[0] += a;
    m->h[1] += b;
    m->h[2] += c;
    m->h[3] += d;
}

static void md5_iniciar(md5_t *m)
{
    m->h[0] = 0x67452301;
    m->h[1] = 0xefcdab89;
    m->h[2] = 0x98badcfe;
    m->h[3] = 0x10325476;
    m->n = 0;
}

static void md5_somar(md5_t *m, const unsigned char *p, size_t n)
{
    while (n--) {
        m->bloco[m->n++ % 64] = *p++;
        if (m->n % 64 == 0)
            md5_bloco(m, m->bloco);
    }
}

static void md5_hex(md5_t *m, char saida[33])
{
    uint64_t bits = m->n * 8;
    unsigned char um = 0x80, zero = 0, tam[8];
    md5_somar(m, &um, 1);
    while (m->n % 64 != 56)
        md5_somar(m, &zero, 1);
    for (int i = 0; i < 8; i++)
        tam[i] = (unsigned char)(bits >> (8 * i));
    md5_somar(m, tam, 8);
    for (int i = 0; i < 16; i++)
        snprintf(saida + i * 2, 3, "%02x", (unsigned)(m->h[i / 4] >> (8 * (i % 4))) & 0xFF);
}

// MD5 de um arquivo de ate `max` bytes (maior: false)
static bool md5_arquivo(const char *caminho, long long max, char saida[33], long long *tam)
{
    FILE *f = fopen(caminho, "rb");
    if (!f)
        return false;
    md5_t m;
    md5_iniciar(&m);
    unsigned char buf[4096];
    size_t k;
    *tam = 0;
    while ((k = fread(buf, 1, sizeof(buf), f)) > 0 && *tam <= max) {
        md5_somar(&m, buf, k);
        *tam += k;
    }
    fclose(f);
    if (*tam > max)
        return false;
    md5_hex(&m, saida);
    return true;
}

// -------------------------------------------------------------- bios do gba
//
// O gpSP (gpsp_bios = "auto", o padrao do insertOS) usa a BIOS original se
// achar <raiz>/BIOS/gba_bios.bin (system_directory do RetroArch); sem ela, a
// embutida dele. Nao precisa mudar opcao do core. O insertOS nunca traz a
// BIOS: so a pessoa envia a do proprio aparelho.

// INSERT_BIOS_MD5 troca o valor esperado: testes no PC com um arquivo
// qualquer de 16 KB (a BIOS de verdade nunca entra no repositorio).
static const char *md5_esperado(void)
{
    const char *e = getenv("INSERT_BIOS_MD5");
    return e && *e ? e : BIOS_MD5;
}

static void caminho_bios(char *saida, size_t n, bool parcial)
{
    snprintf(saida, n, "%s/BIOS/%s", sis.raiz, parcial ? ".gba_bios.bin.parcial" : "gba_bios.bin");
}

// "original", "diferente" (um gba_bios.bin que nao e o original) ou "embutida"
static const char *estado_bios(void)
{
    char caminho[MAX_CAMINHO + 32], md5[33];
    long long tam;
    caminho_bios(caminho, sizeof(caminho), false);
    if (!existe(caminho))
        return "embutida";
    if (md5_arquivo(caminho, BIOS_TAM, md5, &tam) && tam == BIOS_TAM && strcmp(md5, md5_esperado()) == 0)
        return "original";
    return "diferente";
}

// gpsp_bios do gpSP.opt ("auto", "builtin", "official"); vazio se nao achar.
static void opcao_bios(char *saida, size_t n)
{
    char caminho[MAX_CAMINHO + 64], linha[256];
    *saida = '\0';
    snprintf(caminho, sizeof(caminho), "%s/Saves/CurrentProfile/config/gpSP/gpSP.opt", sis.raiz);
    FILE *f = fopen(caminho, "r");
    while (f && fgets(linha, sizeof(linha), f)) {
        char valor[16];
        if (sscanf(linha, " gpsp_bios = \"%15[a-z]\"", valor) == 1)
            snprintf(saida, n, "%.15s", valor);
    }
    if (f)
        fclose(f);
}

typedef struct {
    char destino[MAX_CAMINHO + 32];
    bool guardado;
    long long tam;
} recebido_t;

static int bios_campo(const char *key, const char *filename, char *path, size_t pathlen, void *dados)
{
    (void)key;
    recebido_t *r = dados;
    if (!filename || !*filename || r->destino[0])
        return MG_FORM_FIELD_STORAGE_SKIP;
    caminho_bios(r->destino, sizeof(r->destino), true);
    snprintf(path, pathlen, "%s", r->destino);
    return MG_FORM_FIELD_STORAGE_STORE;
}

static int bios_valor(const char *key, const char *value, size_t n, void *dados)
{
    (void)key;
    (void)value;
    (void)n;
    (void)dados;
    return MG_FORM_FIELD_HANDLE_NEXT;
}

static int bios_guardado(const char *path, long long tam, void *dados)
{
    recebido_t *r = dados;
    if (strcmp(path, r->destino) == 0) {
        r->guardado = true;
        r->tam = tam;
    }
    return MG_FORM_FIELD_HANDLE_NEXT;
}

// Tamanho do corpo pelo cabecalho, ou -1 sem ele
static long long tamanho_pedido(struct mg_connection *conn)
{
    const char *cl = mg_get_header(conn, "Content-Length");
    return cl ? atoll(cl) : -1;
}

static int api_bios(struct mg_connection *conn)
{
    // O arquivo e pequeno: um corpo grande nem chega ao cartao
    long long n = tamanho_pedido(conn);
    if (n < 0 || n > BIOS_TAM + 8192)
        return erro(conn, 413, "A BIOS do GBA tem 16 KB. Este arquivo é grande demais para ser ela.");
    char pasta[MAX_CAMINHO + 8];
    snprintf(pasta, sizeof(pasta), "%s/BIOS", sis.raiz);
    mkdir(pasta, 0755);
    recebido_t r = {0};
    struct mg_form_data_handler fdh = {bios_campo, bios_valor, bios_guardado, &r};
    mg_handle_form_request(conn, &fdh);
    if (!r.destino[0])
        return erro(conn, 400, "Escolha o arquivo da BIOS.");
    if (!r.guardado) {
        remove(r.destino);
        return erro(conn, 400, "O envio da BIOS parou no meio. Tente de novo.");
    }
    char md5[33] = "", msg[160];
    long long tam = 0;
    if (r.tam != BIOS_TAM) {
        remove(r.destino);
        if (r.tam < 1024)
            snprintf(msg, sizeof(msg), "Este arquivo não é a BIOS do GBA: ela tem 16 KB e ele tem %lld bytes.", r.tam);
        else
            snprintf(msg, sizeof(msg), "Este arquivo não é a BIOS do GBA: ela tem 16 KB e ele tem %lld KB.",
                     r.tam / 1024);
        return erro(conn, 400, msg);
    }
    md5_arquivo(r.destino, BIOS_TAM, md5, &tam);
    // Hash errado: recusa. Uma BIOS modificada ou de outro aparelho pode
    // travar jogos sem aviso; a embutida continua valendo.
    if (strcmp(md5, md5_esperado()) != 0) {
        remove(r.destino);
        return erro(conn, 400,
                    "Este arquivo tem o tamanho certo, mas não é a BIOS original do GBA (o código de conferência "
                    "MD5 não bate). Uma BIOS modificada pode travar jogos, então o console continua com a embutida.");
    }
    char final[MAX_CAMINHO + 32];
    caminho_bios(final, sizeof(final), false);
    if (rename(r.destino, final) != 0) {
        remove(r.destino);
        return erro(conn, 500, "Não deu para gravar a BIOS no cartão.");
    }
    sync();
    evento("BIOS do GBA: original");
    texto_t b = {0};
    tput(&b, "{\"estado\":\"%s\"}", estado_bios());
    return json(conn, &b);
}

static int api_bios_remover(struct mg_connection *conn)
{
    char caminho[MAX_CAMINHO + 32];
    caminho_bios(caminho, sizeof(caminho), false);
    if (!existe(caminho))
        return erro(conn, 404, "Não há BIOS enviada.");
    if (remove(caminho) != 0)
        return erro(conn, 500, "Não deu para apagar a BIOS.");
    sync();
    evento("BIOS do GBA: embutida");
    texto_t b = {0};
    tput(&b, "{\"estado\":\"%s\"}", estado_bios());
    return json(conn, &b);
}

// --------------------------------------------------------------- estado geral

static int api_sistema(struct mg_connection *conn)
{
    char versao[64], opcao[16] = "";
    long long livre, total;
    versao_atual(versao, sizeof(versao));
    espaco(&livre, &total);
    int nivel = bateria();
    texto_t b = {0};
    tput(&b, "{\"versao\":");
    tstr(&b, versao);
    tput(&b, ",\"bateria\":%d,\"carregando\":%s,\"livre\":%lld,\"total\":%lld,", nivel,
         carregando() ? "true" : "false", livre, total);
    if (sis.raiz) {
        opcao_bios(opcao, sizeof(opcao));
        tput(&b, "\"bios\":{\"estado\":\"%s\",\"opcao\":", estado_bios());
        tstr(&b, opcao);
        tput(&b, "},");
    }
    ajustes_json(&b);
    tput(&b, "}");
    return json(conn, &b);
}

// --------------------------------------------------------- pagina instalavel

static int arquivo_web(struct mg_connection *conn, const char *nome, const char *tipo)
{
    char caminho[MAX_CAMINHO + 64];
    snprintf(caminho, sizeof(caminho), "%s/%s", sis.web, nome);
    if (!existe(caminho))
        return erro(conn, 404, "Página não encontrada.");
    mg_send_mime_file2(conn, caminho, tipo, "Cache-Control: max-age=86400\r\n");
    return 200;
}

// ------------------------------------------------------------------ entrada

void rotas_sistema_iniciar(int argc, char **argv)
{
    for (int i = 1; i + 1 < argc; i++) {
        const char *k = argv[i], *v = argv[i + 1];
        if (strcmp(k, "--raiz") == 0)
            sis.raiz = v;
        else if (strcmp(k, "--estado") == 0)
            sis.estado = v;
        else if (strcmp(k, "--roms") == 0)
            sis.roms = v;
        else if (strcmp(k, "--web") == 0)
            sis.web = v;
    }
    if (!sis.raiz)
        return;
    // Sobra de uma sessao anterior (energia cortada, Conectar fechado no
    // meio): BIOS chegando.
    char bios[MAX_CAMINHO + 32];
    caminho_bios(bios, sizeof(bios), true);
    remove(bios);
}

int rotas_sistema(struct mg_connection *conn, bool autenticado)
{
    const struct mg_request_info *ri = mg_get_request_info(conn);
    const char *uri = ri->local_uri;
    bool get = strcmp(ri->request_method, "GET") == 0, post = strcmp(ri->request_method, "POST") == 0;

    // Pagina instalavel: publicos (o navegador os pede sem o cookie)
    if (get && strcmp(uri, "/manifest.webmanifest") == 0)
        return arquivo_web(conn, "manifest.webmanifest", "application/manifest+json");
    if (get && strcmp(uri, "/icone-192.png") == 0)
        return arquivo_web(conn, "icone-192.png", "image/png");
    if (get && strcmp(uri, "/icone-512.png") == 0)
        return arquivo_web(conn, "icone-512.png", "image/png");
    if (get && strcmp(uri, "/apple-touch-icon.png") == 0)
        return arquivo_web(conn, "apple-touch-icon.png", "image/png");

    if (strncmp(uri, "/api/sistema", 12) != 0 || (uri[12] != '\0' && uri[12] != '/'))
        return 0;
    if (!autenticado)
        return erro(conn, 401, "Digite o PIN que aparece no console.");
    if (get && strcmp(uri, "/api/sistema") == 0)
        return api_sistema(conn);
    if (post && strcmp(uri, "/api/sistema/ajustes") == 0)
        return api_ajustes(conn);
    if (!sis.raiz)
        return erro(conn, 404, "Indisponível neste console.");
    if (post && strcmp(uri, "/api/sistema/bios") == 0)
        return api_bios(conn);
    if (post && strcmp(uri, "/api/sistema/bios/remover") == 0)
        return api_bios_remover(conn);
    return erro(conn, 404, "Página não encontrada.");
}
