// Servidor da tela "Conectar celular" do insertOS.
//
// Roda so enquanto a tela esta aberta: o launcher o inicia (via
// insert_conectar.sh, que liga a rede antes) e o encerra com SIGTERM ao
// fechar a tela. Serve uma pagina para o navegador do celular: enviar e
// apagar jogos, trocar capa, baixar e repor saves, guardar a chave do
// SteamGridDB (as capas de la o proprio console busca, com Wi-Fi ligado; na
// rede do console nao ha internet), guardar redes Wi-Fi para a internet do
// console, ver e apagar as capturas de tela, baixar os registros num zip e
// acertar o relogio pela hora do celular. Nome de exibicao, ocultar, nota e
// manual, versoes do save e backup de todos os saves: rotas_biblioteca.c.
//
// Acesso: PIN de 6 digitos mostrado no console (o QR code ja o leva na URL).
// O PIN vale uma vez; a cada uso ou 5 erros vira outro. Quem acerta recebe
// um cookie de sessao que vale ate o servidor parar.
//
// O estado vai para o arquivo --status (chave=valor por linha), que o
// launcher le para mostrar o PIN e o que o celular fez: pin, celulares,
// seq, evento, enviando (arquivo chegando agora; vazio sem envio) e os
// contadores da sessao jogos, capas, saves e apagados.
//
// Uso: insertServidor --roms <pasta> --web <pasta> --fonte <otf> --estado <arq>
//        [--porta 80] [--recentes <arq>] [--chave <arq>] [--status <arq>]
//        [--res <res do launcher>] [--wifi <wpa_supplicant.conf>] [--fotos <pasta>]
//        [--logs <pasta>] [--log <arq>] [--fuso <arq .tz>] [--relogio] [--raiz <cartao>]
//
// --raiz liga as rotas do sistema (rotas_sistema.c): BIOS do GBA e atualizar
// o insertOS por um zip, que escrevem so dentro dela.
//
// --relogio deixa o servidor mudar o relogio do sistema (so no aparelho).
// Com INSERT_RELOGIO_ARQ=<arq> ele nunca mexe no relogio: so anota no
// arquivo o que faria (simulador e testes no PC).

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/rtc.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "biblioteca.h"
#include "civetweb.h"
#include "registro_servidor.h"
#include "rotas_biblioteca.h"
#include "rotas_sistema.h"
#include "servidor.h"

#define MAX_SESSOES 8
#define TAM_TOKEN 32             // hex de 16 bytes aleatorios
#define TENTATIVAS_PIN 5         // erros antes de trocar o PIN
#define MAX_ENVIO_ARQS 64        // arquivos por envio
#define MAX_ENVIOS 8             // envios ao mesmo tempo (o CivetWeb roda 4 threads)
#define MAX_REDES 32             // redes Wi-Fi listadas na pagina
#define MAX_CONF_WIFI (64 << 10) // wpa_supplicant.conf maior que isso: algo errado
#define MAX_FOTOS 1000           // o keymon numera ate _999 por nome
#define MAX_ZIP_ARQS 256
#define MAX_ZIP_TOTAL (20 << 20)    // diagnostico: 20 MB no maximo
#define MAX_ZIP_ARQ (4 << 20)       // por arquivo; maior que isso, so o final
#define DIFERENCA_RELOGIO_MS 120000 // so acerta o relogio com mais de 2 min de diferenca

servidor_cfg_t cfg = {.porta = "80"};

// Tudo que le ou muda a biblioteca, o PIN ou o status passa por esta trava:
// o CivetWeb atende cada pedido numa thread.
pthread_mutex_t trava = PTHREAD_MUTEX_INITIALIZER; // tambem em rotas_sistema.c
static char pin[7];
static int erros_pin;
static char sessoes[MAX_SESSOES][TAM_TOKEN + 1];
static int num_sessoes;
static char evento[256];
static int seq; // muda a cada alteracao na biblioteca: o launcher reescaneia ao fechar
feitos_t feitos;
// Envios em andamento: o status mostra o arquivo do mais recente (o launcher
// pede confirmacao para fechar a tela no meio de um envio)
static struct {
    bool ocupado;
    unsigned long ordem; // quando o arquivo atual comecou; o maior aparece no status
    char nome[MAX_NOME];
} envios[MAX_ENVIOS];
static unsigned long ordem_envio;
jogo_t jogos[MAX_JOGOS];
int num_jogos;
static volatile sig_atomic_t parar;

// --------------------------------------------------------------- utilidades

void aleatorio(unsigned char *buf, size_t n)
{
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0 || read(fd, buf, n) != (ssize_t)n) {
        fprintf(stderr, "insertServidor: sem /dev/urandom\n");
        exit(1);
    }
    close(fd);
}

static void novo_pin(void)
{
    unsigned char b[4];
    aleatorio(b, sizeof(b));
    unsigned v = ((unsigned)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]) % 1000000;
    snprintf(pin, sizeof(pin), "%06u", v);
    erros_pin = 0;
}

// Arquivo de status para o launcher. Temporario + rename: o launcher nunca
// le um arquivo pela metade.
void escrever_status(void)
{
    if (!cfg.status)
        return;
    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", cfg.status);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    const char *enviando = "";
    unsigned long ordem = 0;
    for (int i = 0; i < MAX_ENVIOS; i++)
        if (envios[i].ocupado && envios[i].nome[0] && envios[i].ordem >= ordem) {
            enviando = envios[i].nome;
            ordem = envios[i].ordem;
        }
    fprintf(f, "pin=%s\ncelulares=%d\nseq=%d\nevento=%s\nenviando=%s\n", pin, num_sessoes, seq, evento,
            enviando);
    fprintf(f, "jogos=%d\ncapas=%d\nsaves=%d\napagados=%d\n", feitos.jogos, feitos.capas, feitos.saves,
            feitos.apagados);
    fclose(f);
    rename(tmp, cfg.status);
}

// `muda`: a biblioteca mudou (jogos, capas ou saves) e o launcher reescaneia ao fechar.
void registrar_evento(bool muda, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(evento, sizeof(evento), fmt, ap);
    va_end(ap);
    for (char *c = evento; *c; c++)
        if (*c == '\n' || *c == '\r')
            *c = ' ';
    if (muda)
        seq++;
    reg_pedido_texto("nota", evento); // o que o console mostra, para o registro de uso
    escrever_status();
}

void reescanear(void)
{
    num_jogos = escanear_biblioteca(cfg.roms, jogos, MAX_JOGOS);
    carregar_capas(cfg.capas, jogos, num_jogos);
}

void bput(buf_t *b, const char *fmt, ...)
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

void bstr(buf_t *b, const char *s)
{
    bput(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\')
            bput(b, "\\%c", c);
        else if (c < 0x20)
            bput(b, "\\u%04x", c);
        else
            bput(b, "%c", c);
    }
    bput(b, "\"");
}

// ----------------------------------------------------------------- respostas

void responder(struct mg_connection *conn, int status, const char *tipo, const char *corpo, size_t n,
               const char *cookie)
{
    char tam[24];
    snprintf(tam, sizeof(tam), "%zu", n);
    mg_response_header_start(conn, status);
    mg_response_header_add(conn, "Content-Type", tipo, -1);
    mg_response_header_add(conn, "Content-Length", tam, -1);
    mg_response_header_add(conn, "Cache-Control", "no-store", -1);
    if (cookie)
        mg_response_header_add(conn, "Set-Cookie", cookie, -1);
    mg_response_header_send(conn);
    mg_write(conn, corpo, n);
}

int json(struct mg_connection *conn, buf_t *b)
{
    responder(conn, 200, "application/json; charset=utf-8", b->p ? b->p : "{}", b->p ? b->n : 2, NULL);
    free(b->p);
    return 200;
}

int ok(struct mg_connection *conn) { return responder(conn, 200, "application/json", "{}", 2, NULL), 200; }

// Erros vao como texto curto, em portugues: a pagina mostra como esta.
int erro(struct mg_connection *conn, int status, const char *msg)
{
    reg_pedido_texto("motivo", msg);
    responder(conn, status, "text/plain; charset=utf-8", msg, strlen(msg), NULL);
    return status;
}

// Valor de um campo do corpo (form-urlencoded) ou da query string.
// Ausente ou maior que `saida`: false (e `saida` vazio).
bool campo(const char *dados, const char *nome, char *saida, size_t n)
{
    *saida = '\0';
    return dados && mg_get_var(dados, strlen(dados), nome, saida, n) >= 0;
}

// Como campo(), mas distingue ausente (true, vazio) de grande demais (false).
bool campo_opcional(const char *dados, const char *nome, char *saida, size_t n)
{
    *saida = '\0';
    return !dados || mg_get_var(dados, strlen(dados), nome, saida, n) != -2;
}

bool ler_corpo(struct mg_connection *conn, char *buf, size_t n)
{
    size_t k = 0;
    int r;
    while (k + 1 < n && (r = mg_read(conn, buf + k, n - 1 - k)) > 0)
        k += r;
    buf[k] = '\0';
    return k + 1 < n; // corpo maior que o buffer: recusa
}

// ------------------------------------------------------------------- sessao

static bool autenticado(struct mg_connection *conn)
{
    const char *cookie = mg_get_header(conn, "Cookie");
    char token[TAM_TOKEN + 1];
    if (!cookie || mg_get_cookie(cookie, "insert", token, sizeof(token)) != TAM_TOKEN)
        return false;
    pthread_mutex_lock(&trava);
    bool achou = false;
    for (int i = 0; i < num_sessoes && !achou; i++)
        achou = strcmp(sessoes[i], token) == 0;
    pthread_mutex_unlock(&trava);
    return achou;
}

static int api_entrar(struct mg_connection *conn)
{
    char corpo[256], tentado[16] = "";
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "pin", tentado, sizeof(tentado)))
        return erro(conn, 400, "Digite o PIN.");

    pthread_mutex_lock(&trava);
    if (strcmp(tentado, pin) != 0) {
        bool trocou = ++erros_pin >= TENTATIVAS_PIN;
        if (trocou)
            novo_pin();
        escrever_status();
        pthread_mutex_unlock(&trava);
        return erro(conn, 403, trocou ? "PIN errado. O console mostra um PIN novo." : "PIN errado.");
    }
    unsigned char b[TAM_TOKEN / 2];
    aleatorio(b, sizeof(b));
    char token[TAM_TOKEN + 1];
    for (int i = 0; i < TAM_TOKEN / 2; i++)
        snprintf(token + i * 2, 3, "%02x", b[i]);
    // Sessoes cheias: a mais antiga sai
    if (num_sessoes == MAX_SESSOES)
        memmove(sessoes[0], sessoes[1], sizeof(sessoes[0]) * --num_sessoes);
    snprintf(sessoes[num_sessoes++], TAM_TOKEN + 1, "%s", token);
    novo_pin(); // vale uma vez
    registrar_evento(false, "Celular conectado");
    reg_pedido_int("celulares", num_sessoes);
    pthread_mutex_unlock(&trava);

    char cookie[96];
    snprintf(cookie, sizeof(cookie), "insert=%s; Path=/; HttpOnly; SameSite=Strict", token);
    responder(conn, 200, "application/json", "{}", 2, cookie);
    return 200;
}

