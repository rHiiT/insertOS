// Servidor da tela "Conectar celular" do OrangeOS.
//
// Roda so enquanto a tela esta aberta: o launcher o inicia (via
// orange_conectar.sh, que liga a rede antes) e o encerra com SIGTERM ao
// fechar a tela. Serve uma pagina para o navegador do celular: enviar e
// apagar jogos, trocar capa, baixar e repor saves, Wi-Fi de casa e chave do
// SteamGridDB.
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
// Uso: orangeServidor --roms <pasta> --web <pasta> --fonte <otf> --estado <arq>
//        [--porta 80] [--recentes <arq>] [--wifi <wpa_supplicant.conf>]
//        [--chave <arq>] [--status <arq>] [--ca <cacert.pem>] [--res <res do launcher>]

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "biblioteca.h"
#include "civetweb.h"

#define MAX_SESSOES 8
#define TAM_TOKEN 32             // hex de 16 bytes aleatorios
#define TENTATIVAS_PIN 5         // erros antes de trocar o PIN
#define MAX_ENVIO_ARQS 64        // arquivos por envio
#define MAX_SAVE_BYTES (1 << 20) // saves de GB/GBA tem ate 128 KiB; 1 MiB de folga
#define MAX_ENVIOS 8             // envios ao mesmo tempo (o CivetWeb roda 4 threads)

static struct {
    const char *roms, *web, *fonte, *estado, *recentes, *wifi, *chave, *status, *ca, *res;
    char capas[MAX_CAMINHO + 8];
    const char *porta;
} cfg = {.porta = "80"};

// Tudo que le ou muda a biblioteca, o PIN ou o status passa por esta trava:
// o CivetWeb atende cada pedido numa thread.
static pthread_mutex_t trava = PTHREAD_MUTEX_INITIALIZER;
static char pin[7];
static int erros_pin;
static char sessoes[MAX_SESSOES][TAM_TOKEN + 1];
static int num_sessoes;
static char evento[256];
static int seq; // muda a cada alteracao na biblioteca: o launcher reescaneia ao fechar
// Contadores da sessao, para o console mostrar quanto mudou
static struct {
    int jogos, capas, saves, apagados;
} feitos;
// Envios em andamento: o status mostra o arquivo do mais recente (o launcher
// pede confirmacao para fechar a tela no meio de um envio)
static struct {
    bool ocupado;
    unsigned long ordem; // quando o arquivo atual comecou; o maior aparece no status
    char nome[MAX_NOME];
} envios[MAX_ENVIOS];
static unsigned long ordem_envio;
static jogo_t jogos[MAX_JOGOS];
static int num_jogos;
static volatile sig_atomic_t parar;

// --------------------------------------------------------------- utilidades

static void aleatorio(unsigned char *buf, size_t n)
{
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0 || read(fd, buf, n) != (ssize_t)n) {
        fprintf(stderr, "orangeServidor: sem /dev/urandom\n");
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
static void escrever_status(void)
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
static void registrar_evento(bool muda, const char *fmt, ...)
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
    escrever_status();
}

static void reescanear(void)
{
    num_jogos = escanear(cfg.roms, 2, jogos, 0, MAX_JOGOS);
    carregar_capas(cfg.capas, jogos, num_jogos);
}

// Texto JSON numa memoria que cresce.
typedef struct {
    char *p;
    size_t n, cap;
} buf_t;

static void bput(buf_t *b, const char *fmt, ...)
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

static void bstr(buf_t *b, const char *s)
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

static void responder(struct mg_connection *conn, int status, const char *tipo, const char *corpo, size_t n,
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

static int json(struct mg_connection *conn, buf_t *b)
{
    responder(conn, 200, "application/json; charset=utf-8", b->p ? b->p : "{}", b->p ? b->n : 2, NULL);
    free(b->p);
    return 200;
}

static int ok(struct mg_connection *conn) { return responder(conn, 200, "application/json", "{}", 2, NULL), 200; }

// Erros vao como texto curto, em portugues: a pagina mostra como esta.
static int erro(struct mg_connection *conn, int status, const char *msg)
{
    responder(conn, status, "text/plain; charset=utf-8", msg, strlen(msg), NULL);
    return status;
}

// Valor de um campo do corpo (form-urlencoded) ou da query string.
// Ausente ou maior que `saida`: false (e `saida` vazio).
static bool campo(const char *dados, const char *nome, char *saida, size_t n)
{
    *saida = '\0';
    return dados && mg_get_var(dados, strlen(dados), nome, saida, n) >= 0;
}

// Como campo(), mas distingue ausente (true, vazio) de grande demais (false).
static bool campo_opcional(const char *dados, const char *nome, char *saida, size_t n)
{
    *saida = '\0';
    return !dados || mg_get_var(dados, strlen(dados), nome, saida, n) != -2;
}

static bool ler_corpo(struct mg_connection *conn, char *buf, size_t n)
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
    if (!cookie || mg_get_cookie(cookie, "orange", token, sizeof(token)) != TAM_TOKEN)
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
    pthread_mutex_unlock(&trava);

    char cookie[96];
    snprintf(cookie, sizeof(cookie), "orange=%s; Path=/; HttpOnly; SameSite=Strict", token);
    responder(conn, 200, "application/json", "{}", 2, cookie);
    return 200;
}

