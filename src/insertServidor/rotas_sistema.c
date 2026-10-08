// Rotas do sistema na pagina "Conectar celular". Ver rotas_sistema.h e
// docs/ux/conectar-celular.md.
//
// Atualizar pelo celular, sem deixar o cartao pela metade:
//  1. O zip chega em <raiz>/.insertOS-atualizacao/pacote.zip.parcial e so
//     ganha o nome final inteiro. Nada fora dessa pasta muda.
//  2. Preparar (numa thread, com progresso): le a lista central do zip,
//     confere cada nome (sem "..", sem caminho absoluto, sem link simbolico,
//     sem pastas de dados da pessoa), os tamanhos (limite descompactado e
//     espaco livre) e extrai tudo para .insertOS-atualizacao/novo/ com o
//     zlib, conferindo o CRC32 de cada arquivo. Depois le a versao nova
//     (version.txt do zip ou, em zips antigos, de dentro do onion.pak, com o
//     7z do proprio console) e recusa versao anterior a instalada.
//  3. Confirmar: move os arquivos ja prontos para o lugar com rename(), que
//     no mesmo cartao nao copia nada. A ordem garante que um corte de
//     energia no meio deixa o sistema atual funcionando: primeiro o que nao
//     dispara nada (RetroArch/retroarch.pak, temas, BIOS/...), depois a pasta
//     miyoo/app/.tmp_update inteira (um rename so) e, por ultimo,
//     miyoo/app/MainUI. O MainUI e a marca de "atualizacao pronta": o
//     runtime.sh (check_installer) so roda o instalador no boot quando a
//     pasta e ele existem. O .tmp_update/ da raiz do zip (o inicio de uma
//     instalacao nova) nunca e copiado: o runtime.sh atual continua o mesmo.
//  4. No proximo boot o install.sh roda em modo atualizacao (mantem ajustes
//     e saves), como ao extrair o zip por cima no computador.

#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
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
#include <zlib.h>

#include "biblioteca.h"
#include "rotas_sistema.h"

#define PASTA_ATUALIZACAO ".insertOS-atualizacao"
#define MAX_ZIP_BYTES (1LL << 30)                   // o zip do release tem ~420 MB
#define MAX_DESCOMPACTADO (3LL << 29)               // 1,5 GB: mais que isso e zip bomba
#define MARGEM_ESPACO (64LL << 20)                  // folga no cartao para o instalador e os saves
#define MAX_ENTRADAS 4096                           // o release tem ~250
#define MAX_LISTA_CENTRAL (4 << 20)                 // bytes da lista central do zip
#define BIOS_TAM 16384                              // a BIOS do GBA tem 16 KB
#define BIOS_MD5 "a860e8c0b6d573d191e4ec7db1b1e4f6" // a original (mesmo valor do .info do gpSP)
#define BATERIA_MINIMA 20                           // % para atualizar fora da tomada
#define ESPERA_7Z 300                               // s: o 7z do console le o onion.pak devagar