// ---------------------------------------------------------------- biblioteca

// Caminho relativo a pasta de ROMs ("GB/Tetris.gb"), como a pagina identifica
// um jogo. Recusa ".." e partes ocultas, e so aceita jogos que existem.
int jogo_por_id(const char *id)
{
    if (!*id || id[0] == '/' || strstr(id, "/.") || id[0] == '.' || strstr(id, ".."))
        return -1;
    char caminho[MAX_CAMINHO];
    snprintf(caminho, sizeof(caminho), "%s/%s", cfg.roms, id);
    for (int i = 0; i < num_jogos; i++)
        if (strcmp(jogos[i].caminho, caminho) == 0)
            return i;
    return -1;
}

const char *id_do_jogo(const jogo_t *j) { return j->caminho + strlen(cfg.roms) + 1; }

long long tamanho(const char *caminho)
{
    struct stat st;
    return stat(caminho, &st) == 0 ? (long long)st.st_size : 0;
}

static void save_json(const char *tipo, const char *core, const char *arquivo, const char *caminho, void *dados)
{
    buf_t *b = dados;
    if (b->p[b->n - 1] != '[')
        bput(b, ",");
    bput(b, "{\"tipo\":");
    bstr(b, tipo);
    bput(b, ",\"core\":");
    bstr(b, core);
    bput(b, ",\"arquivo\":");
    bstr(b, arquivo);
    bput(b, ",\"tamanho\":%lld}", tamanho(caminho));
}

static int api_biblioteca(struct mg_connection *conn)
{
    buf_t b = {0};
    pthread_mutex_lock(&trava);
    reescanear();
    extras_iniciar(); // horas jogadas de todos, numa consulta so
    bput(&b, "{\"sistemas\":[");
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        bput(&b, "%s{\"chave\":", s ? "," : "");
        bstr(&b, SISTEMAS[s].chave);
        bput(&b, ",\"rotulo\":");
        bstr(&b, SISTEMAS[s].rotulo);
        bput(&b, ",\"jogos\":[");
        bool primeiro = true;
        for (int i = 0; i < num_jogos; i++) {
            const jogo_t *j = &jogos[i];
            if (j->sistema != (sistema_t)s)
                continue;
            char img[MAX_CAMINHO * 2];
            caminho_imagem(j->caminho, img, sizeof(img));
            bput(&b, "%s{\"id\":", primeiro ? "" : ",");
            bstr(&b, id_do_jogo(j));
            bput(&b, ",\"nome\":");
            bstr(&b, j->nome);
            bput(&b, ",\"arquivo\":");
            bstr(&b, strrchr(j->caminho, '/') + 1);
            bput(&b, ",\"tamanho\":%lld,\"capa\":\"%s\",\"imagem\":%s,\"saves\":[", tamanho(j->caminho),
                 CAPA_CHAVE[j->capa], existe(img) ? "true" : "false");
            listar_saves(j->caminho, save_json, &b);
            bput(&b, "]");
            extras_json(&b, j); // nome, oculto, horas, nota e manual
            bput(&b, "}");
            primeiro = false;
        }
        bput(&b, "]}");
    }
    bput(&b, "]}");
    pthread_mutex_unlock(&trava);
    return json(conn, &b);
}

static int api_apagar(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3], id[MAX_CAMINHO], saves[4] = "";
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)))
        return erro(conn, 400, "Pedido inválido.");
    campo(corpo, "saves", saves, sizeof(saves));

    pthread_mutex_lock(&trava);
    reescanear();
    int i = jogo_por_id(id);
    if (i < 0) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 404, "Jogo não encontrado.");
    }
    char nome[MAX_NOME];
    snprintf(nome, sizeof(nome), "%s", jogos[i].nome);
    apagar_arquivos_do_jogo(jogos[i].caminho, strcmp(saves, "1") == 0, cfg.recentes);
    reescanear();
    salvar_capas(cfg.capas, jogos, num_jogos); // tira a escolha de capa do jogo apagado
    feitos.apagados++;
    registrar_evento(true, "Apagado: %s", nome);
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

static int api_capa(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3], id[MAX_CAMINHO], capa[16];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)) ||
        !campo(corpo, "capa", capa, sizeof(capa)))
        return erro(conn, 400, "Pedido inválido.");
    int c = 0;
    while (c < NUM_CAPAS && strcmp(CAPA_CHAVE[c], capa) != 0)
        c++;
    if (c == NUM_CAPAS)
        return erro(conn, 400, "Capa inválida.");

    pthread_mutex_lock(&trava);
    reescanear();
    int i = jogo_por_id(id);
    if (i < 0) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 404, "Jogo não encontrado.");
    }
    jogos[i].capa = c;
    salvar_capas(cfg.capas, jogos, num_jogos);
    feitos.capas++;
    registrar_evento(true, "Capa: %s", jogos[i].nome);
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

// Imagem da capa para a pagina. fonte=cartao: a da pasta Imgs; fonte=jogo:
// o proprio .p8.png (a pagina recorta o label). Sem fonte, a primeira que
// existir, nessa ordem.
static int api_imagem_get(struct mg_connection *conn, const char *query)
{
    char id[MAX_CAMINHO], fonte[16] = "", caminho[MAX_CAMINHO * 2] = "";
    if (!campo(query, "jogo", id, sizeof(id)))
        return erro(conn, 400, "Pedido inválido.");
    campo(query, "fonte", fonte, sizeof(fonte));
    pthread_mutex_lock(&trava);
    reescanear();
    int i = jogo_por_id(id);
    if (i >= 0) {
        size_t n = strlen(jogos[i].caminho);
        bool p8png = n > 7 && strcasecmp(jogos[i].caminho + n - 7, ".p8.png") == 0;
        if (strcmp(fonte, "jogo") != 0)
            caminho_imagem(jogos[i].caminho, caminho, sizeof(caminho));
        if (strcmp(fonte, "cartao") != 0 && !existe(caminho) && p8png)
            snprintf(caminho, sizeof(caminho), "%s", jogos[i].caminho);
    }
    pthread_mutex_unlock(&trava);
    if (i < 0 || !existe(caminho))
        return erro(conn, 404, "Sem imagem.");
    mg_send_mime_file2(conn, caminho, "image/png", "Cache-Control: no-store\r\n");
    return 200;
}

// Tira a imagem da pasta Imgs. Se a capa escolhida era ela, volta a automatica.
static int api_imagem_remover(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3], id[MAX_CAMINHO];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)))
        return erro(conn, 400, "Pedido inválido.");
    pthread_mutex_lock(&trava);
    reescanear();
    int i = jogo_por_id(id);
    char img[MAX_CAMINHO * 2] = "";
    if (i >= 0)
        caminho_imagem(jogos[i].caminho, img, sizeof(img));
    if (i < 0 || !existe(img)) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 404, "Este jogo não tem imagem enviada.");
    }
    remove(img);
    if (jogos[i].capa == CAPA_CARTAO) {
        jogos[i].capa = CAPA_AUTO;
        salvar_capas(cfg.capas, jogos, num_jogos);
    }
    feitos.capas++;
    registrar_evento(true, "Imagem removida: %s", jogos[i].nome);
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

// Molde do cartucho do sistema (o mesmo do launcher), para a previa da capa.
static int api_cartucho(struct mg_connection *conn, const char *query)
{
    char sis[16], caminho[MAX_CAMINHO];
    if (!cfg.res || !campo(query, "sistema", sis, sizeof(sis)))
        return erro(conn, 404, "Sem molde.");
    for (int s = 0; s < NUM_SISTEMAS; s++)
        if (strcmp(sis, SISTEMAS[s].chave) == 0) {
            snprintf(caminho, sizeof(caminho), "%s/cartucho-%s.png", cfg.res, SISTEMAS[s].chave);
            mg_send_mime_file2(conn, caminho, "image/png", "Cache-Control: max-age=3600\r\n");
            return 200;
        }
    return erro(conn, 404, "Sem molde.");
}

// ------------------------------------------------------------------- envios
//
// Formularios multipart. Cada arquivo vai primeiro para ".<nome>.parcial" na
// pasta de destino (o launcher ignora ocultos) e so ganha o nome final quando
// chega inteiro.

typedef enum { ENVIO_JOGOS,
               ENVIO_IMAGEM,
               ENVIO_SAVE } envio_tipo_t;

typedef struct {
    envio_tipo_t tipo;
    jogo_t alvo;         // imagem e save: copia do jogo, para receber sem segurar a trava
    char core[MAX_NOME]; // save: pasta do core onde ele vai
    char msg_save[160];  // save recusado: o porque, com os tamanhos
    char final[MAX_ENVIO_ARQS][MAX_CAMINHO * 2 + 16];
    char parcial[MAX_ENVIO_ARQS][MAX_CAMINHO * 2 + 32];
    char nome[MAX_ENVIO_ARQS][MAX_NOME];
    const char *falha[MAX_ENVIO_ARQS];
    int n, recebidos;
    long long bytes; // dos recebidos (registro de uso)
    int vaga;        // posicao em `envios` (-1: sem vaga, nao aparece no status)
} envio_t;

bool nome_seguro(const char *nome)
{
    if (!*nome || nome[0] == '.' || strchr(nome, '/') || strchr(nome, '\\') || strlen(nome) >= MAX_NOME)
        return false;
    for (const char *c = nome; *c; c++)
        if ((unsigned char)*c < 0x20)
            return false;
    return true;
}

static void parcial_de(const char *final, char *saida, size_t n)
{
    const char *barra = strrchr(final, '/');
    snprintf(saida, n, "%.*s/.%s.parcial", (int)(barra - final), final, barra + 1);
}

// Vagas do status de envios para os modulos de rotas (receber() faz o mesmo
// por dentro). Com a trava.
int envio_ocupar(void)
{
    for (int v = 0; v < MAX_ENVIOS; v++)
        if (!envios[v].ocupado) {
            envios[v].ocupado = true;
            envios[v].nome[0] = '\0';
            return v;
        }
    return -1;
}

void envio_arquivo(int vaga, const char *nome)
{
    if (vaga < 0)
        return;
    envios[vaga].ordem = ++ordem_envio;
    snprintf(envios[vaga].nome, sizeof(envios[vaga].nome), "%s", nome);
    for (char *c = envios[vaga].nome; *c; c++)
        if (*c == '\n' || *c == '\r')
            *c = ' ';
    escrever_status();
}

void envio_liberar(int vaga)
{
    if (vaga < 0)
        return;
    envios[vaga].ocupado = false;
    escrever_status();
}

// Pasta de core de um save existente do jogo ("<prefixo>srm").
static void core_do_save(const char *tipo, const char *core, const char *arquivo, const char *caminho, void *dados)
{
    (void)caminho;
    envio_t *e = dados;
    size_t n = strlen(arquivo);
    if (strcmp(tipo, "saves") == 0 && n > 4 && strcmp(arquivo + n - 4, ".srm") == 0)
        snprintf(e->core, sizeof(e->core), "%s", core);
}