// ---------------------------------------------------------------- biblioteca

// Caminho relativo a pasta de ROMs ("GB/Tetris.gb"), como a pagina identifica
// um jogo. Recusa ".." e partes ocultas, e so aceita jogos que existem.
static int jogo_por_id(const char *id)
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

static const char *id_do_jogo(const jogo_t *j) { return j->caminho + strlen(cfg.roms) + 1; }

static long long tamanho(const char *caminho)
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
            bput(&b, "]}");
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
    int vaga; // posicao em `envios` (-1: sem vaga, nao aparece no status)
} envio_t;

static bool nome_seguro(const char *nome)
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
static const char *validar_save(const jogo_t *j, const char *save, long long tam, char *msg, size_t n)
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
        // O save atual vira a copia anterior (".bak"): da para desfazer
        char bak[MAX_CAMINHO * 2 + 24];
        snprintf(bak, sizeof(bak), "%s.bak", e->final[k]);
        if (existe(e->final[k]))
            rename(e->final[k], bak);
    }
    if (rename(path, e->final[k]) != 0) {
        e->falha[k] = "não deu para gravar no cartão";
        remove(path);
    }
    else
        e->recebidos++;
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
        char prefixo[MAX_CAMINHO], estado[MAX_CAMINHO * 2];
        prefixo_saves(e->alvo.caminho, prefixo, sizeof(prefixo));
        // O estado vira copia anterior junto com o save (restaurar devolve os dois).
        char bak[MAX_CAMINHO * 2 + 8];
        snprintf(estado, sizeof(estado), "%s/states/%s/%sstate.auto", pasta_saves(), e->core, prefixo);
        snprintf(bak, sizeof(bak), "%s.bak", estado);
        if (existe(estado))
            rename(estado, bak);
        else
            remove(bak); // a copia de estado antiga nao combina com o save anterior novo
        snprintf(estado, sizeof(estado), "%s/states/%s/%sstate.auto.png", pasta_saves(), e->core, prefixo);
        remove(estado);
        feitos.saves++;
        registrar_evento(true, "Save: %s", e->alvo.nome);
    }
    else if (e->vaga >= 0)
        escrever_status(); // nada recebido: so tira o `enviando`
    pthread_mutex_unlock(&trava);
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
        feitos.saves++;
        registrar_evento(true, "Save restaurado: %s", jogos[i].nome);
    }
    pthread_mutex_unlock(&trava);
    return restaurados > 0 ? ok(conn) : erro(conn, 404, "Não há cópia anterior deste save.");
}

// ------------------------------------------------------------------ ajustes

// SSID do wpa_supplicant.conf: entre aspas ou em hex (como gravamos).
static void ssid_atual(char *saida, size_t n)
{
    *saida = '\0';
    FILE *f = cfg.wifi ? fopen(cfg.wifi, "r") : NULL;
    if (!f)
        return;
    char linha[256];
    while (fgets(linha, sizeof(linha), f)) {
        char *p = linha;
        while (*p == ' ' || *p == '\t')
            p++;
        if (strncmp(p, "ssid=", 5) != 0)
            continue;
        p += 5;
        p[strcspn(p, "\r\n")] = '\0';
        if (*p == '"') {
            p++;
            char *fim = strrchr(p, '"');
            if (fim)
                *fim = '\0';
            snprintf(saida, n, "%s", p);
        }
        else {
            size_t k = 0;
            for (; p[0] && p[1] && k + 1 < n; p += 2) {
                unsigned v;
                if (sscanf(p, "%2x", &v) != 1)
                    break;
                saida[k++] = (char)v;
            }
            saida[k] = '\0';
        }
    }
    fclose(f);
}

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