static struct {
    const char *raiz, *estado, *roms, *web;
    char area[MAX_CAMINHO];            // <raiz>/.insertOS-atualizacao
    char desempenho[MAX_CAMINHO + 16]; // <estado>.desempenho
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

// Tamanho para pessoas, como a pagina mostra: "1,2 GB", "340 MB".
static const char *legivel(long long n, char *saida, size_t m)
{
    if (n >= 1LL << 30)
        snprintf(saida, m, "%lld,%lld GB", n >> 30, (n % (1LL << 30)) * 10 >> 30);
    else
        snprintf(saida, m, "%lld MB", (n + (1 << 20) - 1) >> 20);
    return saida;
}

// Pastas que faltam ate `caminho` (sem o ultimo nome). Recusa link
// simbolico no meio: nada sai da pasta de destino.
static bool criar_pastas_seguras(const char *caminho)
{
    char p[MAX_CAMINHO * 2];
    snprintf(p, sizeof(p), "%s", caminho);
    for (char *c = p + 1; *c; c++) {
        if (*c != '/')
            continue;
        *c = '\0';
        struct stat st;
        if (lstat(p, &st) != 0) {
            if (mkdir(p, 0755) != 0 && errno != EEXIST)
                return false;
        }
        else if (!S_ISDIR(st.st_mode))
            return false;
        *c = '/';
    }
    return true;
}

static int apagar_um(const char *caminho, const struct stat *st, int tipo, struct FTW *ftw)
{
    (void)st;
    (void)tipo;
    (void)ftw;
    remove(caminho);
    return 0;
}

// rm -rf sem seguir links
static void apagar_tudo(const char *caminho)
{
    struct stat st;
    if (lstat(caminho, &st) != 0)
        return;
    if (!S_ISDIR(st.st_mode)) {
        remove(caminho);
        return;
    }
    nftw(caminho, apagar_um, 16, FTW_DEPTH | FTW_PHYS);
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
//   "bordas\t<desfoque|pretas>" entre as outras (carregar_estado). O launcher
//   grava o que tem na memoria ao abrir o Conectar e rele ao fechar.
// - <estado>.desempenho: "<chave>\t<perfil>", "*" e o geral, o caminho da ROM
//   e o perfil proprio de um jogo (menu_rapido.c, desempenho.sh).

static const char *PERFIS[] = {"economia", "equilibrado", "maximo"};
#define NUM_PERFIS 3

static int perfil_por_nome(const char *s)
{
    for (int p = 0; p < NUM_PERFIS; p++)
        if (strcmp(s, PERFIS[p]) == 0)
            return p;
    return -1;
}

static void ler_aparencia(char *tema, size_t nt, char *bordas, size_t nb)
{
    snprintf(tema, nt, "escuro");
    snprintf(bordas, nb, "desfoque");
    FILE *f = fopen(sis.estado, "r");
    char linha[MAX_CAMINHO + 16];
    while (f && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\n")] = '\0';
        if (strncmp(linha, "tema\t", 5) == 0) // como o launcher: o que nao e "claro" e escuro
            snprintf(tema, nt, "%s", strcmp(linha + 5, "claro") == 0 ? "claro" : "escuro");
        else if (strncmp(linha, "bordas\t", 7) == 0)
            snprintf(bordas, nb, "%s", strcmp(linha + 7, "pretas") == 0 ? "pretas" : "desfoque");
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

// Perfil gravado para `chave` ou -1 (a ultima linha valida vale, como o awk do script)
static int ler_perfil(const char *chave)
{
    FILE *f = fopen(sis.desempenho, "r");
    char linha[MAX_CAMINHO + 32];
    size_t n = strlen(chave);
    int achado = -1;
    while (f && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        if (strncmp(linha, chave, n) == 0 && linha[n] == '\t' && perfil_por_nome(linha + n + 1) >= 0)
            achado = perfil_por_nome(linha + n + 1);
    }
    if (f)
        fclose(f);
    return achado;
}

// Como o gravar_escolha() do menu rapido: perfil < 0 apaga a linha.
static bool gravar_perfil(const char *chave, int perfil)
{
    char tmp[sizeof(sis.desempenho) + 16], linha[MAX_CAMINHO + 32];
    size_t n = strlen(chave);
    snprintf(tmp, sizeof(tmp), "%s.celular", sis.desempenho);
    FILE *ent = fopen(sis.desempenho, "r"), *sai = fopen(tmp, "w");
    if (!sai) {
        if (ent)
            fclose(ent);
        return false;
    }
    while (ent && fgets(linha, sizeof(linha), ent)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        if (!linha[0] || (strncmp(linha, chave, n) == 0 && linha[n] == '\t'))
            continue;
        fprintf(sai, "%s\n", linha);
    }
    if (ent)
        fclose(ent);
    if (perfil >= 0)
        fprintf(sai, "%s\t%s\n", chave, PERFIS[perfil]);
    if (fclose(sai) != 0 || rename(tmp, sis.desempenho) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

// O perfil geral vale na hora (o console esta na biblioteca), como no menu
// rapido. INSERT_DESEMPENHO troca o script; sem ele (PC), nada acontece.
static void aplicar_perfil_geral(void)
{
    const char *script = getenv("INSERT_DESEMPENHO");
    if (!script)
        script = "/mnt/SDCARD/.tmp_update/script/desempenho.sh";
    if (access(script, R_OK) != 0)
        return;
    pid_t pid = fork();
    if (pid == 0) {
        execl("/bin/sh", "sh", script, "aplicar", (char *)NULL);
        _exit(127);
    }
    if (pid > 0)
        waitpid(pid, NULL, 0);
}

// Id da pagina ("GBA/Jogo.gba") de um jogo que existe, como o jogo_por_id do
// servidor: sem "..", sem partes ocultas, sem caracteres de controle (o
// arquivo de desempenho e uma linha por jogo, separada por TAB).
static bool caminho_do_jogo(const char *id, char *caminho, size_t n)
{
    if (!*id || id[0] == '/' || id[0] == '.' || strstr(id, "/.") || strstr(id, ".."))
        return false;
    for (const char *c = id; *c; c++)
        if ((unsigned char)*c < 0x20)
            return false;
    if (sistema_por_extensao(id) < 0)
        return false;
    snprintf(caminho, n, "%s/%s", sis.roms, id);
    struct stat st;
    return stat(caminho, &st) == 0 && S_ISREG(st.st_mode);
}

static void ajustes_json(texto_t *b)
{
    char tema[16], bordas[16];
    ler_aparencia(tema, sizeof(tema), bordas, sizeof(bordas));
    int geral = ler_perfil("*");
    tput(b, "\"ajustes\":{\"tema\":\"%s\",\"bordas\":\"%s\",\"desempenho\":\"%s\",\"jogos\":{", tema, bordas,
         PERFIS[geral < 0 ? 1 : geral]);
    // Perfis por jogo: a ultima linha de cada jogo vale
    FILE *f = fopen(sis.desempenho, "r");
    char linha[MAX_CAMINHO + 32], prefixo[MAX_CAMINHO + 2];
    snprintf(prefixo, sizeof(prefixo), "%s/", sis.roms);
    size_t np = strlen(prefixo);
    bool primeiro = true;
    while (f && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        char *tab = strchr(linha, '\t');
        if (!tab || strncmp(linha, prefixo, np) != 0)
            continue;
        *tab = '\0';
        int p = ler_perfil(linha); // a ultima do jogo (repetidas saem iguais)
        if (p < 0)
            continue;
        tput(b, "%s", primeiro ? "" : ",");
        tstr(b, linha + np);
        tput(b, ":\"%s\"", PERFIS[p]);
        primeiro = false;
    }
    if (f)
        fclose(f);
    tput(b, "}}");
}

static int api_ajustes(struct mg_connection *conn)
{
    char corpo[256], tema[16], bordas[16], perfil[16];
    if (!ler_corpo(conn, corpo, sizeof(corpo)))
        return erro(conn, 400, "Pedido inválido.");
    bool t = campo(corpo, "tema", tema, sizeof(tema)), b = campo(corpo, "bordas", bordas, sizeof(bordas));
    bool p = campo(corpo, "desempenho", perfil, sizeof(perfil));
    if (!t && !b && !p)
        return erro(conn, 400, "Pedido inválido.");
    if ((t && strcmp(tema, "escuro") != 0 && strcmp(tema, "claro") != 0) ||
        (b && strcmp(bordas, "desfoque") != 0 && strcmp(bordas, "pretas") != 0) || (p && perfil_por_nome(perfil) < 0))
        return erro(conn, 400, "Ajuste inválido.");
    pthread_mutex_lock(&trava);
    bool feito = (!t || gravar_aparencia("tema", tema)) && (!b || gravar_aparencia("bordas", bordas)) &&
                 (!p || gravar_perfil("*", perfil_por_nome(perfil)));
    if (feito && t)
        registrar_evento(false, "Tema: %s", tema);
    if (feito && b)
        registrar_evento(false, "Bordas do jogo: %s", bordas);
    if (feito && p)
        registrar_evento(false, "Desempenho: %s", perfil);
    pthread_mutex_unlock(&trava);
    if (!feito)
        return erro(conn, 500, "Não deu para gravar o ajuste no cartão.");
    if (p)
        aplicar_perfil_geral();
    texto_t r = {0};
    tput(&r, "{");
    ajustes_json(&r);
    tput(&r, "}");
    return json(conn, &r);
}

// jogo=<id>&perfil=<economia|equilibrado|maximo> ou perfil vazio (volta ao geral)
static int api_desempenho_jogo(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3 + 64], id[MAX_CAMINHO], perfil[16], caminho[MAX_CAMINHO * 2];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)) ||
        !campo(corpo, "perfil", perfil, sizeof(perfil)))
        return erro(conn, 400, "Pedido inválido.");
    int p = *perfil ? perfil_por_nome(perfil) : -1;
    if (*perfil && p < 0)
        return erro(conn, 400, "Perfil inválido.");
    if (!caminho_do_jogo(id, caminho, sizeof(caminho)))
        return erro(conn, 404, "Jogo não encontrado.");
    pthread_mutex_lock(&trava);
    bool feito = gravar_perfil(caminho, p);
    if (feito)
        registrar_evento(false, "Desempenho do jogo: %s", p < 0 ? "o geral" : perfil);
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

// --------------------------------------------------------------- atualizacao

typedef enum { ATU_NADA,
               ATU_RECEBENDO,
               ATU_PREPARANDO,
               ATU_CONFIRMAR,
               ATU_PRONTA,
               ATU_ERRO } etapa_t;
static const char *ETAPAS[] = {"nada", "recebendo", "preparando", "confirmar", "pronta", "erro"};

static pthread_mutex_t trava_atu = PTHREAD_MUTEX_INITIALIZER;
static struct {
    etapa_t etapa;
    long long feito, total; // bytes extraidos / a extrair
    char nova[64];          // versao do zip
    char erro[320];
    bool cancelar;
} atu;

// Zip com mais de MAX_ENTRADAS, zip64 etc. caem aqui com a mensagem
static void falhar(const char *fmt, ...)
{
    pthread_mutex_lock(&trava_atu);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(atu.erro, sizeof(atu.erro), fmt, ap);
    va_end(ap);
    atu.etapa = ATU_ERRO;
    pthread_mutex_unlock(&trava_atu);
}

static void caminho_area(char *saida, size_t n, const char *nome)
{
    snprintf(saida, n, "%s/%s", sis.area, nome);
}

// A atualizacao ja esta no lugar, esperando o boot? (a marca: o MainUI
// instalador, um script, ao lado da pasta com o onion.pak)
static bool atualizacao_pendente(void)
{
    char mainui[MAX_CAMINHO + 32], pak[MAX_CAMINHO + 64], linha[16];
    snprintf(mainui, sizeof(mainui), "%s/miyoo/app/MainUI", sis.raiz);
    snprintf(pak, sizeof(pak), "%s/miyoo/app/.tmp_update/onion.pak", sis.raiz);
    primeira_linha(mainui, linha, sizeof(linha));
    return strncmp(linha, "#!/bin/sh", 9) == 0 && existe(pak);
}

// ------------------------------------------------- versoes (SemVer, docs/versao.md)

typedef struct {
    long num[3];
    char pre[32];
} versao_t;

static bool ler_versao(const char *s, versao_t *v)
{
    memset(v, 0, sizeof(*v));
    if (*s == 'v')
        s++;
    for (int i = 0; i < 3; i++) {
        if (*s < '0' || *s > '9')
            return false;
        char *fim;
        v->num[i] = strtol(s, &fim, 10);
        s = fim;
        if (i < 2 && *s++ != '.')
            return false;
    }
    if (*s == '-') {
        s++;
        if (!*s || strlen(s) >= sizeof(v->pre) || strspn(s, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-") != strlen(s))
            return false;
        snprintf(v->pre, sizeof(v->pre), "%s", s);
        return true;
    }
    return *s == '\0';
}

// <0, 0 ou >0. Pre-release (-alpha.N) vem antes da versao final; partes
// numericas comparam como numero ("alpha.10" > "alpha.9").
static int comparar_versao(const versao_t *a, const versao_t *b)
{
    for (int i = 0; i < 3; i++)
        if (a->num[i] != b->num[i])
            return a->num[i] < b->num[i] ? -1 : 1;
    if (!a->pre[0] || !b->pre[0])
        return !a->pre[0] - !b->pre[0];
    char x[32], y[32];
    snprintf(x, sizeof(x), "%s", a->pre);
    snprintf(y, sizeof(y), "%s", b->pre);
    char *sx, *sy, *px = strtok_r(x, ".", &sx), *py = strtok_r(y, ".", &sy);
    for (; px && py; px = strtok_r(NULL, ".", &sx), py = strtok_r(NULL, ".", &sy)) {
        bool nx = strspn(px, "0123456789") == strlen(px), ny = strspn(py, "0123456789") == strlen(py);
        int c;
        if (nx && ny)
            c = atol(px) < atol(py) ? -1 : atol(px) > atol(py);
        else if (nx != ny)
            c = nx ? -1 : 1; // numero vem antes de texto
        else
            c = strcmp(px, py);
        if (c)
            return c < 0 ? -1 : 1;
    }
    return px ? 1 : py ? -1
                       : 0;
}

// Versao de dentro do onion.pak (um 7z), para zips sem version.txt (ate a
// alpha.3): o 7z do console extrai so o version.txt para a saida padrao. O
// 7z e o do sistema instalado (ou do PC), nunca um do zip recebido.
static bool versao_do_pak(const char *pak, char *saida, size_t n)
{
    char z7[MAX_CAMINHO + 32];
    snprintf(z7, sizeof(z7), "%s/.tmp_update/bin/7z", sis.raiz);
    const char *prog = access(z7, X_OK) == 0 ? z7 : "7z";
    int p[2];
    if (pipe(p) != 0)
        return false;
    pid_t pid = fork();
    if (pid == 0) {
        dup2(p[1], 1);
        int nulo = open("/dev/null", O_RDWR);
        if (nulo >= 0) {
            dup2(nulo, 0);
            dup2(nulo, 2);
        }
        for (int fd = 3; fd < 1024; fd++) // sockets do servidor nao vao junto
            close(fd);
        execlp(prog, "7z", "e", "-so", pak, ".tmp_update/onionVersion/version.txt", (char *)NULL);
        _exit(127);
    }
    close(p[1]);
    if (pid < 0) {
        close(p[0]);
        return false;
    }
    size_t k = 0;
    ssize_t r;
    while (k + 1 < n && (r = read(p[0], saida + k, n - 1 - k)) > 0)
        k += r;
    saida[k] = '\0';
    close(p[0]);
    int st = -1;
    for (int espera = 0; waitpid(pid, &st, WNOHANG) == 0; espera++) {
        if (espera > ESPERA_7Z * 10) {
            kill(pid, SIGKILL);
            waitpid(pid, &st, 0);
            break;
        }
        usleep(100 * 1000);
    }
    saida[strcspn(saida, "\r\n")] = '\0';
    return WIFEXITED(st) && WEXITSTATUS(st) == 0 && *saida;
}

// --------------------------------------------------------------- leitor de zip
//
// So o que o zip do release usa: metodos stored (0) e deflate (8), sem
// criptografia e sem zip64 (cada arquivo e o total abaixo de 4 GB). Os
// tamanhos e o CRC vem da lista central; o cabecalho local so diz onde os
// dados comecam.

typedef struct {
    char nome[MAX_CAMINHO];
    uint32_t crc, comp, tam, local;
    uint16_t metodo;
    bool pasta, extrair;
} entrada_t;

static uint16_t le16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const unsigned char *p) { return (uint32_t)le16(p) | (uint32_t)le16(p + 2) << 16; }

// Pastas de dados da pessoa: o zip nunca escreve nelas.
static const char *PROTEGIDAS[] = {"Roms", "Saves", "Screenshots", PASTA_ATUALIZACAO};

// Nome seguro dentro do cartao: relativo, sem "." e ".." como parte, sem
// barra invertida, sem caracteres de controle nem os proibidos no FAT32.
static bool nome_valido(const char *nome)
{
    size_t n = strlen(nome);
    if (n == 0 || n >= MAX_CAMINHO - 64 || nome[0] == '/')
        return false;
    for (const char *c = nome; *c; c++)
        if ((unsigned char)*c < 0x20 || *c == 0x7f || strchr("\\:*?\"<>|", *c))
            return false;
    const char *parte = nome;
    while (*parte) {
        size_t k = strcspn(parte, "/");
        if (k == 0 && parte[k] == '/') // "//"
            return false;
        if ((k == 1 && parte[0] == '.') || (k == 2 && parte[0] == '.' && parte[1] == '.'))
            return false;
        parte += k;
        if (*parte == '/')
            parte++;
    }
    return true;
}

static bool topo_igual(const char *nome, const char *topo)
{
    size_t k = strlen(topo);
    return strncasecmp(nome, topo, k) == 0 && (nome[k] == '/' || nome[k] == '\0'); // FAT32 ignora maiusculas
}

// Le a lista central de `f` (tamanho `tam_zip`). Devolve as entradas
// (malloc) e `*n`, ou NULL com a mensagem em `msg`.
static entrada_t *ler_lista(FILE *f, long long tam_zip, int *n, long long *ini, char *msg, size_t m)
{
    *n = 0;
    // Fim da lista central: 22 bytes + comentario de ate 64 KB
    long long busca = tam_zip < 65557 ? tam_zip : 65557;
    unsigned char *fim = malloc(busca);
    if (!fim || fseeko(f, tam_zip - busca, SEEK_SET) != 0 || fread(fim, 1, busca, f) != (size_t)busca) {
        free(fim);
        snprintf(msg, m, "Não deu para ler o zip.");
        return NULL;
    }
    long long eocd = -1;
    for (long long i = busca - 22; i >= 0 && eocd < 0; i--)
        if (le32(fim + i) == 0x06054b50)
            eocd = i;
    if (eocd < 0) {
        free(fim);
        snprintf(msg, m, "Este arquivo não é um zip (ou chegou cortado).");
        return NULL;
    }
    unsigned char *e = fim + eocd;
    uint32_t total = le16(e + 10), tam_lista = le32(e + 12), ini_lista = le32(e + 16);
    bool partes = le16(e + 4) != 0 || le16(e + 6) != 0; // zip em varios discos
    free(fim);
    if (partes || total == 0xFFFF || tam_lista == 0xFFFFFFFF || ini_lista == 0xFFFFFFFF) {
        snprintf(msg, m, "Formato de zip não suportado (zip64 ou em partes).");
        return NULL;
    }
    if (total == 0 || total > MAX_ENTRADAS || tam_lista > MAX_LISTA_CENTRAL ||
        (long long)ini_lista + tam_lista > tam_zip) {
        snprintf(msg, m, "Zip inválido ou com arquivos demais.");
        return NULL;
    }
    unsigned char *lista = malloc(tam_lista ? tam_lista : 1);
    entrada_t *ents = calloc(total, sizeof(entrada_t));
    if (!lista || !ents || fseeko(f, ini_lista, SEEK_SET) != 0 || fread(lista, 1, tam_lista, f) != tam_lista) {
        free(lista);
        free(ents);
        snprintf(msg, m, "Não deu para ler o zip.");
        return NULL;
    }
    const char *falha = NULL;
    size_t pos = 0;
    long long soma_comp = 0;
    for (uint32_t i = 0; i < total && !falha; i++) {
        const unsigned char *c = lista + pos;
        if (pos + 46 > tam_lista || le32(c) != 0x02014b50) {
            falha = "Zip inválido (lista central quebrada).";
            break;
        }
        uint16_t feito_por = le16(c + 4), flags = le16(c + 8), nn = le16(c + 28), ne = le16(c + 30),
                 nc = le16(c + 32);
        uint32_t externos = le32(c + 38);
        if (pos + 46 + nn + ne + nc > tam_lista) {
            falha = "Zip inválido (lista central quebrada).";
            break;
        }
        entrada_t *en = &ents[i];
        en->metodo = le16(c + 10);
        en->crc = le32(c + 16);
        en->comp = le32(c + 20);
        en->tam = le32(c + 24);
        en->local = le32(c + 42);
        if (nn == 0 || nn >= sizeof(en->nome)) {
            falha = "O zip tem um nome de arquivo inválido.";
            break;
        }
        memcpy(en->nome, c + 46, nn);
        en->nome[nn] = '\0';
        if (memchr(en->nome, '\0', nn)) {
            falha = "O zip tem um nome de arquivo inválido.";
            break;
        }
        en->pasta = en->nome[nn - 1] == '/';
        pos += 46 + nn + ne + nc;

        unsigned modo = externos >> 16, tipo = modo & 0170000;
        if (flags & 1)
            falha = "O zip tem arquivos com senha.";
        else if (en->comp == 0xFFFFFFFF || en->tam == 0xFFFFFFFF || en->local == 0xFFFFFFFF)
            falha = "Formato de zip não suportado (zip64).";
        else if (en->metodo != 0 && en->metodo != 8)
            falha = "O zip usa uma compressão que o console não conhece. Use o zip do release.";
        else if (en->metodo == 0 && en->comp != en->tam)
            falha = "Zip inválido (tamanhos não batem).";
        else if (feito_por >> 8 == 3 && tipo == 0120000)
            falha = "O zip tem um link simbólico, e o console não aceita links.";
        else if (feito_por >> 8 == 3 && tipo && tipo != 0100000 && tipo != 0040000)
            falha = "O zip tem um arquivo especial (não é arquivo nem pasta).";
        else if (!nome_valido(en->nome))
            falha = "O zip tem um caminho inválido (com \"..\", absoluto ou com caracteres proibidos).";
        else if ((long long)en->local + 30 > ini_lista)
            falha = "Zip inválido (arquivo fora do lugar).";
        if (falha)
            break;
        for (size_t p = 0; p < sizeof(PROTEGIDAS) / sizeof(PROTEGIDAS[0]) && !falha; p++)
            if (topo_igual(en->nome, PROTEGIDAS[p]))
                falha = "O zip tem arquivos para pastas de jogos ou saves. Uma atualização nunca mexe nelas.";
        if (strcasecmp(en->nome, "BIOS/gba_bios.bin") == 0)
            falha = "O zip traz uma BIOS do GBA. O insertOS nunca vem com ela.";
        // .tmp_update/ da raiz: comeco de uma instalacao nova (fica de fora,
        // ver o topo do arquivo)
        en->extrair = !falha && !topo_igual(en->nome, ".tmp_update");
        soma_comp += en->comp;
    }
    free(lista);
    // Arquivos sobrepostos (a zip bomba sem recursao) somam mais que o zip
    if (!falha && soma_comp > ini_lista)
        falha = "Zip inválido (arquivos sobrepostos).";
    if (falha) {
        free(ents);
        snprintf(msg, m, "%s", falha);
        return NULL;
    }
    *n = total;
    *ini = ini_lista;
    return ents;
}

// Extrai uma entrada para `destino` (arquivo novo). Confere o tamanho
// (nunca escreve mais que o declarado: zip bomba) e o CRC32.
static const char *extrair(FILE *f, const entrada_t *en, const char *destino, long long ini_lista)
{
    unsigned char cab[30];
    if (fseeko(f, en->local, SEEK_SET) != 0 || fread(cab, 1, 30, f) != 30 || le32(cab) != 0x04034b50)
        return "Zip inválido (cabeçalho de arquivo quebrado).";
    uint16_t nn = le16(cab + 26), ne = le16(cab + 28);
    char nome[MAX_CAMINHO];
    if (nn != strlen(en->nome) || fread(nome, 1, nn, f) != nn || memcmp(nome, en->nome, nn) != 0)
        return "Zip inválido (nomes diferentes no cabeçalho e na lista).";
    long long dados = (long long)en->local + 30 + nn + ne;
    if (dados + en->comp > ini_lista || fseeko(f, dados, SEEK_SET) != 0)
        return "Zip inválido (arquivo fora do lugar).";

    int fd = open(destino, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
    if (fd < 0)
        return errno == EEXIST ? "O zip tem um arquivo repetido." : "Não deu para gravar no cartão.";
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (en->metodo == 8 && inflateInit2(&z, -MAX_WBITS) != Z_OK) { // deflate cru, sem cabecalho zlib
        close(fd);
        return "Sem memória para descompactar.";
    }
    enum { PEDACO = 65536 };
    unsigned char *ent = malloc(PEDACO), *sai = malloc(PEDACO);
    uint32_t falta = en->comp, crc = crc32(0, NULL, 0);
    long long escrito = 0;
    const char *falha = ent && sai ? NULL : "Sem memória para descompactar.";
    bool fim = en->metodo == 0 && en->tam == 0;
    while (!falha && !fim) {
        long long antes = escrito;
        size_t k = falta < PEDACO ? falta : PEDACO;
        if (k == 0 && en->metodo == 0)
            break;
        if (k > 0 && fread(ent, 1, k, f) != k) {
            falha = "Não deu para ler o zip.";
            break;
        }
        falta -= k;
        if (en->metodo == 0) {
            escrito += k;
            crc = crc32(crc, ent, k);
            if (write(fd, ent, k) != (ssize_t)k)
                falha = "Não deu para gravar no cartão (cheio?).";
            fim = falta == 0;
        }
        else {
            z.next_in = ent;
            z.avail_in = k;
            do {
                z.next_out = sai;
                z.avail_out = PEDACO;
                int r = inflate(&z, Z_NO_FLUSH);
                if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) { // BUF_ERROR: pede mais entrada
                    falha = "O zip está corrompido (não deu para descompactar).";
                    break;
                }
                size_t saiu = PEDACO - z.avail_out;
                escrito += saiu;
                if (escrito > en->tam) {
                    falha = "O zip está corrompido (arquivo maior que o declarado).";
                    break;
                }
                crc = crc32(crc, sai, saiu);
                if (saiu && write(fd, sai, saiu) != (ssize_t)saiu) {
                    falha = "Não deu para gravar no cartão (cheio?).";
                    break;
                }
                if (r == Z_STREAM_END)
                    fim = true;
                else if (k == 0 && saiu == 0) // acabou a entrada sem o fim do deflate
                    falha = "O zip está corrompido (arquivo cortado).";
            } while (!falha && !fim && z.avail_out == 0);
        }
        pthread_mutex_lock(&trava_atu);
        atu.feito += escrito - antes;
        bool cancelar = atu.cancelar;
        pthread_mutex_unlock(&trava_atu);
        if (cancelar)
            falha = "Cancelado.";
    }
    if (en->metodo == 8)
        inflateEnd(&z);
    free(ent);
    free(sai);
    if (close(fd) != 0 && !falha)
        falha = "Não deu para gravar no cartão (cheio?).";
    if (!falha && (escrito != en->tam || crc != en->crc))
        falha = "O zip está corrompido (o CRC não confere). Baixe de novo.";
    if (falha)
        remove(destino);
    return falha;
}

// ---------------------------------------------------------- preparar e instalar

static const char *OBRIGATORIOS[] = {"miyoo/app/MainUI", "miyoo/app/.tmp_update/install.sh",
                                     "miyoo/app/.tmp_update/onion.pak"};

// Confere e extrai o zip para `novo`. false: o motivo ja esta em atu.erro.
static bool preparar_zip(FILE *f, long long tam_zip, const char *novo)
{
    char msg[320], a[32], b[32];
    int n = 0;
    long long ini_lista = 0, total = 0;
    entrada_t *ents = ler_lista(f, tam_zip, &n, &ini_lista, msg, sizeof(msg));
    if (!ents) {
        falhar("%s", msg);
        return false;
    }
    // Precisa ser o zip do insertOS: o instalador e o pacote do sistema
    const char *falta = NULL;
    for (size_t o = 0; o < sizeof(OBRIGATORIOS) / sizeof(OBRIGATORIOS[0]) && !falta; o++) {
        bool achou = false;
        for (int i = 0; i < n && !achou; i++)
            achou = !ents[i].pasta && strcmp(ents[i].nome, OBRIGATORIOS[o]) == 0;
        if (!achou)
            falta = OBRIGATORIOS[o];
    }
    for (int i = 0; i < n; i++)
        if (ents[i].extrair)
            total += ents[i].tam;
    long long livre, cartao;
    espaco(&livre, &cartao);
    if (falta)
        falhar("Este zip não é uma atualização do insertOS (falta %s). Use o arquivo insertOS-v….zip da página de "
               "versões.",
               falta);
    else if (total > MAX_DESCOMPACTADO)
        falhar("O zip descompactado passa de %s: não é uma atualização do insertOS.",
               legivel(MAX_DESCOMPACTADO, a, sizeof(a)));
    else if (livre >= 0 && livre < total + MARGEM_ESPACO)
        falhar("Falta espaço no cartão: a atualização precisa de %s livres e há %s. Apague alguns jogos e tente de "
               "novo.",
               legivel(total + MARGEM_ESPACO, a, sizeof(a)), legivel(livre, b, sizeof(b)));
    if (falta || total > MAX_DESCOMPACTADO || (livre >= 0 && livre < total + MARGEM_ESPACO)) {
        free(ents);
        return false;
    }
    pthread_mutex_lock(&trava_atu);
    atu.total = total;
    atu.feito = 0;
    pthread_mutex_unlock(&trava_atu);

    mkdir(novo, 0755);
    const char *falha = NULL;
    for (int i = 0; i < n && !falha; i++) {
        if (!ents[i].extrair)
            continue;
        char destino[MAX_CAMINHO * 2 + 32];
        snprintf(destino, sizeof(destino), "%s/%s", novo, ents[i].nome);
        if (!criar_pastas_seguras(destino))
            falha = "O zip tem um arquivo e uma pasta com o mesmo nome.";
        else if (ents[i].pasta) {
            destino[strlen(destino) - 1] = '\0';
            if (mkdir(destino, 0755) != 0 && errno != EEXIST)
                falha = "Não deu para gravar no cartão.";
        }
        else
            falha = extrair(f, &ents[i], destino, ini_lista);
    }
    free(ents);
    sync();
    if (falha) {
        falhar("%s", falha);
        return false;
    }

    // MainUI do instalador: um script (e o que o runtime.sh procura)
    char caminho[MAX_CAMINHO * 2], linha[64], nova[64] = "", atual[64];
    snprintf(caminho, sizeof(caminho), "%s/miyoo/app/MainUI", novo);
    primeira_linha(caminho, linha, sizeof(linha));
    if (strncmp(linha, "#!/bin/sh", 9) != 0) {
        falhar("Este zip não é uma atualização do insertOS (o instalador não é o esperado).");
        return false;
    }
    // Versao: version.txt do zip (desde a alpha.4) ou de dentro do onion.pak
    snprintf(caminho, sizeof(caminho), "%s/miyoo/app/.tmp_update/version.txt", novo);
    primeira_linha(caminho, nova, sizeof(nova));
    if (!*nova) {
        snprintf(caminho, sizeof(caminho), "%s/miyoo/app/.tmp_update/onion.pak", novo);
        versao_do_pak(caminho, nova, sizeof(nova));
    }
    versao_t vn, va;
    if (!ler_versao(nova, &vn)) {
        falhar("Não deu para ler a versão deste zip. Use o arquivo insertOS-v….zip da página de versões.");
        return false;
    }
    versao_atual(atual, sizeof(atual));
    if (ler_versao(atual, &va) && comparar_versao(&vn, &va) < 0) {
        falhar("Este zip é de uma versão anterior (%s); o console está na %s. Para voltar a uma versão antiga, "
               "instale pelo computador.",
               nova, atual);
        return false;
    }
    pthread_mutex_lock(&trava_atu);
    snprintf(atu.nova, sizeof(atu.nova), "%s", nova);
    pthread_mutex_unlock(&trava_atu);
    return true;
}

static void *preparar(void *arg)
{
    (void)arg;
    char zip[MAX_CAMINHO + 32], novo[MAX_CAMINHO + 16];
    caminho_area(zip, sizeof(zip), "pacote.zip");
    caminho_area(novo, sizeof(novo), "novo");
    FILE *f = fopen(zip, "rb");
    struct stat st;
    bool ok = false;
    if (!f || fstat(fileno(f), &st) != 0)
        falhar("Não deu para abrir o zip recebido.");
    else
        ok = preparar_zip(f, st.st_size, novo);
    if (f)
        fclose(f);
    remove(zip); // extraido ou recusado: devolve o espaco
    pthread_mutex_lock(&trava_atu);
    if (atu.cancelar) {
        ok = false;
        atu.etapa = ATU_NADA;
        atu.cancelar = false;
        atu.feito = atu.total = 0;
        atu.nova[0] = atu.erro[0] = '\0';
    }
    else if (ok)
        atu.etapa = ATU_CONFIRMAR;
    pthread_mutex_unlock(&trava_atu);
    if (!ok)
        apagar_tudo(sis.area);
    return NULL;
}

// Move cada arquivo de `de` (relativo `rel`) para a raiz, pulando a pasta
// miyoo/app/.tmp_update e o miyoo/app/MainUI (vao por ultimo).
static bool mover_arvore(const char *de, const char *rel)
{
    DIR *d = opendir(de);
    if (!d)
        return false;
    struct dirent *e;
    bool ok = true;
    while (ok && (e = readdir(d))) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        char origem[MAX_CAMINHO * 2], r[MAX_CAMINHO * 2], destino[MAX_CAMINHO * 3];
        snprintf(origem, sizeof(origem), "%s/%s", de, e->d_name);
        snprintf(r, sizeof(r), "%s%s%s", rel, *rel ? "/" : "", e->d_name);
        if (strcmp(r, "miyoo/app/.tmp_update") == 0 || strcmp(r, "miyoo/app/MainUI") == 0)
            continue;
        snprintf(destino, sizeof(destino), "%s/%s", sis.raiz, r);
        struct stat st;
        if (lstat(origem, &st) != 0)
            ok = false;
        else if (S_ISDIR(st.st_mode))
            ok = mover_arvore(origem, r);
        else
            ok = criar_pastas_seguras(destino) && rename(origem, destino) == 0;
    }
    closedir(d);
    return ok;
}

static int api_atualizacao_estado(struct mg_connection *conn);

static int api_instalar(struct mg_connection *conn)
{
    pthread_mutex_lock(&trava_atu);
    bool pronto = atu.etapa == ATU_CONFIRMAR;
    pthread_mutex_unlock(&trava_atu);
    if (!pronto)
        return erro(conn, 409, "Não há atualização preparada. Envie o zip de novo.");
    int nivel = bateria();
    if (nivel >= 0 && nivel < BATERIA_MINIMA && !carregando()) {
        char msg[160];
        snprintf(msg, sizeof(msg), "Bateria em %d%%. Ligue o console na tomada para atualizar: a instalação leva alguns minutos.", nivel);
        return erro(conn, 409, msg);
    }
    char novo[MAX_CAMINHO + 16], de[MAX_CAMINHO * 2], para[MAX_CAMINHO * 2];
    caminho_area(novo, sizeof(novo), "novo");
    // 1. O que nao dispara nada sozinho
    bool ok = mover_arvore(novo, "");
    // 2. A pasta do instalador, inteira (sobra de uma tentativa antiga sai antes)
    snprintf(de, sizeof(de), "%s/miyoo/app/.tmp_update", novo);
    snprintf(para, sizeof(para), "%s/miyoo/app/.tmp_update", sis.raiz);
    if (ok) {
        apagar_tudo(para);
        ok = criar_pastas_seguras(para) && rename(de, para) == 0;
    }
    sync();
    // 3. A marca: o MainUI instalador. rename() nunca escreve por cima de um
    // MainUI montado (bind mount do runtime.sh): ali ele falha com EBUSY.
    snprintf(de, sizeof(de), "%s/miyoo/app/MainUI", novo);
    snprintf(para, sizeof(para), "%s/miyoo/app/MainUI", sis.raiz);
    if (ok)
        ok = rename(de, para) == 0;
    int motivo = errno;
    sync();
    if (!ok) {
        // Sem a marca, o boot segue o sistema atual; tira o que nao serve mais
        snprintf(para, sizeof(para), "%s/miyoo/app/.tmp_update", sis.raiz);
        apagar_tudo(para);
        apagar_tudo(sis.area);
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Não deu para colocar a atualização no lugar (%s). Nada mudou: o console continua na versão atual.",
                 strerror(motivo));
        falhar("%s", msg);
        return erro(conn, 500, msg);
    }
    apagar_tudo(sis.area);
    pthread_mutex_lock(&trava_atu);
    atu.etapa = ATU_PRONTA;
    pthread_mutex_unlock(&trava_atu);
    evento("Atualização pronta: reinicie o console");
    return api_atualizacao_estado(conn);
}

// Desfaz: durante a preparacao (a thread para no proximo pedaco), com o zip
// preparado ou com a atualizacao ja no lugar esperando o boot.
static int api_cancelar(struct mg_connection *conn)
{
    pthread_mutex_lock(&trava_atu);
    etapa_t e = atu.etapa;
    if (e == ATU_PREPARANDO)
        atu.cancelar = true;
    else if (e != ATU_RECEBENDO) {
        atu.etapa = ATU_NADA;
        atu.feito = atu.total = 0;
        atu.nova[0] = atu.erro[0] = '\0';
    }
    pthread_mutex_unlock(&trava_atu);
    if (e == ATU_RECEBENDO)
        return erro(conn, 409, "O zip ainda está chegando. Para cancelar, use o botão do envio.");
    if (e == ATU_CONFIRMAR || e == ATU_ERRO)
        apagar_tudo(sis.area);
    if (e == ATU_PRONTA || (e == ATU_NADA && atualizacao_pendente())) {
        // Primeiro a marca, depois o resto: o boot nunca acha meia atualizacao
        static const char *SOBRAS[] = {"miyoo/app/MainUI", "miyoo354/app/MainUI", "miyoo/app/.tmp_update",
                                       "RetroArch/retroarch.pak", "RetroArch/ra_package_version.txt"};
        for (size_t i = 0; i < sizeof(SOBRAS) / sizeof(SOBRAS[0]); i++) {
            char caminho[MAX_CAMINHO + 64];
            snprintf(caminho, sizeof(caminho), "%s/%s", sis.raiz, SOBRAS[i]);
            apagar_tudo(caminho);
            if (i == 0)
                sync();
        }
        sync();
        evento("Atualização cancelada");
    }
    return api_atualizacao_estado(conn);
}

static int zip_campo(const char *key, const char *filename, char *path, size_t pathlen, void *dados)
{
    (void)key;
    recebido_t *r = dados;
    if (!filename || !*filename || r->destino[0])
        return MG_FORM_FIELD_STORAGE_SKIP;
    caminho_area(r->destino, sizeof(r->destino), "pacote.zip.parcial");
    snprintf(path, pathlen, "%s", r->destino);
    return MG_FORM_FIELD_STORAGE_STORE;
}

static int api_atualizacao(struct mg_connection *conn)
{
    long long n = tamanho_pedido(conn), livre, total;
    char a[32], b[32], msg[256];
    if (n < 0)
        return erro(conn, 411, "Envio sem tamanho. Atualize o navegador e tente de novo.");
    if (n > MAX_ZIP_BYTES)
        return erro(conn, 413, "Arquivo grande demais para ser uma atualização do insertOS.");
    espaco(&livre, &total);
    // O zip e o que sai dele ficam no cartao ao mesmo tempo (cerca de 2x)
    if (livre >= 0 && livre < 2 * n + MARGEM_ESPACO) {
        snprintf(msg, sizeof(msg), "Falta espaço no cartão: a atualização precisa de %s livres e há %s.",
                 legivel(2 * n + MARGEM_ESPACO, a, sizeof(a)), legivel(livre, b, sizeof(b)));
        return erro(conn, 507, msg);
    }
    pthread_mutex_lock(&trava_atu);
    etapa_t e = atu.etapa;
    if (e != ATU_RECEBENDO && e != ATU_PREPARANDO) {
        atu.etapa = ATU_RECEBENDO;
        atu.feito = atu.total = 0;
        atu.nova[0] = atu.erro[0] = '\0';
        atu.cancelar = false;
    }
    pthread_mutex_unlock(&trava_atu);
    if (e == ATU_RECEBENDO || e == ATU_PREPARANDO)
        return erro(conn, 409, "Já tem uma atualização chegando.");
    apagar_tudo(sis.area); // uma preparada antes sai: vale a mais nova
    mkdir(sis.area, 0755);
    evento("Recebendo atualização do insertOS");

    recebido_t r = {0};
    struct mg_form_data_handler fdh = {zip_campo, bios_valor, bios_guardado, &r};
    mg_handle_form_request(conn, &fdh);
    char final[MAX_CAMINHO + 32];
    caminho_area(final, sizeof(final), "pacote.zip");
    if (!r.destino[0] || !r.guardado || r.tam <= 0 || rename(r.destino, final) != 0) {
        apagar_tudo(sis.area);
        pthread_mutex_lock(&trava_atu);
        atu.etapa = ATU_NADA;
        pthread_mutex_unlock(&trava_atu);
        return erro(conn, 400, r.destino[0] ? "O envio parou no meio. Tente de novo." : "Escolha o zip da atualização.");
    }
    pthread_mutex_lock(&trava_atu);
    atu.etapa = ATU_PREPARANDO;
    pthread_mutex_unlock(&trava_atu);
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &at, preparar, NULL) != 0)
        falhar("Sem memória para preparar a atualização.");
    pthread_attr_destroy(&at);
    return api_atualizacao_estado(conn);
}