static const char *tamanho_legivel(long long n, char *saida, size_t m)
{
    if (n >= 1024)
        snprintf(saida, m, "%lld KB", n / 1024);
    else
        snprintf(saida, m, "%lld bytes", n);
    return saida;
}

// Confere se o save combina com o jogo. Um save e a memoria do cartucho crua,
// sem identificacao do jogo; o que da para conferir e o tamanho, que o jogo
// define:
// - GB/GBC: o cabecalho da ROM diz se o cartucho tem bateria (0x147) e o
//   tamanho da RAM (0x149); o Gambatte grava exatamente esse tamanho. Saves
//   de outros emuladores com o relogio no fim (ate 48 bytes) sao cortados.
// - GBA: o tipo de save aparece como texto na ROM (EEPROM_V, SRAM_V,
//   FLASH_V, FLASH512_V, FLASH1M_V). O gpSP grava sempre 128 KB, entao 128 KB
//   tambem vale.
// ROM curta demais para ter cabecalho (arquivo de teste): sem conferencia.
// Devolve NULL se ok ou a mensagem de recusa.
const char *validar_save(const jogo_t *j, const char *save, long long tam, char *msg, size_t n)
{
    FILE *f = fopen(j->caminho, "rb");
    if (!f)
        return NULL;
    char a[32], b[32];
    if (j->sistema == SIS_GB || j->sistema == SIS_GBC) {
        unsigned char h[0x150];
        size_t lido = fread(h, 1, sizeof(h), f);
        fclose(f);
        if (lido < sizeof(h))
            return NULL;
        static const unsigned char BATERIA[] = {0x03, 0x06, 0x09, 0x0D, 0x0F, 0x10, 0x13,
                                                0x1B, 0x1E, 0x22, 0xFC, 0xFE, 0xFF};
        bool bateria = memchr(BATERIA, h[0x147], sizeof(BATERIA)) != NULL;
        static const long long RAM[] = {0, 2048, 8192, 32768, 131072, 65536};
        long long esperado = h[0x147] == 0x05 || h[0x147] == 0x06 ? 512 : h[0x149] < 6 ? RAM[h[0x149]]
                                                                                       : 0;
        if (!bateria || esperado == 0)
            return "este jogo não grava saves no cartucho";
        if (tam > esperado && tam <= esperado + 48) {
            if (truncate(save, esperado) != 0)
                return "não deu para ajustar o save";
            return NULL;
        }
        if (tam != esperado) {
            snprintf(msg, n, "tamanho errado para este jogo: ele usa %s e o arquivo tem %s. É de outro jogo?",
                     tamanho_legivel(esperado, a, sizeof(a)), tamanho_legivel(tam, b, sizeof(b)));
            return msg;
        }
        return NULL;
    }
    if (j->sistema != SIS_GBA) {
        fclose(f);
        return NULL;
    }
    // GBA: procura o tipo de save no texto da ROM, em blocos com sobreposicao
    static const struct {
        const char *tag;
        long long tam[2];
    } TIPOS[] = {{"EEPROM_V", {512, 8192}}, {"SRAM_V", {32768, 0}}, {"SRAM_F_V", {32768, 0}}, {"FLASH_V", {65536, 0}}, {"FLASH512_V", {65536, 0}}, {"FLASH1M_V", {131072, 0}}};
    enum { BLOCO = 1 << 20,
           SOBRA = 16 };
    char *buf = malloc(BLOCO + SOBRA);
    int tipo = -1;
    size_t guardado = 0, lido, total = 0;
    while (buf && tipo < 0 && (lido = fread(buf + guardado, 1, BLOCO, f)) > 0) {
        size_t k = guardado + lido;
        total += lido;
        for (size_t t = 0; t < sizeof(TIPOS) / sizeof(TIPOS[0]) && tipo < 0; t++)
            if (memmem(buf, k, TIPOS[t].tag, strlen(TIPOS[t].tag)))
                tipo = t;
        guardado = k < SOBRA ? k : SOBRA;
        memmove(buf, buf + k - guardado, guardado);
    }
    free(buf);
    fclose(f);
    if (total < 0xC0) // sem cabecalho de GBA
        return NULL;
    if (tipo < 0)
        return "não encontrei o tipo de save deste jogo: ele parece não gravar saves";
    if (tam == 131072 || tam == TIPOS[tipo].tam[0] || tam == TIPOS[tipo].tam[1])
        return NULL;
    snprintf(msg, n, "tamanho errado para este jogo: ele usa %s e o arquivo tem %s. É de outro jogo?",
             tamanho_legivel(TIPOS[tipo].tam[1] ? TIPOS[tipo].tam[1] : TIPOS[tipo].tam[0], a, sizeof(a)),
             tamanho_legivel(tam, b, sizeof(b)));
    return msg;
}

static int envio_campo(const char *key, const char *filename, char *path, size_t pathlen, void *dados)
{
    (void)key;
    envio_t *e = dados;
    // imagem e save: um arquivo so
    if (!filename || !*filename || e->n == (e->tipo == ENVIO_JOGOS ? MAX_ENVIO_ARQS : 1))
        return MG_FORM_FIELD_STORAGE_SKIP;
    int k = e->n++;
    snprintf(e->nome[k], sizeof(e->nome[k]), "%s", filename);
    e->falha[k] = NULL;
    // Status: este arquivo esta chegando (mesmo recusado, os bytes dele ainda
    // vem pela conexao)
    if (e->vaga >= 0) {
        pthread_mutex_lock(&trava);
        envios[e->vaga].ordem = ++ordem_envio;
        snprintf(envios[e->vaga].nome, sizeof(envios[e->vaga].nome), "%s", filename);
        for (char *c = envios[e->vaga].nome; *c; c++)
            if (*c == '\n' || *c == '\r')
                *c = ' ';
        escrever_status();
        pthread_mutex_unlock(&trava);
    }

    if (e->tipo == ENVIO_JOGOS) {
        int s = sistema_por_extensao(filename);
        if (!nome_seguro(filename) || s < 0) {
            e->falha[k] = "não é um jogo de GB, GBC, GBA ou PICO-8";
            return MG_FORM_FIELD_STORAGE_SKIP;
        }
        char pasta[MAX_CAMINHO];
        snprintf(pasta, sizeof(pasta), "%s/%s", cfg.roms, SISTEMAS[s].pasta);
        mkdir(pasta, 0755);
        snprintf(e->final[k], sizeof(e->final[k]), "%s/%s", pasta, filename);
        if (existe(e->final[k])) {
            e->falha[k] = "já está no cartão";
            return MG_FORM_FIELD_STORAGE_SKIP;
        }
    }
    else if (e->tipo == ENVIO_IMAGEM) {
        // A pagina ja manda PNG reduzido; o nome vem do jogo, nao do arquivo
        caminho_imagem(e->alvo.caminho, e->final[k], sizeof(e->final[k]));
        char pasta[MAX_CAMINHO * 2];
        snprintf(pasta, sizeof(pasta), "%s", e->final[k]);
        *strrchr(pasta, '/') = '\0';
        mkdir(pasta, 0755);
    }
    else {
        // Save novo no core em uso (o do save que ja existe; no GBA o Onion
        // troca gpSP por mGBA em alguns jogos) ou no padrao do sistema. A
        // extensao vira .srm, a do RetroArch, seja qual for a do arquivo
        // (.sav de outros emuladores).
        const jogo_t *j = &e->alvo;
        char prefixo[MAX_CAMINHO], pasta[MAX_CAMINHO];
        prefixo_saves(j->caminho, prefixo, sizeof(prefixo));
        snprintf(e->core, sizeof(e->core), "%s", SISTEMAS[j->sistema].core);
        listar_saves(j->caminho, core_do_save, e);
        snprintf(pasta, sizeof(pasta), "%s/saves", pasta_saves());
        mkdir(pasta, 0755);
        snprintf(pasta, sizeof(pasta), "%s/saves/%s", pasta_saves(), e->core);
        mkdir(pasta, 0755);
        snprintf(e->final[k], sizeof(e->final[k]), "%s/%ssrm", pasta, prefixo);
    }
    parcial_de(e->final[k], e->parcial[k], sizeof(e->parcial[k]));
    snprintf(path, pathlen, "%s", e->parcial[k]);
    return MG_FORM_FIELD_STORAGE_STORE;
}

static int envio_valor(const char *key, const char *value, size_t n, void *dados)
{
    (void)key;
    (void)value;
    (void)n;
    (void)dados;
    return MG_FORM_FIELD_HANDLE_NEXT;
}

static int envio_guardado(const char *path, long long tam, void *dados)
{
    envio_t *e = dados;
    int k = e->n - 1;
    if (strcmp(path, e->parcial[k]) != 0)
        return MG_FORM_FIELD_HANDLE_NEXT;
    if (tam <= 0 || (e->tipo == ENVIO_SAVE && tam > MAX_SAVE_BYTES)) {
        e->falha[k] = tam <= 0 ? "arquivo vazio" : "grande demais para um save";
        remove(path);
        return MG_FORM_FIELD_HANDLE_NEXT;
    }
    if (e->tipo == ENVIO_SAVE) {
        e->falha[k] = validar_save(&e->alvo, path, tam, e->msg_save, sizeof(e->msg_save));
        if (e->falha[k]) {
            remove(path);
            return MG_FORM_FIELD_HANDLE_NEXT;
        }
        // O save atual vira a copia anterior (".bak"): da para desfazer. E
        // entra no historico de versoes, se ainda nao estava.
        historico_registrar(e->alvo.caminho);
        char bak[MAX_CAMINHO * 2 + 24];
        snprintf(bak, sizeof(bak), "%s.bak", e->final[k]);
        if (existe(e->final[k]))
            rename(e->final[k], bak);
    }
    if (rename(path, e->final[k]) != 0) {
        e->falha[k] = "não deu para gravar no cartão";
        remove(path);
    }
    else {
        e->recebidos++;
        e->bytes += tam;
    }
    return MG_FORM_FIELD_HANDLE_NEXT;
}

// Resposta: {"arquivos":[{"nome":..., "erro":... ou null}]}
static int responder_envio(struct mg_connection *conn, envio_t *e)
{
    buf_t b = {0};
    bput(&b, "{\"recebidos\":%d,\"arquivos\":[", e->recebidos);
    for (int k = 0; k < e->n; k++) {
        bput(&b, "%s{\"nome\":", k ? "," : "");
        bstr(&b, e->nome[k]);
        bput(&b, ",\"erro\":");
        if (e->falha[k])
            bstr(&b, e->falha[k]);
        else
            bput(&b, "null");
        bput(&b, "}");
    }
    bput(&b, "]}");
    return json(conn, &b);
}