static int api_ajustes(struct mg_connection *conn)
{
    char ssid[64], chave[128];
    ssid_atual(ssid, sizeof(ssid));
    chave_atual(chave, sizeof(chave));
    size_t n = strlen(chave);
    buf_t b = {0};
    bput(&b, "{\"wifi\":");
    bstr(&b, ssid);
    // A chave nunca volta inteira: so o final, para a pessoa reconhecer qual e
    bput(&b, ",\"sgdb\":");
    bstr(&b, n >= 4 ? chave + n - 4 : "");
    bput(&b, "}");
    return json(conn, &b);
}

static bool texto_valido(const char *s, size_t min, size_t max)
{
    size_t n = strlen(s);
    if (n < min || n > max)
        return false;
    for (; *s; s++)
        if ((unsigned char)*s < 0x20 || *s == 0x7f)
            return false;
    return true;
}

// Uma rede so, a de casa. O SSID vai em hex: aceita qualquer caractere sem
// escapar nada. Sem senha, rede aberta.
static int api_wifi(struct mg_connection *conn)
{
    char corpo[512], ssid[64] = "", senha[96] = "";
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "ssid", ssid, sizeof(ssid)))
        return erro(conn, 400, "Digite o nome da rede.");
    if (!campo_opcional(corpo, "senha", senha, sizeof(senha)))
        return erro(conn, 400, "A senha do Wi-Fi tem de 8 a 63 caracteres.");
    if (!texto_valido(ssid, 1, 32))
        return erro(conn, 400, "Nome da rede inválido (até 32 caracteres).");
    if (*senha && !texto_valido(senha, 8, 63))
        return erro(conn, 400, "A senha do Wi-Fi tem de 8 a 63 caracteres.");
    if (!cfg.wifi)
        return erro(conn, 500, "Wi-Fi indisponível.");

    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", cfg.wifi);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return erro(conn, 500, "Não deu para salvar a rede.");
    fprintf(f, "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n\nnetwork={\n\tssid=");
    for (const char *c = ssid; *c; c++)
        fprintf(f, "%02x", (unsigned char)*c);
    if (*senha)
        fprintf(f, "\n\tpsk=\"%s\"\n}\n", senha);
    else
        fprintf(f, "\n\tkey_mgmt=NONE\n}\n");
    fclose(f);
    chmod(tmp, 0600);
    rename(tmp, cfg.wifi);
    sync();
    pthread_mutex_lock(&trava);
    registrar_evento(false, "Wi-Fi salvo: %s", ssid);
    pthread_mutex_unlock(&trava);
    return ok(conn);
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

// ---------------------------------------------------------- steamgriddb
//
// Busca de capas no SteamGridDB com a chave da pessoa. O console faz os
// pedidos (o celular nao tem a chave e a API nao aceita CORS) pelo curl do
// Onion, com o pacote de CAs no cartao: a chave nunca passa por TLS sem
// verificacao. A pagina recebe o JSON da API como veio e, para a imagem
// escolhida, os bytes pelo console (mesma origem: o canvas pode ler e
// reduzir antes de mandar para /api/imagem).
//
// So funciona com o console na rede de casa: na rede propria nao ha internet.

#define SGDB_RESPOSTA_MAX (8 << 20) // imagem de capa: poucas centenas de KiB; folga
#define SGDB_TEMPO "20"             // s por pedido

static const char *sgdb_base(void)
{
    const char *b = getenv("ORANGE_SGDB_BASE"); // so para teste com servidor falso
    return b ? b : "https://www.steamgriddb.com/api/v2";
}

static const char *sgdb_cdn(void)
{
    const char *c = getenv("ORANGE_SGDB_CDN");
    return c ? c : "https://cdn2.steamgriddb.com/";
}