static void atualizacao_json(texto_t *b)
{
    char atual[64];
    versao_atual(atual, sizeof(atual));
    pthread_mutex_lock(&trava_atu);
    if (atu.etapa == ATU_NADA && sis.raiz && atualizacao_pendente()) {
        // De uma sessao anterior, ainda sem reiniciar (zips antigos nao tem version.txt)
        char caminho[MAX_CAMINHO + 64];
        snprintf(caminho, sizeof(caminho), "%s/miyoo/app/.tmp_update/version.txt", sis.raiz);
        primeira_linha(caminho, atu.nova, sizeof(atu.nova));
        atu.etapa = ATU_PRONTA;
    }
    tput(b, "\"atualizacao\":{\"etapa\":\"%s\",\"feito\":%lld,\"total\":%lld,\"atual\":", ETAPAS[atu.etapa],
         atu.feito, atu.total);
    tstr(b, atual);
    tput(b, ",\"nova\":");
    tstr(b, atu.nova);
    tput(b, ",\"erro\":");
    tstr(b, atu.erro);
    tput(b, "}");
    pthread_mutex_unlock(&trava_atu);
}

static int api_atualizacao_estado(struct mg_connection *conn)
{
    texto_t b = {0};
    tput(&b, "{");
    atualizacao_json(&b);
    tput(&b, "}");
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
        atualizacao_json(&b);
        tput(&b, ",");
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
    snprintf(sis.desempenho, sizeof(sis.desempenho), "%s.desempenho", sis.estado ? sis.estado : "");
    if (!sis.raiz)
        return;
    // Sobras de uma sessao anterior (energia cortada, Conectar fechado no
    // meio): zip pela metade, preparacao pela metade, BIOS chegando. Uma
    // atualizacao ja no lugar (a marca escrita) fica: o boot instala.
    snprintf(sis.area, sizeof(sis.area), "%s/%s", sis.raiz, PASTA_ATUALIZACAO);
    apagar_tudo(sis.area);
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
    if (post && strcmp(uri, "/api/sistema/desempenho") == 0)
        return api_desempenho_jogo(conn);
    if (!sis.raiz)
        return erro(conn, 404, "Indisponível neste console.");
    if (post && strcmp(uri, "/api/sistema/bios") == 0)
        return api_bios(conn);
    if (post && strcmp(uri, "/api/sistema/bios/remover") == 0)
        return api_bios_remover(conn);
    if (get && strcmp(uri, "/api/sistema/atualizacao") == 0)
        return api_atualizacao_estado(conn);
    if (post && strcmp(uri, "/api/sistema/atualizacao") == 0)
        return api_atualizacao(conn);
    if (post && strcmp(uri, "/api/sistema/atualizacao/instalar") == 0)
        return api_instalar(conn);
    if (post && strcmp(uri, "/api/sistema/atualizacao/cancelar") == 0)
        return api_cancelar(conn);
    return erro(conn, 404, "Página não encontrada.");
}