// Registro de uso: quantos chegaram, quanto e por que algum ficou de fora
static void reg_envio(const envio_t *e)
{
    int falhas = 0;
    reg_pedido_int("arquivos", e->n);
    reg_pedido_int("recebidos", e->recebidos);
    reg_pedido_int("bytes", e->bytes);
    if (e->tipo != ENVIO_JOGOS)
        reg_pedido_texto("jogo", e->alvo.nome);
    for (int k = 0; k < e->n; k++)
        if (e->falha[k] && falhas++ == 0)
            reg_pedido_texto("motivo", e->falha[k]);
    reg_pedido_int("falhas", falhas);
    if (e->n == 0)
        reg_pedido_resultado("vazio");
    else if (e->recebidos == 0)
        reg_pedido_resultado("recusado");
    else if (falhas)
        reg_pedido_resultado("parcial");
}

static int receber(struct mg_connection *conn, envio_tipo_t tipo, const char *query)
{
    envio_t *e = calloc(1, sizeof(envio_t));
    e->tipo = tipo;

    if (tipo != ENVIO_JOGOS) {
        char id[MAX_CAMINHO] = "";
        campo(query, "jogo", id, sizeof(id));
        pthread_mutex_lock(&trava);
        reescanear();
        int i = jogo_por_id(id);
        if (i >= 0)
            e->alvo = jogos[i];
        pthread_mutex_unlock(&trava);
        if (i < 0) {
            free(e);
            return erro(conn, 404, "Jogo não encontrado.");
        }
    }
    // Vaga no status de envios; o nome entra em envio_campo
    pthread_mutex_lock(&trava);
    e->vaga = -1;
    for (int v = 0; v < MAX_ENVIOS && e->vaga < 0; v++)
        if (!envios[v].ocupado) {
            envios[v].ocupado = true;
            envios[v].nome[0] = '\0';
            e->vaga = v;
        }
    pthread_mutex_unlock(&trava);

    // Sem a trava: uma ROM de GBA leva dezenas de segundos para chegar
    struct mg_form_data_handler fdh = {envio_campo, envio_valor, envio_guardado, e};
    mg_handle_form_request(conn, &fdh);
    // Envio interrompido: sobra o .parcial do ultimo arquivo
    if (e->n > 0 && existe(e->parcial[e->n - 1])) {
        remove(e->parcial[e->n - 1]);
        if (!e->falha[e->n - 1])
            e->falha[e->n - 1] = "envio interrompido";
    }

    pthread_mutex_lock(&trava);
    // Fim do envio (completo, recusado ou conexao caida): sai do status
    if (e->vaga >= 0)
        envios[e->vaga].ocupado = false;
    if (e->recebidos > 0 && tipo == ENVIO_JOGOS) {
        feitos.jogos += e->recebidos;
        if (e->recebidos == 1) {
            for (int k = 0; k < e->n; k++)
                if (!e->falha[k])
                    registrar_evento(true, "Recebido: %s", e->nome[k]);
        }
        else
            registrar_evento(true, "Recebidos: %d jogos", e->recebidos);
    }
    else if (e->recebidos > 0 && tipo == ENVIO_IMAGEM) {
        reescanear();
        int i = jogo_por_id(id_do_jogo(&e->alvo));
        if (i >= 0) {
            jogos[i].capa = CAPA_CARTAO; // quem mandou a imagem quer ve-la no cartucho
            salvar_capas(cfg.capas, jogos, num_jogos);
        }
        feitos.capas++;
        registrar_evento(true, "Capa: %s", e->alvo.nome);
    }
    else if (e->recebidos > 0) {
        // Com savestate_auto_load o estado automatico entraria por cima do
        // save novo: sem ele, o jogo abre do save, como num console.
        afastar_estado_auto(e->alvo.caminho, e->core);
        historico_registrar(e->alvo.caminho);
        feitos.saves++;
        registrar_evento(true, "Save: %s", e->alvo.nome);
    }
    else if (e->vaga >= 0)
        escrever_status(); // nada recebido: so tira o `enviando`
    pthread_mutex_unlock(&trava);
    reg_envio(e);
    int r = responder_envio(conn, e);
    free(e);
    return r;
}

// ------------------------------------------------------------------- saves

static int api_save_get(struct mg_connection *conn, const char *query)
{
    char id[MAX_CAMINHO], tipo[16], core[MAX_NOME], arquivo[MAX_CAMINHO];
    if (!campo(query, "jogo", id, sizeof(id)) || !campo(query, "tipo", tipo, sizeof(tipo)) ||
        !campo(query, "core", core, sizeof(core)) || !campo(query, "arquivo", arquivo, sizeof(arquivo)))
        return erro(conn, 400, "Pedido inválido.");
    pthread_mutex_lock(&trava);
    reescanear();
    int i = jogo_por_id(id);
    char prefixo[MAX_CAMINHO] = "";
    if (i >= 0)
        prefixo_saves(jogos[i].caminho, prefixo, sizeof(prefixo));
    pthread_mutex_unlock(&trava);
    // So arquivos do proprio jogo, numa pasta de core, em saves ou states
    if (i < 0 || (strcmp(tipo, "saves") != 0 && strcmp(tipo, "states") != 0) || !nome_seguro(core) ||
        !nome_seguro(arquivo) || strncmp(arquivo, prefixo, strlen(prefixo)) != 0)
        return erro(conn, 404, "Save não encontrado.");
    char caminho[MAX_CAMINHO * 3], cabecalho[MAX_CAMINHO + 64];
    snprintf(caminho, sizeof(caminho), "%s/%s/%s/%s", pasta_saves(), tipo, core, arquivo);
    if (!existe(caminho))
        return erro(conn, 404, "Save não encontrado.");
    // O nome vem do cartao e passou por nome_seguro; aspas viram _
    for (char *c = arquivo; *c; c++)
        if (*c == '"')
            *c = '_';
    snprintf(cabecalho, sizeof(cabecalho), "Content-Disposition: attachment; filename=\"%s\"\r\n", arquivo);
    mg_send_mime_file2(conn, caminho, "application/octet-stream", cabecalho);
    return 200;
}

// Devolve a copia anterior do save (e do estado automatico) do jogo.
static void restaurar_um(const char *tipo, const char *core, const char *arquivo, const char *caminho, void *dados)
{
    (void)tipo;
    (void)core;
    size_t n = strlen(arquivo);
    if (n < 4 || strcmp(arquivo + n - 4, ".bak") != 0)
        return;
    char destino[MAX_CAMINHO * 3];
    snprintf(destino, sizeof(destino), "%.*s", (int)(strlen(caminho) - 4), caminho);
    if (rename(caminho, destino) == 0)
        (*(int *)dados)++;
}

static int api_save_restaurar(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3], id[MAX_CAMINHO];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)))
        return erro(conn, 400, "Pedido inválido.");
    pthread_mutex_lock(&trava);
    reescanear();
    int i = jogo_por_id(id), restaurados = 0;
    if (i >= 0)
        listar_saves(jogos[i].caminho, restaurar_um, &restaurados);
    if (restaurados > 0) {
        historico_registrar(jogos[i].caminho);
        feitos.saves++;
        registrar_evento(true, "Save restaurado: %s", jogos[i].nome);
    }
    pthread_mutex_unlock(&trava);
    return restaurados > 0 ? ok(conn) : erro(conn, 404, "Não há cópia anterior deste save.");
}

// --------------------------------------------------- chave do steamgriddb

static void chave_atual(char *saida, size_t n)
{
    *saida = '\0';
    FILE *f = cfg.chave ? fopen(cfg.chave, "r") : NULL;
    if (!f)
        return;
    if (fgets(saida, n, f))
        saida[strcspn(saida, "\r\n")] = '\0';
    fclose(f);
}

// So diz se ha chave: ela nunca volta inteira, so o final, para a pessoa
// reconhecer qual e.
static int api_sgdb_get(struct mg_connection *conn)
{
    char chave[128];
    chave_atual(chave, sizeof(chave));
    size_t n = strlen(chave);
    buf_t b = {0};
    bput(&b, "{\"final\":");
    bstr(&b, n >= 4 ? chave + n - 4 : "");
    bput(&b, "}");
    return json(conn, &b);
}

static int api_sgdb(struct mg_connection *conn)
{
    char corpo[512], chave[128] = "";
    if (!ler_corpo(conn, corpo, sizeof(corpo)))
        return erro(conn, 400, "Pedido inválido.");
    if (!campo_opcional(corpo, "chave", chave, sizeof(chave)))
        return erro(conn, 400, "Chave longa demais.");
    // A chave do SteamGridDB e hex de 32; aceita qualquer texto simples
    for (char *c = chave; *c; c++)
        if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '-' ||
              *c == '_'))
            return erro(conn, 400, "A chave tem só letras e números.");
    if (!cfg.chave)
        return erro(conn, 500, "Chave indisponível.");
    if (!*chave) {
        remove(cfg.chave);
        return ok(conn);
    }
    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", cfg.chave);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || dprintf(fd, "%s\n", chave) < 0) {
        if (fd >= 0)
            close(fd);
        return erro(conn, 500, "Não deu para salvar a chave.");
    }
    close(fd);
    rename(tmp, cfg.chave);
    pthread_mutex_lock(&trava);
    registrar_evento(false, "Chave do SteamGridDB salva");
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

// ---------------------------------------------------------------- registro
//
// O que muda o sistema (relogio, redes) fica registrado em --log, no mesmo
// formato do log.sh ("(programa) data hora: texto"), para o zip do
// diagnostico. Sempre ligado: sao poucas linhas por sessao.

static pthread_mutex_t trava_log = PTHREAD_MUTEX_INITIALIZER;
static int fuso_seg; // segundos a leste do UTC (do .tz), para a hora local

void hora_local(time_t t, struct tm *tm)
{
    time_t local = t + fuso_seg;
    gmtime_r(&local, tm);
}

void anotar(const char *fmt, ...)
{
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    for (char *c = msg; *c; c++)
        if (*c == '\n' || *c == '\r')
            *c = ' ';
    fprintf(stderr, "insertServidor: %s\n", msg);
    if (!cfg.log)
        return;
    pthread_mutex_lock(&trava_log);
    // Passou de 1 MB (nao deveria): recomeca
    FILE *f = fopen(cfg.log, tamanho(cfg.log) > (1 << 20) ? "w" : "a");
    if (f) {
        struct tm tm;
        char quando[32];
        hora_local(time(NULL), &tm);
        strftime(quando, sizeof(quando), "%Y-%m-%d %H:%M:%S", &tm);
        fprintf(f, "(insertServidor) %s: %s\n", quando, msg);
        fclose(f);
    }
    pthread_mutex_unlock(&trava_log);
}

// Grava `texto` em `caminho` por um temporario: quem le nunca ve o arquivo
// pela metade, e um corte de energia deixa o antigo inteiro.
bool gravar_arquivo(const char *caminho, const char *texto, size_t n, mode_t modo)
{
    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", caminho);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, modo);
    if (fd < 0)
        return false;
    bool ok = write(fd, texto, n) == (ssize_t)n && fsync(fd) == 0;
    close(fd);
    if (ok)
        ok = rename(tmp, caminho) == 0;
    if (!ok)
        remove(tmp);
    sync();
    return ok;
}