// Roda o curl e devolve o corpo (malloc) e o codigo HTTP. A chave vai pela
// entrada padrao (-K -), nunca na linha de comando, que aparece no `ps`.
// Devolve o codigo de saida do curl (0 = ok) ou -1.
static int curl_get(const char *url, const char *chave, char **corpo, size_t *n, int *http)
{
    int entrada[2], saida[2];
    if (pipe(entrada) != 0)
        return -1;
    if (pipe(saida) != 0) {
        close(entrada[0]);
        close(entrada[1]);
        return -1;
    }
    pid_t pid = fork();
    if (pid == 0) {
        dup2(entrada[0], 0);
        dup2(saida[1], 1);
        close(entrada[1]);
        close(saida[0]);
        int nulo = open("/dev/null", O_WRONLY);
        if (nulo >= 0)
            dup2(nulo, 2);
        const char *args[16];
        int k = 0;
        args[k++] = "curl";
        args[k++] = "-sS";
        args[k++] = "-L";
        args[k++] = "--max-time";
        args[k++] = SGDB_TEMPO;
        args[k++] = "--max-filesize";
        args[k++] = "8388608";
        if (cfg.ca) {
            args[k++] = "--cacert";
            args[k++] = cfg.ca;
        }
        args[k++] = "-K";
        args[k++] = "-";
        args[k++] = "-w";
        args[k++] = "\n%{http_code}";
        args[k++] = url;
        args[k] = NULL;
        execvp("curl", (char *const *)args);
        _exit(127);
    }
    close(entrada[0]);
    close(saida[1]);
    if (pid < 0) {
        close(entrada[1]);
        close(saida[0]);
        return -1;
    }
    if (chave)
        dprintf(entrada[1], "header = \"Authorization: Bearer %s\"\n", chave);
    close(entrada[1]);

    size_t cap = 64 << 10, k = 0;
    char *buf = malloc(cap);
    ssize_t r;
    while (buf && (r = read(saida[0], buf + k, cap - k - 1)) > 0) {
        k += r;
        if (k + 1 == cap) {
            if (cap > SGDB_RESPOSTA_MAX)
                break;
            cap *= 2;
            char *novo = realloc(buf, cap);
            if (!novo)
                free(buf);
            buf = novo;
        }
    }
    close(saida[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    int codigo = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (!buf)
        return -1;
    buf[k] = '\0';
    // -w acrescenta "\n<codigo HTTP>" no fim. memrchr: imagem tem bytes nulos
    char *ultima = k ? memrchr(buf, '\n', k) : NULL;
    *http = ultima ? atoi(ultima + 1) : 0;
    if (ultima)
        k = ultima - buf;
    buf[k] = '\0';
    *corpo = buf;
    *n = k;
    return codigo;
}

static void url_codificar(const char *s, char *saida, size_t n)
{
    size_t k = 0;
    for (; *s && k + 4 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~')
            saida[k++] = c;
        else
            k += snprintf(saida + k, n - k, "%%%02X", c);
    }
    saida[k] = '\0';
}

// Pede `url` a API e responde a pagina: o corpo como veio, ou um erro em portugues.
static int sgdb_pedir(struct mg_connection *conn, const char *url, const char *tipo, bool com_chave)
{
    char chave[128] = "";
    if (com_chave) {
        chave_atual(chave, sizeof(chave));
        if (!*chave)
            return erro(conn, 400, "Salve a chave do SteamGridDB na aba Ajustes.");
    }
    char *corpo = NULL;
    size_t n = 0;
    int http = 0;
    int r = curl_get(url, com_chave ? chave : NULL, &corpo, &n, &http);
    if (r == 6 || r == 7 || r == 28) {
        free(corpo);
        return erro(conn, 502, "Sem internet. Para buscar capas, o console precisa estar no Wi-Fi de casa.");
    }
    if (r != 0 || !corpo) {
        free(corpo);
        return erro(conn, 502, r == 127 ? "curl não encontrado no console." : "Não deu para falar com o SteamGridDB.");
    }
    if (http == 401 || http == 403) {
        free(corpo);
        return erro(conn, 400, "O SteamGridDB recusou a chave. Confira na aba Ajustes.");
    }
    if (http == 404 && com_chave) { // jogo sem capas: lista vazia, nao erro
        free(corpo);
        const char *vazio = "{\"success\":true,\"data\":[]}";
        responder(conn, 200, "application/json", vazio, strlen(vazio), NULL);
        return 200;
    }
    if (http != 200) {
        free(corpo);
        return erro(conn, 502, "O SteamGridDB não respondeu direito. Tente de novo.");
    }
    responder(conn, 200, tipo, corpo, n, NULL);
    free(corpo);
    return 200;
}

static int api_sgdb_buscar(struct mg_connection *conn, const char *query)
{
    char termo[MAX_NOME], cod[MAX_NOME * 3], url[MAX_CAMINHO];
    if (!campo(query, "termo", termo, sizeof(termo)) || !*termo)
        return erro(conn, 400, "Digite o nome do jogo.");
    url_codificar(termo, cod, sizeof(cod));
    snprintf(url, sizeof(url), "%s/search/autocomplete/%s", sgdb_base(), cod);
    return sgdb_pedir(conn, url, "application/json", true);
}

// Grades no formato do label: quadradas no GB, GBC e PICO-8; largas (quase
// 2:1, como o label do cartucho) no GBA. So estaticas, PNG ou JPEG (o
// navegador converte para PNG), sem conteudo adulto.
static int api_sgdb_grades(struct mg_connection *conn, const char *query)
{
    char id[16], sistema[16], url[MAX_CAMINHO];
    if (!campo(query, "id", id, sizeof(id)) || !*id || strspn(id, "0123456789") != strlen(id))
        return erro(conn, 400, "Pedido inválido.");
    campo(query, "sistema", sistema, sizeof(sistema));
    const char *dim = strcmp(sistema, "gba") == 0 ? "460x215,920x430" : "512x512,1024x1024";
    snprintf(url, sizeof(url), "%s/grids/game/%s?dimensions=%s&types=static&mimes=image/png,image/jpeg&nsfw=false",
             sgdb_base(), id, dim);
    return sgdb_pedir(conn, url, "application/json", true);
}

// Imagem escolhida, pelo console: so do CDN do SteamGridDB.
static int api_sgdb_imagem(struct mg_connection *conn, const char *query)
{
    char url[MAX_CAMINHO];
    const char *cdn = sgdb_cdn();
    if (!campo(query, "url", url, sizeof(url)) || strncmp(url, cdn, strlen(cdn)) != 0 ||
        strspn(url + strlen(cdn), "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/._-") !=
            strlen(url + strlen(cdn)) ||
        strstr(url, ".."))
        return erro(conn, 400, "Imagem inválida.");
    size_t n = strlen(url);
    const char *tipo = n > 4 && strcasecmp(url + n - 4, ".png") == 0 ? "image/png" : "image/jpeg";
    return sgdb_pedir(conn, url, tipo, false);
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
    if (strncmp(uri, "/api/", 5) != 0)
        return erro(conn, 404, "Página não encontrada.");
    if (!autenticado(conn))
        return erro(conn, 401, "Digite o PIN que aparece no console.");

    if (get && strcmp(uri, "/api/biblioteca") == 0)
        return api_biblioteca(conn);
    if (get && strcmp(uri, "/api/ajustes") == 0)
        return api_ajustes(conn);
    if (get && strcmp(uri, "/api/imagem") == 0)
        return api_imagem_get(conn, query);
    if (get && strcmp(uri, "/api/sgdb/buscar") == 0)
        return api_sgdb_buscar(conn, query);
    if (get && strcmp(uri, "/api/sgdb/grades") == 0)
        return api_sgdb_grades(conn, query);
    if (get && strcmp(uri, "/api/sgdb/imagem") == 0)
        return api_sgdb_imagem(conn, query);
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
    if (post && strcmp(uri, "/api/wifi") == 0)
        return api_wifi(conn);
    if (post && strcmp(uri, "/api/sgdb") == 0)
        return api_sgdb(conn);
    return erro(conn, 404, "Página não encontrada.");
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
        else if (strcmp(k, "--wifi") == 0)
            cfg.wifi = v;
        else if (strcmp(k, "--chave") == 0)
            cfg.chave = v;
        else if (strcmp(k, "--status") == 0)
            cfg.status = v;
        else if (strcmp(k, "--porta") == 0)
            cfg.porta = v;
        else if (strcmp(k, "--ca") == 0)
            cfg.ca = v;
        else if (strcmp(k, "--res") == 0)
            cfg.res = v;
    }
    if (!cfg.roms || !cfg.web || !cfg.fonte || !cfg.estado) {
        fprintf(stderr, "uso: %s --roms <pasta> --web <pasta> --fonte <otf> --estado <arq> [--porta 80] "
                        "[--recentes <arq>] [--wifi <conf>] [--chave <arq>] [--status <arq>] [--ca <pem>] [--res <pasta>]\n",
                argv[0]);
        return 2;
    }
    snprintf(cfg.capas, sizeof(cfg.capas), "%s.capas", cfg.estado);

    signal(SIGTERM, ao_sinal);
    signal(SIGINT, ao_sinal);
    signal(SIGPIPE, SIG_IGN);

    limpar_parciais(cfg.roms, 3);
    novo_pin();
    escrever_status();

    // ORANGE_LOG_ACESSO: um pedido por linha (metodo, caminho, status), para
    // depurar no simulador; no aparelho fica desligado.
    const char *log_acesso = getenv("ORANGE_LOG_ACESSO");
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
        fprintf(stderr, "orangeServidor: nao deu para abrir a porta %s\n", cfg.porta);
        return 1;
    }
    mg_set_request_handler(ctx, "/", rotear, NULL);
    fprintf(stderr, "orangeServidor: porta %s, PIN %s\n", cfg.porta, pin);

    while (!parar)
        usleep(200 * 1000);

    mg_stop(ctx);
    mg_exit_library();
    if (cfg.status)
        remove(cfg.status);
    return 0;
}