// Arquivo inteiro numa memoria nova (terminada em '\0'). Ausente: texto
// vazio. Maior que `max`: NULL.
char *ler_arquivo_todo(const char *caminho, size_t max)
{
    FILE *f = fopen(caminho, "rb");
    char *p = malloc(max + 2);
    size_t n = 0;
    if (f) {
        n = fread(p, 1, max + 1, f);
        fclose(f);
    }
    if (n > max) {
        free(p);
        return NULL;
    }
    p[n] = '\0';
    return p;
}

// ------------------------------------------------------------------ relogio
//
// Ao entrar, a pagina manda a hora do celular (ms desde 1970, UTC), o
// deslocamento do fuso em minutos a leste do UTC (Brasilia: -180) e o nome
// IANA ("America/Sao_Paulo", so para o registro). O console acerta o relogio
// (sistema e RTC) se a diferenca passar de 2 min e grava o fuso.
//
// O busybox do Miyoo nao tem zoneinfo: o Onion guarda o fuso como TZ POSIX
// em config/.tz ("UTC+03:00"), que o runtime.sh passa aos jogos e o launcher
// le. No POSIX o sinal e o contrario do de costume: "UTC+3" e 3 h a OESTE
// do UTC (hora local = UTC - 3). Fuso fixo, sem horario de verao: a proxima
// conexao acerta de novo. Com config/.manual_tz (fuso escolhido a mao no
// Onion) o fuso fica como esta.

// Segundos a leste do UTC de um TZ POSIX simples ("UTC", "UTC+3", "UTC-05:30").
static int fuso_de_posix(const char *tz)
{
    while ((*tz >= 'A' && *tz <= 'Z') || (*tz >= 'a' && *tz <= 'z'))
        tz++;
    int sinal = 1, h = 0, m = 0;
    if (*tz == '+' || *tz == '-')
        sinal = *tz++ == '-' ? -1 : 1;
    if (sscanf(tz, "%d:%d", &h, &m) < 1)
        return 0;
    return -sinal * (h * 3600 + m * 60); // POSIX: positivo e a oeste
}

static void posix_de_fuso(int minutos_leste, char *saida, size_t n)
{
    int a = abs(minutos_leste);
    if (minutos_leste == 0)
        snprintf(saida, n, "UTC");
    else // mesmo formato do Tweaks do Onion (network.h)
        snprintf(saida, n, "UTC%c%02d:%02d", minutos_leste > 0 ? '-' : '+', a / 60, a % 60);
}

static void fuso_atual(char *saida, size_t n)
{
    *saida = '\0';
    FILE *f = cfg.fuso ? fopen(cfg.fuso, "r") : NULL;
    if (!f)
        return;
    if (fgets(saida, n, f))
        saida[strcspn(saida, "\r\n")] = '\0';
    fclose(f);
}

// Arquivo ao lado do .tz (".manual_tz", ".tz_sync")
static void ao_lado_do_fuso(const char *nome, char *saida, size_t n)
{
    const char *barra = strrchr(cfg.fuso, '/');
    snprintf(saida, n, "%.*s%s", barra ? (int)(barra - cfg.fuso + 1) : 0, cfg.fuso, nome);
}

// RTC em UTC, como o app Clock do Onion (hwclock --utc -w)
static void gravar_rtc(time_t t)
{
    int fd = open("/dev/rtc0", O_WRONLY);
    if (fd < 0)
        return;
    struct tm tm;
    gmtime_r(&t, &tm);
    struct rtc_time r;
    memset(&r, 0, sizeof(r));
    r.tm_sec = tm.tm_sec;
    r.tm_min = tm.tm_min;
    r.tm_hour = tm.tm_hour;
    r.tm_mday = tm.tm_mday;
    r.tm_mon = tm.tm_mon;
    r.tm_year = tm.tm_year;
    if (ioctl(fd, RTC_SET_TIME, &r) != 0)
        anotar("Relogio: nao deu para gravar o RTC (%s)", strerror(errno));
    close(fd);
}

static int json_ajustado(struct mg_connection *conn, bool ajustado)
{
    const char *r = ajustado ? "{\"ajustado\":true}" : "{\"ajustado\":false}";
    responder(conn, 200, "application/json", r, strlen(r), NULL);
    return 200;
}

static int api_relogio(struct mg_connection *conn)
{
    char corpo[256], agora_txt[24], min_txt[8], iana[64];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "agora", agora_txt, sizeof(agora_txt)) ||
        !campo(corpo, "minutos", min_txt, sizeof(min_txt)))
        return erro(conn, 400, "Pedido inválido.");
    campo(corpo, "fuso", iana, sizeof(iana));
    for (char *c = iana; *c; c++) // so vai para o registro
        if (!((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '/' ||
              *c == '_' || *c == '-' || *c == '+'))
            *c = '?';
    char *fim;
    long long agora_ms = strtoll(agora_txt, &fim, 10);
    // De 2020 a 2100: fora disso o celular esta errado, nao o console
    if (*fim || agora_ms < 1577836800000LL || agora_ms > 4102444800000LL)
        return erro(conn, 400, "Hora inválida.");
    long minutos = strtol(min_txt, &fim, 10);
    if (*fim || !*min_txt || minutos < -14 * 60 || minutos > 14 * 60)
        return erro(conn, 400, "Fuso inválido.");
    if (!cfg.relogio && !cfg.relogio_arq)
        return json_ajustado(conn, false);

    pthread_mutex_lock(&trava);
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long long dif = agora_ms - ((long long)tv.tv_sec * 1000 + tv.tv_usec / 1000);
    bool hora = llabs(dif) > DIFERENCA_RELOGIO_MS;

    char tz[32], novo[16], manual[MAX_CAMINHO + 16] = "";
    fuso_atual(tz, sizeof(tz));
    posix_de_fuso((int)minutos, novo, sizeof(novo));
    if (cfg.fuso)
        ao_lado_do_fuso(".manual_tz", manual, sizeof(manual));
    bool fuso = cfg.fuso && !existe(manual) && fuso_de_posix(tz) != minutos * 60;

    FILE *arq = cfg.relogio_arq ? fopen(cfg.relogio_arq, "a") : NULL;
    if (hora) {
        time_t novo_s = (time_t)(agora_ms / 1000);
        if (cfg.relogio_arq) {
            // Modo de teste: nunca mexe no relogio do PC
            if (arq)
                fprintf(arq, "hora=%lld diferenca_ms=%lld\n", (long long)novo_s, dif);
        }
        else {
            struct timeval novo_tv = {.tv_sec = novo_s, .tv_usec = (agora_ms % 1000) * 1000};
            if (settimeofday(&novo_tv, NULL) == 0)
                gravar_rtc(novo_s);
            else {
                anotar("Relogio: nao deu para acertar (%s)", strerror(errno));
                hora = false;
            }
        }
    }
    if (fuso) {
        char texto[24], sync_tz[MAX_CAMINHO + 16];
        int n = snprintf(texto, sizeof(texto), "%s\n", novo);
        // .tz_sync: o fuso automatico, que o Tweaks devolve ao desligar o manual
        ao_lado_do_fuso(".tz_sync", sync_tz, sizeof(sync_tz));
        fuso = gravar_arquivo(cfg.fuso, texto, n, 0644);
        if (fuso) {
            gravar_arquivo(sync_tz, texto, n, 0644);
            fuso_seg = (int)minutos * 60;
        }
        if (arq)
            fprintf(arq, "fuso=%s iana=%s\n", novo, iana);
    }
    if (arq)
        fclose(arq);
    if (hora)
        anotar("Relogio acertado pelo celular: diferenca de %lld s", dif / 1000);
    if (fuso)
        anotar("Fuso do celular: %s (%s; antes: %s)", novo, iana, *tz ? tz : "sem fuso");
    if (hora || fuso)
        registrar_evento(false, "Relógio acertado");
    reg_pedido_int("diferenca_s", dif / 1000);
    reg_pedido_int("hora", hora);
    reg_pedido_int("fuso", fuso);
    pthread_mutex_unlock(&trava);
    return json_ajustado(conn, hora || fuso);
}

// --------------------------------------------------------------- redes wi-fi
//
// Redes que o console usa para ter internet (Ajustes > Wi-Fi no console).
// Mesmo arquivo e formato do insert_wifi.sh, que le e grava junto: blocos
// network={...} com o SSID em hex (qualquer byte, sem escapar nada),
// psk="<senha>" ou key_mgmt=NONE (rede aberta), e ctrl_interface no topo
// (sem ele o wpa_cli nao fala com o wpa_supplicant). SSID entre aspas (conf
// antigo) tambem vale, com os escapes do hexdesc() do script. A pagina so
// grava; quem conecta e o console, quando o Wi-Fi estiver ligado.

// Igual ao res/wpa_supplicant.reset, que o script copia quando o conf nao existe
#define CONF_WIFI_PADRAO "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n\n"

static bool espaco(char c) { return c == ' ' || c == '\t'; }

// A linha `ini`..`fim` (sem o '\n') comeca com `prefixo`, depois de espacos?
// Devolve o que vem depois ou NULL.
static const char *depois_de(const char *ini, const char *fim, const char *prefixo)
{
    while (ini < fim && espaco(*ini))
        ini++;
    size_t k = strlen(prefixo);
    return (size_t)(fim - ini) >= k && strncmp(ini, prefixo, k) == 0 ? ini + k : NULL;
}

static bool linha_vazia(const char *ini, const char *fim)
{
    while (ini < fim && (espaco(*ini) || *ini == '\r'))
        ini++;
    return ini == fim;
}

static void hex_de(const unsigned char *p, size_t n, char *saida, size_t m)
{
    size_t k = 0;
    for (size_t i = 0; i < n && k + 2 < m; i++)
        k += snprintf(saida + k, m - k, "%02x", p[i]);
    saida[k] = '\0';
}

// SSID em hex do valor de "ssid=" (`v`..`fim`), como o salvas_hex() do script
static void hex_do_ssid(const char *v, const char *fim, char *hex, size_t n)
{
    while (fim > v && (espaco(fim[-1]) || fim[-1] == '\r'))
        fim--;
    if (v == fim || *v != '"') {
        size_t k = 0;
        for (; v < fim && k + 1 < n; v++)
            hex[k++] = (*v >= 'A' && *v <= 'Z') ? *v + 32 : *v;
        hex[k] = '\0';
        return;
    }
    v++;
    if (fim > v && fim[-1] == '"')
        fim--;
    unsigned char bytes[128];
    size_t k = 0;
    for (; v < fim && k < sizeof(bytes); v++) {
        unsigned char c = *v;
        if (c == '\\' && v + 1 < fim) {
            c = *++v;
            if (c == 'x') {
                unsigned x = 0;
                sscanf(v + 1, "%2x", &x);
                bytes[k++] = x;
                v += fim - v > 2 ? 2 : fim - v - 1;
                continue;
            }
            static const char ESCAPES[] = "n\nr\rt\te\033"; // letra, byte
            const char *e = strchr(ESCAPES, c);
            if (c && e && (e - ESCAPES) % 2 == 0)
                c = e[1];
        }
        bytes[k++] = c;
    }
    hex_de(bytes, k, hex, n);
}

// Proxima linha de `*p`: `ini`..`fim` sem o '\n'. false no fim do texto.
static bool proxima_linha(const char **p, const char **ini, const char **fim)
{
    if (!**p)
        return false;
    *ini = *p;
    *fim = strchr(*p, '\n');
    if (!*fim)
        *fim = *p + strlen(*p);
    *p = **fim ? *fim + 1 : *fim;
    return true;
}

// Texto do conf sem os blocos network={...} do SSID `alvo` (hex), como o
// remover_do_conf() do script, inclusive nas linhas em branco. Devolve
// quantos blocos sairam.
static int conf_sem_rede(const char *texto, const char *alvo, buf_t *saida)
{
    const char *bloco = NULL, *ini, *fim;
    bool tira = false, vazia = false;
    int tirados = 0;
    bput(saida, "%s", "");
    while (proxima_linha(&texto, &ini, &fim)) {
        if (depois_de(ini, fim, "network={")) {
            bloco = ini;
            tira = false;
            continue;
        }
        if (bloco) {
            const char *v = depois_de(ini, fim, "ssid=");
            if (v) {
                char hex[160];
                hex_do_ssid(v, fim, hex, sizeof(hex));
                tira = tira || strcmp(hex, alvo) == 0;
            }
            if (depois_de(ini, fim, "}")) {
                if (!tira) {
                    bput(saida, "%.*s\n", (int)(fim - bloco), bloco);
                    vazia = false;
                }
                else
                    tirados++;
                bloco = NULL;
            }
            continue;
        }
        bool branca = linha_vazia(ini, fim);
        if (!(branca && vazia)) {
            bput(saida, "%.*s\n", (int)(fim - ini), ini);
            vazia = branca;
        }
    }
    return tirados;
}

static int api_redes_get(struct mg_connection *conn)
{
    if (!cfg.wifi)
        return erro(conn, 404, "Wi-Fi indisponível.");
    pthread_mutex_lock(&trava);
    char *texto = ler_arquivo_todo(cfg.wifi, MAX_CONF_WIFI);
    pthread_mutex_unlock(&trava);
    if (!texto)
        return erro(conn, 500, "O arquivo de redes do console está grande demais.");
    char vistas[MAX_REDES][80];
    int n = 0;
    buf_t b = {0};
    bput(&b, "{\"redes\":[");
    const char *p = texto, *ini, *fim;
    while (n < MAX_REDES && proxima_linha(&p, &ini, &fim)) {
        const char *v = depois_de(ini, fim, "ssid=");
        if (!v)
            continue;
        char hex[160];
        hex_do_ssid(v, fim, hex, sizeof(hex));
        size_t k = strlen(hex);
        bool repetida = false;
        for (int i = 0; i < n && !repetida; i++)
            repetida = strcmp(vistas[i], hex) == 0;
        if (repetida || k == 0 || k > 64 || k % 2 || strspn(hex, "0123456789abcdef") != k)
            continue;
        snprintf(vistas[n++], sizeof(vistas[0]), "%.64s", hex); // k <= 64
        char nome[40] = "";
        for (size_t i = 0; i < k / 2; i++) {
            unsigned x = 0;
            sscanf(hex + i * 2, "%2x", &x);
            nome[i] = x ? (char)x : '?';
        }
        bput(&b, "%s{\"id\":\"%s\",\"nome\":", n > 1 ? "," : "", hex);
        bstr(&b, nome);
        bput(&b, "}");
    }
    bput(&b, "]}");
    free(texto);
    return json(conn, &b);
}

// Nome: 1 a 32 bytes, sem caracteres de controle. Senha: 8 a 63 caracteres
// ASCII visiveis ou espaco (a frase do WPA), ou vazia (rede aberta).
static const char *validar_rede(const char *nome, const char *senha)
{
    size_t n = strlen(nome), s = strlen(senha);
    if (n < 1 || n > 32)
        return "O nome da rede tem de 1 a 32 caracteres.";
    for (const char *c = nome; *c; c++)
        if ((unsigned char)*c < 0x20 || *c == 0x7f)
            return "O nome da rede tem um caractere inválido.";
    if (s && (s < 8 || s > 63))
        return "A senha do Wi-Fi tem de 8 a 63 caracteres (ou fica vazia, para rede aberta).";
    for (const char *c = senha; *c; c++)
        if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7e)
            return "A senha do Wi-Fi só aceita letras sem acento, números, espaço e símbolos.";
    return NULL;
}

// Grava o conf sem os blocos de `alvo` e, com `adicionar`, a rede no fim,
// como o gravar_rede() do script. Devolve os blocos tirados ou -1 se falhou.
static int gravar_conf_wifi(const char *texto, const char *alvo, const char *senha, bool adicionar)
{
    if (!*texto)
        texto = CONF_WIFI_PADRAO;
    buf_t b = {0};
    // Sem ctrl_interface o wpa_cli nao fala: como o garantir_conf() do script
    bool tem_ctrl = strncmp(texto, "ctrl_interface=", 15) == 0 || strstr(texto, "\nctrl_interface=");
    bput(&b, "%s", tem_ctrl ? "" : "ctrl_interface=/var/run/wpa_supplicant\n");
    buf_t resto = {0};
    int tirados = conf_sem_rede(texto, alvo, &resto);
    bput(&b, "%s", resto.p);
    free(resto.p);
    if (adicionar) {
        bput(&b, "\nnetwork={\n\tssid=%s\n", alvo);
        if (*senha)
            bput(&b, "\tpsk=\"%s\"\n", senha);
        else
            bput(&b, "\tkey_mgmt=NONE\n");
        bput(&b, "}\n");
    }
    bool ok = gravar_arquivo(cfg.wifi, b.p, b.n, 0600);
    free(b.p);
    return ok ? tirados : -1;
}

static int api_redes(struct mg_connection *conn)
{
    char corpo[512], nome[64], senha[96];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "nome", nome, sizeof(nome)) || !*nome)
        return erro(conn, 400, "Digite o nome da rede.");
    if (!campo_opcional(corpo, "senha", senha, sizeof(senha)))
        return erro(conn, 400, "A senha do Wi-Fi tem de 8 a 63 caracteres (ou fica vazia, para rede aberta).");
    const char *msg = validar_rede(nome, senha);
    if (msg)
        return erro(conn, 400, msg);
    if (!cfg.wifi)
        return erro(conn, 404, "Wi-Fi indisponível.");
    char alvo[80];
    hex_de((const unsigned char *)nome, strlen(nome), alvo, sizeof(alvo));

    pthread_mutex_lock(&trava);
    char *texto = ler_arquivo_todo(cfg.wifi, MAX_CONF_WIFI);
    int tirados = texto ? gravar_conf_wifi(texto, alvo, senha, true) : -1;
    free(texto);
    if (tirados >= 0) {
        anotar("Wi-Fi: rede \"%s\" %s pelo celular", nome, tirados ? "atualizada" : "salva");
        registrar_evento(false, "Rede salva: %s", nome);
    }
    pthread_mutex_unlock(&trava);
    if (tirados < 0)
        return erro(conn, 500, "Não deu para salvar a rede.");
    const char *r = tirados ? "{\"atualizada\":true}" : "{\"atualizada\":false}";
    responder(conn, 200, "application/json", r, strlen(r), NULL);
    return 200;
}

static int api_redes_esquecer(struct mg_connection *conn)
{
    char corpo[256], alvo[80];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "id", alvo, sizeof(alvo)) || !*alvo ||
        strspn(alvo, "0123456789abcdef") != strlen(alvo))
        return erro(conn, 400, "Pedido inválido.");
    if (!cfg.wifi)
        return erro(conn, 404, "Wi-Fi indisponível.");
    pthread_mutex_lock(&trava);
    char *texto = ler_arquivo_todo(cfg.wifi, MAX_CONF_WIFI);
    int tirados = 0;
    if (texto) {
        buf_t teste = {0};
        tirados = conf_sem_rede(texto, alvo, &teste);
        free(teste.p);
        if (tirados > 0)
            tirados = gravar_conf_wifi(texto, alvo, "", false);
    }
    free(texto);
    if (tirados > 0) {
        anotar("Wi-Fi: rede %s (hex) esquecida pelo celular", alvo);
        registrar_evento(false, "Rede esquecida");
    }
    pthread_mutex_unlock(&trava);
    if (tirados < 0)
        return erro(conn, 500, "Não deu para esquecer a rede.");
    if (tirados == 0)
        return erro(conn, 404, "Rede não encontrada.");
    return ok(conn);
}

// -------------------------------------------------------------------- fotos
//
// Capturas de tela do keymon (MENU + R1): PNG em --fotos, "<jogo>_000.png".
// So arquivos .png da propria pasta, sem subpastas nem ocultos.

typedef struct {
    char nome[MAX_NOME];
    long long tamanho, data;
} foto_t;

static bool caminho_da_foto(const char *nome, char *caminho, size_t n)
{
    size_t k = strlen(nome);
    if (!cfg.fotos || !nome_seguro(nome) || k < 5 || strcasecmp(nome + k - 4, ".png") != 0)
        return false;
    snprintf(caminho, n, "%s/%s", cfg.fotos, nome);
    struct stat st;
    return lstat(caminho, &st) == 0 && S_ISREG(st.st_mode);
}

static int mais_nova(const void *a, const void *b)
{
    const foto_t *x = a, *y = b;
    if (x->data != y->data)
        return x->data < y->data ? 1 : -1;
    return strcmp(y->nome, x->nome);
}

static int api_fotos(struct mg_connection *conn)
{
    foto_t *fotos = calloc(MAX_FOTOS, sizeof(foto_t));
    int n = 0;
    DIR *d = cfg.fotos ? opendir(cfg.fotos) : NULL;
    struct dirent *e;
    while (d && n < MAX_FOTOS && (e = readdir(d))) {
        char caminho[MAX_CAMINHO * 2];
        struct stat st;
        if (!caminho_da_foto(e->d_name, caminho, sizeof(caminho)) || stat(caminho, &st) != 0)
            continue;
        snprintf(fotos[n].nome, sizeof(fotos[n].nome), "%.*s", MAX_NOME - 1, e->d_name); // nome_seguro: cabe
        fotos[n].tamanho = st.st_size;
        fotos[n].data = st.st_mtime;
        n++;
    }
    if (d)
        closedir(d);
    qsort(fotos, n, sizeof(foto_t), mais_nova);
    buf_t b = {0};
    bput(&b, "{\"fotos\":[");
    for (int i = 0; i < n; i++) {
        bput(&b, "%s{\"nome\":", i ? "," : "");
        bstr(&b, fotos[i].nome);
        bput(&b, ",\"tamanho\":%lld,\"data\":%lld}", fotos[i].tamanho, fotos[i].data);
    }
    bput(&b, "]}");
    free(fotos);
    return json(conn, &b);
}

// ?nome=<arquivo>; com baixar=1 vai como anexo (Content-Disposition).
static int api_foto_get(struct mg_connection *conn, const char *query)
{
    char nome[MAX_NOME], baixar[4] = "", caminho[MAX_CAMINHO * 2], cabecalho[MAX_NOME + 64] = "";
    if (!campo(query, "nome", nome, sizeof(nome)) || !nome_seguro(nome))
        return erro(conn, 400, "Pedido inválido.");
    if (!caminho_da_foto(nome, caminho, sizeof(caminho)))
        return erro(conn, 404, "Foto não encontrada.");
    campo(query, "baixar", baixar, sizeof(baixar));
    if (strcmp(baixar, "1") == 0) {
        for (char *c = nome; *c; c++)
            if (*c == '"')
                *c = '_';
        snprintf(cabecalho, sizeof(cabecalho), "Content-Disposition: attachment; filename=\"%s\"\r\n", nome);
    }
    mg_send_mime_file2(conn, caminho, "image/png", cabecalho);
    return 200;
}

static int api_foto_apagar(struct mg_connection *conn)
{
    char corpo[MAX_NOME * 3 + 16], nome[MAX_NOME], caminho[MAX_CAMINHO * 2];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "nome", nome, sizeof(nome)) || !nome_seguro(nome))
        return erro(conn, 400, "Pedido inválido.");
    if (!caminho_da_foto(nome, caminho, sizeof(caminho)))
        return erro(conn, 404, "Foto não encontrada.");
    if (remove(caminho) != 0)
        return erro(conn, 500, "Não deu para apagar a foto.");
    sync();
    pthread_mutex_lock(&trava);
    registrar_evento(false, "Foto apagada");
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

// -------------------------------------------------------------- diagnostico
//
// Zip com logs/diagnostico.txt (o resumo que o boot grava) e a pasta de
// registros (.tmp_update/logs), para mandar a quem ajuda. Gerado aqui mesmo,
// sem compressao (metodo "stored", como o PNG do launcher) e em streaming:
// uma passada calcula o CRC32 de cada arquivo, outra envia. Limites: 4 MB por
// arquivo (maior que isso vai so o final, a parte mais recente) e 20 MB no
// total (os mais recentes primeiro). O LEIAME.txt do zip conta o que foi
// cortado ou ficou de fora. O backup dos saves (rotas_biblioteca.c) usa o
// mesmo zip_transmitir.

static uint32_t crc_tabela[256];
static pthread_once_t crc_uma_vez = PTHREAD_ONCE_INIT;

static void crc_iniciar(void)
{
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++)
            c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_tabela[i] = c;
    }
}

uint32_t crc_somar(uint32_t crc, const unsigned char *p, size_t n)
{
    pthread_once(&crc_uma_vez, crc_iniciar);
    crc = ~crc;
    while (n--)
        crc = crc_tabela[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

static void zip_coletar(const char *pasta, const char *prefixo, int profundidade, zip_item_t *itens, int *n)
{
    DIR *d = opendir(pasta);
    if (!d)
        return;
    struct dirent *e;
    while (*n < MAX_ZIP_ARQS && (e = readdir(d))) {
        if (e->d_name[0] == '.')
            continue;
        char caminho[MAX_CAMINHO * 2], nome[MAX_CAMINHO];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        snprintf(nome, sizeof(nome), "%s/%s", prefixo, e->d_name);
        struct stat st;
        if (lstat(caminho, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode) && profundidade > 0)
            zip_coletar(caminho, nome, profundidade - 1, itens, n);
        // diagnostico.txt ja vai na raiz do zip
        else if (S_ISREG(st.st_mode) && strcmp(nome, "logs/diagnostico.txt") != 0) {
            zip_item_t *z = &itens[(*n)++];
            snprintf(z->caminho, sizeof(z->caminho), "%s", caminho);
            snprintf(z->nome, sizeof(z->nome), "%s", nome);
            z->inteiro = st.st_size;
            z->mtime = st.st_mtime;
        }
    }
    closedir(d);
}

static int mais_recente(const void *a, const void *b)
{
    const zip_item_t *x = a, *y = b;
    if (x->mtime != y->mtime)
        return x->mtime < y->mtime ? 1 : -1;
    return strcmp(x->nome, y->nome);
}

void dos_hora(long long t, uint16_t *hora, uint16_t *data)
{
    struct tm tm;
    hora_local((time_t)t, &tm);
    if (tm.tm_year < 80) { // o zip comeca em 1980
        *hora = 0;
        *data = 1 << 5 | 1;
        return;
    }
    *hora = tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec / 2;
    *data = (tm.tm_year - 80) << 9 | (tm.tm_mon + 1) << 5 | tm.tm_mday;
}

static unsigned char *le16(unsigned char *p, unsigned v)
{
    p[0] = v & 0xFF;
    p[1] = v >> 8 & 0xFF;
    return p + 2;
}

static unsigned char *le32(unsigned char *p, uint32_t v) { return le16(le16(p, v & 0xFFFF), v >> 16); }

// Cabecalho local (central = false) ou da lista central do zip
static size_t zip_cabecalho(unsigned char *p, const zip_item_t *z, bool central)
{
    size_t k = strlen(z->nome);
    unsigned char *q = le32(p, central ? 0x02014b50 : 0x04034b50);
    if (central)
        q = le16(q, 3 << 8 | 20); // feito no Unix, versao 2.0
    q = le16(q, 10);              // versao minima: 1.0 (stored)
    q = le16(q, 1 << 11);         // nomes em UTF-8
    q = le16(q, 0);               // stored
    q = le16(q, z->hora);
    q = le16(q, z->data);
    q = le32(q, z->crc);
    q = le32(q, (uint32_t)z->tam);
    q = le32(q, (uint32_t)z->tam);
    q = le16(q, k);
    q = le16(q, 0); // extra
    if (central) {
        q = le16(q, 0);              // comentario
        q = le16(q, 0);              // disco
        q = le16(q, 0);              // atributos internos
        q = le32(q, 0100644u << 16); // -rw-r--r--
        q = le32(q, (uint32_t)z->deslocamento);
    }
    memcpy(q, z->nome, k);
    return q - p + k;
}

static bool zip_enviar(struct mg_connection *conn, const void *p, size_t n)
{
    return n == 0 || mg_write(conn, p, n) == (int)n;
}

// CRC32 de `tam` bytes a partir de `inicio`; devolve quantos deu para ler
long long crc_do_arquivo(zip_item_t *z)
{
    FILE *f = fopen(z->caminho, "rb");
    unsigned char buf[16384];
    long long lido = 0;
    if (f && fseeko(f, z->inicio, SEEK_SET) == 0)
        while (lido < z->tam) {
            long long falta = z->tam - lido;
            size_t k = fread(buf, 1, falta < (long long)sizeof(buf) ? (size_t)falta : sizeof(buf), f);
            if (k == 0)
                break;
            z->crc = crc_somar(z->crc, buf, k);
            lido += k;
        }
    if (f)
        fclose(f);
    return lido;
}

static int api_diagnostico(struct mg_connection *conn)
{
    pthread_once(&crc_uma_vez, crc_iniciar);
    zip_item_t *itens = calloc(MAX_ZIP_ARQS + 2, sizeof(zip_item_t));
    int n = 0;
    if (cfg.logs) {
        char diag[MAX_CAMINHO * 2];
        struct stat st;
        snprintf(diag, sizeof(diag), "%s/diagnostico.txt", cfg.logs);
        if (lstat(diag, &st) == 0 && S_ISREG(st.st_mode)) {
            snprintf(itens[0].caminho, sizeof(itens[0].caminho), "%s", diag);
            snprintf(itens[0].nome, sizeof(itens[0].nome), "diagnostico.txt");
            itens[0].inteiro = st.st_size;
            itens[0].mtime = st.st_mtime;
            n = 1;
        }
        int antes = n;
        zip_coletar(cfg.logs, "logs", 2, itens, &n);
        qsort(itens + antes, n - antes, sizeof(zip_item_t), mais_recente);
    }

    // Orcamento: diagnostico.txt primeiro, depois os registros mais recentes
    buf_t leia = {0};
    long long resta = MAX_ZIP_TOTAL;
    struct tm agora;
    hora_local(time(NULL), &agora);
    char quando[32];
    strftime(quando, sizeof(quando), "%Y-%m-%d %H:%M", &agora);
    bput(&leia, "Diagnóstico do insertOS\nGerado em %s (hora do console).\n", quando);
    if (n == 0)
        bput(&leia, "\nNenhum registro encontrado no console.\n");
    bool cortou = false, faltou = false;
    int m = 0;
    for (int i = 0; i < n; i++) {
        zip_item_t *z = &itens[i];
        z->tam = z->inteiro < MAX_ZIP_ARQ ? z->inteiro : MAX_ZIP_ARQ;
        if (z->tam > resta)
            z->tam = resta;
        z->inicio = z->inteiro - z->tam;
        if (z->tam == 0 && z->inteiro > 0) {
            bput(&leia, "%s  %s\n", faltou ? "" : "\nFicaram de fora (limite de 20 MB no total):\n", z->nome);
            faltou = true;
            continue;
        }
        z->tam = crc_do_arquivo(z); // encolheu no meio: vai o que deu para ler
        resta -= z->tam;
        if (z->tam < z->inteiro)
            cortou = true;
        dos_hora(z->mtime, &z->hora, &z->data);
        itens[m++] = *z;
    }
    n = m;
    if (cortou) {
        bput(&leia, "\nArquivos com mais de 4 MB vão só com o final (a parte mais recente):\n");
        for (int i = 0; i < n; i++)
            if (itens[i].tam < itens[i].inteiro)
                bput(&leia, "  %s (%lld KB de %lld KB)\n", itens[i].nome, itens[i].tam / 1024, itens[i].inteiro / 1024);
    }
    zip_item_t *leiame = &itens[n++];
    snprintf(leiame->nome, sizeof(leiame->nome), "LEIAME.txt");
    leiame->tam = leia.n;
    leiame->memoria = leia.p;
    leiame->crc = crc_somar(0, (const unsigned char *)leia.p, leia.n);
    dos_hora(time(NULL), &leiame->hora, &leiame->data);

    char nome_zip[64];
    strftime(nome_zip, sizeof(nome_zip), "insertOS-diagnostico-%Y-%m-%d-%H%M.zip", &agora);
    zip_transmitir(conn, itens, n, nome_zip);
    free(leia.p);
    free(itens);
    return 200;
}

// Manda o zip inteiro: cabecalhos locais com os dados, lista central e fim.
// Cada item vai com exatamente z->tam bytes (o Content-Length ja foi): se o
// arquivo encolheu, o resto vai com zeros.
void zip_transmitir(struct mg_connection *conn, zip_item_t *itens, int n, const char *nome_zip)
{
    long long total = 0, central = 0;
    for (int i = 0; i < n; i++) {
        itens[i].deslocamento = total;
        total += 30 + strlen(itens[i].nome) + itens[i].tam;
        central += 46 + strlen(itens[i].nome);
    }
    long long inicio_central = total;
    total += central + 22;

    char tam[24], disp[MAX_NOME + 32];
    snprintf(tam, sizeof(tam), "%lld", total);
    snprintf(disp, sizeof(disp), "attachment; filename=\"%s\"", nome_zip);
    mg_response_header_start(conn, 200);
    mg_response_header_add(conn, "Content-Type", "application/zip", -1);
    mg_response_header_add(conn, "Content-Length", tam, -1);
    mg_response_header_add(conn, "Content-Disposition", disp, -1);
    mg_response_header_add(conn, "Cache-Control", "no-store", -1);
    mg_response_header_send(conn);

    unsigned char cab[46 + MAX_CAMINHO], buf[16384];
    bool ok = true;
    for (int i = 0; i < n && ok; i++) {
        zip_item_t *z = &itens[i];
        ok = zip_enviar(conn, cab, zip_cabecalho(cab, z, false));
        if (z->memoria) {
            ok = ok && zip_enviar(conn, z->memoria, z->tam);
            continue;
        }
        FILE *f = fopen(z->caminho, "rb");
        if (f && fseeko(f, z->inicio, SEEK_SET) != 0) {
            fclose(f);
            f = NULL;
        }
        for (long long enviado = 0; ok && enviado < z->tam;) {
            long long falta = z->tam - enviado;
            size_t k = falta < (long long)sizeof(buf) ? (size_t)falta : sizeof(buf);
            size_t lido = f ? fread(buf, 1, k, f) : 0;
            memset(buf + lido, 0, k - lido);
            ok = zip_enviar(conn, buf, k);
            enviado += k;
        }
        if (f)
            fclose(f);
    }
    for (int i = 0; i < n && ok; i++)
        ok = zip_enviar(conn, cab, zip_cabecalho(cab, &itens[i], true));
    if (ok) {
        unsigned char *q = le32(cab, 0x06054b50);
        q = le16(q, 0); // disco
        q = le16(q, 0); // disco da lista central
        q = le16(q, n);
        q = le16(q, n);
        q = le32(q, (uint32_t)central);
        q = le32(q, (uint32_t)inicio_central);
        q = le16(q, 0); // comentario
        zip_enviar(conn, cab, q - cab);
    }
}

// -------------------------------------------------------------------- rotas

static int rotear(struct mg_connection *conn, void *dados)
{
    (void)dados;
    const struct mg_request_info *ri = mg_get_request_info(conn);
    const char *uri = ri->local_uri, *query = ri->query_string;
    bool post = strcmp(ri->request_method, "POST") == 0, get = strcmp(ri->request_method, "GET") == 0;

    if (get && strcmp(uri, "/") == 0) {
        char pagina[MAX_CAMINHO];
        snprintf(pagina, sizeof(pagina), "%s/index.html", cfg.web);
        mg_send_mime_file2(conn, pagina, "text/html; charset=utf-8", "Cache-Control: no-store\r\n");
        return 200;
    }
    if (get && strcmp(uri, "/fonte.otf") == 0) {
        mg_send_mime_file2(conn, cfg.fonte, "font/otf", NULL);
        return 200;
    }
    if (post && strcmp(uri, "/api/entrar") == 0)
        return api_entrar(conn);
    int sistema = rotas_sistema(conn, autenticado(conn)); // estado, BIOS, atualizacao, ajustes, PWA
    if (sistema)
        return sistema;
    if (strncmp(uri, "/api/", 5) != 0)
        return erro(conn, 404, "Página não encontrada.");
    if (!autenticado(conn))
        return erro(conn, 401, "Digite o PIN que aparece no console.");
    int r = rotas_biblioteca(conn, ri->request_method, uri, query); // nome, nota, manual, versoes, backup
    if (r)
        return r;

    if (get && strcmp(uri, "/api/biblioteca") == 0)
        return api_biblioteca(conn);
    if (get && strcmp(uri, "/api/sgdb") == 0)
        return api_sgdb_get(conn);
    if (get && strcmp(uri, "/api/imagem") == 0)
        return api_imagem_get(conn, query);
    if (get && strcmp(uri, "/api/save") == 0)
        return api_save_get(conn, query);
    if (post && strcmp(uri, "/api/jogos") == 0)
        return receber(conn, ENVIO_JOGOS, query);
    if (post && strcmp(uri, "/api/imagem") == 0)
        return receber(conn, ENVIO_IMAGEM, query);
    if (post && strcmp(uri, "/api/save") == 0)
        return receber(conn, ENVIO_SAVE, query);
    if (post && strcmp(uri, "/api/apagar") == 0)
        return api_apagar(conn);
    if (post && strcmp(uri, "/api/imagem/remover") == 0)
        return api_imagem_remover(conn);
    if (post && strcmp(uri, "/api/save/restaurar") == 0)
        return api_save_restaurar(conn);
    if (get && strcmp(uri, "/api/cartucho") == 0)
        return api_cartucho(conn, query);
    if (post && strcmp(uri, "/api/capa") == 0)
        return api_capa(conn);
    if (post && strcmp(uri, "/api/sgdb") == 0)
        return api_sgdb(conn);
    if (post && strcmp(uri, "/api/relogio") == 0)
        return api_relogio(conn);
    if (get && strcmp(uri, "/api/redes") == 0)
        return api_redes_get(conn);
    if (post && strcmp(uri, "/api/redes") == 0)
        return api_redes(conn);
    if (post && strcmp(uri, "/api/redes/esquecer") == 0)
        return api_redes_esquecer(conn);
    if (get && strcmp(uri, "/api/fotos") == 0)
        return api_fotos(conn);
    if (get && strcmp(uri, "/api/foto") == 0)
        return api_foto_get(conn, query);
    if (post && strcmp(uri, "/api/foto/apagar") == 0)
        return api_foto_apagar(conn);
    if (get && strcmp(uri, "/api/diagnostico") == 0)
        return api_diagnostico(conn);
    return erro(conn, 404, "Página não encontrada.");
}

// Cada pedido passa pelo registro de uso (registro_servidor.c)
static int rotear_registrando(struct mg_connection *conn, void *dados)
{
    reg_pedido_comecar();
    int status = rotear(conn, dados);
    const struct mg_request_info *ri = mg_get_request_info(conn);
    reg_pedido_terminar(ri->request_method, ri->local_uri, status);
    return status;
}

// ---------------------------------------------------------------------- main

static void ao_sinal(int s)
{
    (void)s;
    parar = 1;
}

// Sobras de envios interrompidos numa sessao anterior (energia cortada etc.)
static void limpar_parciais(const char *pasta, int profundidade)
{
    DIR *d = opendir(pasta);
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        char caminho[MAX_CAMINHO];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        size_t n = strlen(e->d_name);
        struct stat st;
        if (lstat(caminho, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode) && e->d_name[0] != '.' && profundidade > 0)
            limpar_parciais(caminho, profundidade - 1);
        else if (S_ISREG(st.st_mode) && e->d_name[0] == '.' && n > 8 && strcmp(e->d_name + n - 8, ".parcial") == 0)
            remove(caminho);
    }
    closedir(d);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "--relogio") == 0) { // sem valor: tira da lista
            cfg.relogio = true;
            memmove(&argv[i], &argv[i + 1], (argc - i) * sizeof(char *));
            argc--;
            i--;
        }
    for (int i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
        if (strcmp(k, "--roms") == 0)
            cfg.roms = v;
        else if (strcmp(k, "--web") == 0)
            cfg.web = v;
        else if (strcmp(k, "--fonte") == 0)
            cfg.fonte = v;
        else if (strcmp(k, "--estado") == 0)
            cfg.estado = v;
        else if (strcmp(k, "--recentes") == 0)
            cfg.recentes = v;
        else if (strcmp(k, "--chave") == 0)
            cfg.chave = v;
        else if (strcmp(k, "--status") == 0)
            cfg.status = v;
        else if (strcmp(k, "--porta") == 0)
            cfg.porta = v;
        else if (strcmp(k, "--res") == 0)
            cfg.res = v;
        else if (strcmp(k, "--wifi") == 0)
            cfg.wifi = v;
        else if (strcmp(k, "--fotos") == 0)
            cfg.fotos = v;
        else if (strcmp(k, "--logs") == 0)
            cfg.logs = v;
        else if (strcmp(k, "--log") == 0)
            cfg.log = v;
        else if (strcmp(k, "--fuso") == 0)
            cfg.fuso = v;
    }
    if (!cfg.roms || !cfg.web || !cfg.fonte || !cfg.estado) {
        fprintf(stderr, "uso: %s --roms <pasta> --web <pasta> --fonte <otf> --estado <arq> [--porta 80] "
                        "[--recentes <arq>] [--chave <arq>] [--status <arq>] [--res <pasta>] [--wifi <conf>] "
                        "[--fotos <pasta>] [--logs <pasta>] [--log <arq>] [--fuso <arq>] [--relogio] [--raiz <pasta>]\n",
                argv[0]);
        return 2;
    }
    snprintf(cfg.capas, sizeof(cfg.capas), "%s.capas", cfg.estado);
    definir_raiz_roms(cfg.roms);
    rotas_biblioteca_iniciar();
    rotas_sistema_iniciar(argc, argv);
    // INSERT_RELOGIO_ARQ: o relogio do sistema nunca muda, so se anota o que
    // mudaria (vale mais que --relogio)
    cfg.relogio_arq = getenv("INSERT_RELOGIO_ARQ");
    if (cfg.relogio_arq && !*cfg.relogio_arq)
        cfg.relogio_arq = NULL;
    char tz[32];
    fuso_atual(tz, sizeof(tz));
    fuso_seg = fuso_de_posix(tz);

    signal(SIGTERM, ao_sinal);
    signal(SIGINT, ao_sinal);
    signal(SIGPIPE, SIG_IGN);

    limpar_parciais(cfg.roms, 3);
    novo_pin();
    escrever_status();

    // INSERT_LOG_ACESSO: um pedido por linha (metodo, caminho, status), para
    // depurar no simulador; no aparelho fica desligado.
    const char *log_acesso = getenv("INSERT_LOG_ACESSO");
    const char *opcoes[] = {"listening_ports",
                            cfg.porta,
                            "num_threads",
                            "4",
                            "request_timeout_ms",
                            "60000",
                            "enable_keep_alive",
                            "yes",
                            log_acesso ? "access_log_file" : NULL,
                            log_acesso,
                            NULL};
    mg_init_library(0);
    struct mg_callbacks cb;
    memset(&cb, 0, sizeof(cb));
    struct mg_context *ctx = mg_start(&cb, NULL, opcoes);
    if (!ctx) {
        fprintf(stderr, "insertServidor: nao deu para abrir a porta %s\n", cfg.porta);
        return 1;
    }
    mg_set_request_handler(ctx, "/", rotear_registrando, NULL);
    reg_servidor_aberto(cfg.porta);
    fprintf(stderr, "insertServidor: porta %s, PIN %s\n", cfg.porta, pin);

    while (!parar)
        usleep(200 * 1000);

    mg_stop(ctx);
    mg_exit_library();
    reg_servidor_fechado(feitos.jogos, feitos.capas, feitos.saves, feitos.apagados);
    if (cfg.status)
        remove(cfg.status);
    return 0;
}
