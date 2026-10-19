// Capas do SteamGridDB pelo console (sgdb.h). Mesmos pedidos que a pagina do
// celular fazia pelo insertServidor, agora direto do launcher:
//
//   busca   <base>/search/autocomplete/<nome>
//   grades  <base>/grids/game/<id>?dimensions=...&types=static&mimes=image/png&nsfw=false
//   icones  <base>/icons/game/<id>?types=static&mimes=image/png&nsfw=false
//   herois  <base>/heroes/game/<id>?dimensions=...&types=static&mimes=image/png&nsfw=false
//   imagem  <cdn>/grid/<arquivo>.png (so do CDN do SteamGridDB)
//
// Capas por formato, de acordo com o label do cartucho do sistema:
//   quadrado (GB, GBC, PICO-8): grades 1:1 (512 e 1024) e depois os icones do
//     SteamGridDB, que sao 1:1; se o jogo nao tem nenhum, grades verticais 2:3;
//   vertical (cartucho insert): grades 2:3 (600x900 e parecidas) e, se nao
//     houver, as quadradas e os icones;
//   largo (GBA): grades 460x215 e 920x430, quase 2:1 como o label, e os herois
//     (banners 1600x650 e 1920x620, de 2,5:1 a 3:1).
// A arte que nao tem a proporcao do label e reposicionada nas Opcoes do jogo.
// So PNG: o SDL_image do aparelho nao abre JPEG ("JPEG images are not
// supported"), entao a previa e a propria imagem (as miniaturas do CDN sao
// quase sempre JPEG) e aplicar nao baixa de novo.
//
// O curl do Onion roda num processo filho, com o pacote de CAs do cartao. A
// chave vai pela entrada padrao (-K -), nunca na linha de comando, que
// aparece no `ps`. A saida chega por um pipe sem bloqueio, lido a cada quadro;
// B mata o curl. INSERT_SGDB_BASE e INSERT_SGDB_CDN apontam para um servidor
// falso nos testes (tools/simulador/sgdb_falso.py).
//
// A capa vai para a imagem do cartao (<pasta da ROM>/Imgs/<nome>.png), inteira
// e com ao menos 240 px por lado: o launcher corta no tamanho do label do
// cartucho em uso, na posicao escolhida em Opcoes > Posicionar arte.

#define _GNU_SOURCE // memrchr
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <SDL/SDL_image.h>

#include "cJSON.h"
#include "interface.h"
#include "keymap.h"
#include "registro_launcher.h"
#include "sgdb.h"
#include "teclado.h"

#define SGDB_SISTEMA "/mnt/SDCARD/.tmp_update" // $sysdir do Onion: curl, CAs e a chave
#define SGDB_RESPOSTA_MAX (8 << 20)            // capa de 1024 px em PNG: ~1,5 MB; folga
#define SGDB_TEMPO "20"                        // s por pedido
#define SGDB_GRADES_MAX 20                     // capas por jogo
#define SGDB_LOTE_NOMES 3                      // jogos sem capa listados no resumo

// ------------------------------------------------------------------ caminhos

static const char *sgdb_base(void)
{
    const char *b = getenv("INSERT_SGDB_BASE"); // so para teste com servidor falso
    return b ? b : "https://www.steamgriddb.com/api/v2";
}

static const char *sgdb_cdn(void)
{
    const char *c = getenv("INSERT_SGDB_CDN");
    return c ? c : "https://cdn2.steamgriddb.com/";
}

// A pagina do celular grava a chave em config/steamgriddb.key; no simulador,
// na pasta de dados dele (INSERT_DADOS), como o tools/simulador/conectar.sh.
static void caminho_chave(char *saida, size_t n)
{
    const char *dados = getenv("INSERT_DADOS");
    if (dados)
        snprintf(saida, n, "%s/steamgriddb.key", dados);
    else
        snprintf(saida, n, "%s/config/steamgriddb.key", SGDB_SISTEMA);
}

// So letras, numeros, "-" e "_" (a chave e hex de 32): nada que quebre a
// linha de configuracao do curl.
static bool ler_chave(char *chave, size_t n)
{
    char arq[MAX_CAMINHO];
    caminho_chave(arq, sizeof(arq));
    ler_arquivo(arq, chave, n);
    chave[strcspn(chave, "\r\n\t ")] = '\0';
    for (char *c = chave; *c; c++)
        if (!isalnum((unsigned char)*c) && *c != '-' && *c != '_') {
            *chave = '\0';
            break;
        }
    return *chave != '\0';
}

// CAs do Onion: no aparelho em $sysdir/etc/ssl; no simulador, no repo.
static void caminho_ca(char *saida, size_t n)
{
    const char *raiz = getenv("INSERT_RAIZ");
    if (raiz)
        snprintf(saida, n, "%s/static/build/.tmp_update/etc/ssl/cacert.pem", raiz);
    else
        snprintf(saida, n, "%s/etc/ssl/cacert.pem", SGDB_SISTEMA);
}

// ------------------------------------------------------------------- pedido
//
// Um pedido por vez. O filho e o curl; o corpo chega pelo pipe e, no fim,
// "-w" acrescenta "\n<codigo HTTP>".

typedef enum { PED_NADA,
               PED_BUSCA,
               PED_GRADES,
               PED_PREVIA, // imagem de uma grade, para a previa (e para aplicar)
               PED_IMAGEM  // imagem da capa no lote
} pedido_tipo_t;

static struct {
    pedido_tipo_t tipo;
    int alvo; // PED_PREVIA: indice da grade
    bool com_chave;
    pid_t pid;
    int fd;
    char *buf;
    size_t n, cap;
    int codigo, http; // saida do curl e codigo HTTP, quando termina
} ped = {.pid = -1, .fd = -1};

static SDL_TimerID tique;

static Uint32 tique_sgdb(Uint32 intervalo, void *param)
{
    (void)param;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
    return intervalo;
}

static void cancelar_pedido(void)
{
    if (ped.pid > 0) {
        kill(ped.pid, SIGKILL);
        waitpid(ped.pid, NULL, 0);
    }
    if (ped.fd >= 0)
        close(ped.fd);
    ped.pid = ped.fd = -1;
    ped.tipo = PED_NADA;
    ped.n = 0;
}

static bool pedir(pedido_tipo_t tipo, int alvo, const char *url, bool com_chave)
{
    char chave[128] = "", ca[MAX_CAMINHO], curl[MAX_CAMINHO];
    cancelar_pedido();
    if (com_chave && !ler_chave(chave, sizeof(chave)))
        return false;
    caminho_ca(ca, sizeof(ca));
    snprintf(curl, sizeof(curl), "%s/bin/curl", SGDB_SISTEMA);
    bool tem_ca = existe(ca);
    const char *programa = existe(curl) ? curl : "curl"; // no PC, o do sistema

    // O curl pode sair antes de ler a chave: escrever no pipe fechado nao
    // deve derrubar o launcher.
    signal(SIGPIPE, SIG_IGN);
    int entrada[2], saida[2];
    if (pipe(entrada) != 0)
        return false;
    if (pipe(saida) != 0) {
        close(entrada[0]);
        close(entrada[1]);
        return false;
    }
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        dup2(entrada[0], 0);
        dup2(saida[1], 1);
        close(entrada[0]);
        close(entrada[1]);
        close(saida[0]);
        close(saida[1]);
        int nulo = open("/dev/null", O_WRONLY);
        if (nulo >= 0)
            dup2(nulo, 2);
        const char *args[20];
        int k = 0;
        args[k++] = "curl";
        args[k++] = "-sS";
        args[k++] = "-L";
        args[k++] = "--max-time";
        args[k++] = SGDB_TEMPO;
        args[k++] = "--max-filesize";
        args[k++] = "8388608";
        if (tem_ca) {
            args[k++] = "--cacert";
            args[k++] = ca;
        }
        args[k++] = "-K"; // configuracao (o cabecalho com a chave) pela entrada padrao
        args[k++] = "-";
        args[k++] = "-w";
        args[k++] = "\n%{http_code}";
        args[k++] = url;
        args[k] = NULL;
        execvp(programa, (char *const *)args);
        _exit(127);
    }
    close(entrada[0]);
    close(saida[1]);
    if (pid < 0) {
        close(entrada[1]);
        close(saida[0]);
        return false;
    }
    if (*chave)
        dprintf(entrada[1], "header = \"Authorization: Bearer %s\"\n", chave);
    memset(chave, 0, sizeof(chave));
    close(entrada[1]);
    fcntl(saida[0], F_SETFL, O_NONBLOCK);
    fcntl(saida[0], F_SETFD, FD_CLOEXEC); // outros filhos (Conectar) nao herdam o pipe

    ped.tipo = tipo;
    ped.alvo = alvo;
    ped.com_chave = com_chave;
    ped.pid = pid;
    ped.fd = saida[0];
    ped.n = 0;
    if (!tique)
        tique = SDL_AddTimer(SGDB_LEITURA, tique_sgdb, NULL);
    return true;
}

// Le o que chegou. Devolve true quando o curl terminou (codigo e http prontos).
static bool ler_pedido(void)
{
    if (ped.fd < 0)
        return false;
    for (;;) {
        if (ped.n + 1 >= ped.cap) {
            size_t cap = ped.cap ? ped.cap * 2 : 64 << 10;
            char *novo = cap <= SGDB_RESPOSTA_MAX * 2 ? realloc(ped.buf, cap) : NULL;
            if (!novo) { // grande demais (ou sem memoria): vira erro do curl
                cancelar_pedido();
                ped.codigo = 63;
                ped.http = 0;
                return true;
            }
            ped.buf = novo;
            ped.cap = cap;
        }
        ssize_t r = read(ped.fd, ped.buf + ped.n, ped.cap - ped.n - 1);
        if (r > 0) {
            ped.n += r;
            continue;
        }
        if (r < 0 && errno == EINTR)
            continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return false;
        break; // fim
    }
    close(ped.fd);
    ped.fd = -1;
    int st = 0;
    waitpid(ped.pid, &st, 0);
    ped.pid = -1;
    ped.codigo = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    ped.buf[ped.n] = '\0';
    // memrchr: a imagem tem bytes nulos
    char *ultima = ped.n ? memrchr(ped.buf, '\n', ped.n) : NULL;
    ped.http = ultima ? atoi(ultima + 1) : 0;
    if (ultima)
        ped.n = ultima - ped.buf;
    ped.buf[ped.n] = '\0';
    return true;
}

typedef enum { RES_OK,
               RES_VAZIO,        // 404: jogo sem capas, nada encontrado
               RES_SEM_INTERNET, // curl nao resolveu o nome, nao conectou ou esgotou o tempo
               RES_CHAVE,        // 401/403 com a chave
               RES_SEM_CURL,
               RES_FALHA,   // outro erro do curl (TLS, resposta grande demais)
               RES_RESPOSTA // HTTP inesperado
} resultado_t;

static resultado_t resultado_do_curl(void)
{
    if (ped.codigo == 127)
        return RES_SEM_CURL;
    if (ped.codigo == 6 || ped.codigo == 7 || ped.codigo == 28)
        return RES_SEM_INTERNET;
    if (ped.codigo != 0)
        return RES_FALHA;
    if ((ped.http == 401 || ped.http == 403) && ped.com_chave)
        return RES_CHAVE;
    if (ped.http == 404)
        return RES_VAZIO;
    return ped.http == 200 ? RES_OK : RES_RESPOSTA;
}

// Como terminou o pedido; o que falhou vai para o registro de uso, com o porque
static resultado_t resultado(void)
{
    static const char *PEDIDO[] = {"nada", "busca", "grades", "previa", "imagem"};
    static const char *MOTIVO[] = {"ok", "vazio", "sem_internet", "chave_recusada", "sem_curl", "falha", "resposta"};
    resultado_t r = resultado_do_curl();
    if (r != RES_OK && r != RES_VAZIO)
        registro_resultado(REG_LAUNCHER, "capa_busca", MOTIVO[r], REGISTRO_SEM_MS, "pedido=%s curl=%d http=%d",
                           PEDIDO[ped.tipo], ped.codigo, ped.http);
    return r;
}

// Erros que valem para todos os pedidos seguintes: o lote para.
static bool erro_geral(resultado_t r) { return r == RES_SEM_INTERNET || r == RES_CHAVE || r == RES_SEM_CURL || r == RES_FALHA; }

typedef struct {
    const char *linha[3];
    icone_t icone;
} aviso_t;

static aviso_t aviso_erro(resultado_t r)
{
    switch (r) {
    case RES_SEM_INTERNET:
        return (aviso_t){{"Sem internet.", "Ligue o Wi-Fi em Ajustes.", ""}, IC_WIFI};
    case RES_CHAVE:
        return (aviso_t){{"O SteamGridDB recusou a chave.", "Confira a chave pelo celular:", "Conectar celular, aba Ajustes."},
                         IC_CAPAS};
    case RES_SEM_CURL:
        return (aviso_t){{"curl não encontrado no console.", "", ""}, IC_CAPAS};
    case RES_RESPOSTA:
        return (aviso_t){{"O SteamGridDB não respondeu direito.", "Tente de novo daqui a pouco.", ""}, IC_CAPAS};
    default:
        return (aviso_t){{"Não deu para falar com o SteamGridDB.", "Tente de novo daqui a pouco.", ""}, IC_CAPAS};
    }
}

static const aviso_t AVISO_SEM_CHAVE = {
    {"Falta a chave do SteamGridDB.", "Cadastre a chave pelo celular:", "Conectar celular, aba Ajustes."}, IC_CAPAS};

// -------------------------------------------------------------------- texto

static void url_codificar(const char *s, char *saida, size_t n)
{
    size_t k = 0;
    for (; *s && k + 4 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~')
            saida[k++] = c;
        else
            k += snprintf(saida + k, n - k, "%%%02X", c);
    }
    saida[k] = '\0';
}

// So imagens do CDN do SteamGridDB, com nome simples.
static bool url_do_cdn(const char *url)
{
    const char *cdn = sgdb_cdn();
    size_t k = strlen(cdn);
    return strncmp(url, cdn, k) == 0 && !strstr(url, "..") &&
           strspn(url + k, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/._-") == strlen(url + k);
}

// Nome para a busca, como a pagina fazia: "Legend of Zelda, The - Link's
// Awakening" vira "The Legend of Zelda: Link's Awakening".
static void termo_busca(const char *nome, char *saida, size_t n)
{
    char tmp[MAX_NOME * 2];
    const char *the = NULL;
    for (const char *p = strstr(nome, ", The"); p; p = strstr(p + 1, ", The"))
        if (p > nome && !isalnum((unsigned char)p[5]))
            the = p;
    if (the)
        snprintf(tmp, sizeof(tmp), "The %.*s%s", (int)(the - nome), nome, the + 5);
    else
        snprintf(tmp, sizeof(tmp), "%s", nome);
    size_t k = 0;
    for (const char *p = tmp; *p && k + 2 < n; p++) {
        if (strncmp(p, " - ", 3) == 0) {
            saida[k++] = ':';
            saida[k++] = ' ';
            p += 2;
        }
        else
            saida[k++] = *p;
    }
    saida[k] = '\0';
}

// Para comparar nomes: so letras e numeros, minusculas, sem acento
// ("Pokémon Crystal Version" == "Pokemon: Crystal Version").
static void normalizar(const char *s, char *saida, size_t n)
{
    static const char LATIN[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; // U+00C0 a U+00FF
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && k + 1 < n; p++) {
        unsigned char c = *p;
        if (c == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF)
            c = LATIN[*++p - 0x80];
        else if (c >= 0x80)
            continue;
        if (isalnum(c))
            saida[k++] = tolower(c);
    }
    saida[k] = '\0';
}

// Texto que veio da API, numa linha so.
static void copiar_texto(char *saida, size_t n, const cJSON *v)
{
    snprintf(saida, n, "%s", cJSON_IsString(v) ? v->valuestring : "");
    for (char *c = saida; *c; c++)
        if ((unsigned char)*c < 0x20)
            *c = ' ';
}

// ---------------------------------------------------------------- respostas

typedef struct {
    int id;
    char nome[MAX_NOME];
    int ano; // 0: sem data
} achado_t;

typedef struct {
    char url[MAX_CAMINHO];
    char autor[64];
    SDL_Surface *label;    // a capa inteira (decodificar_capa): previa e o que se grava
    SDL_Surface *cartucho; // cartucho em foco com a imagem, para a tela
    const char *erro;      // previa que nao veio
} grade_t;

// Devolve quantos jogos leu, ou -1 se a resposta nao e JSON.
static int ler_achados(achado_t *out, int max)
{
    cJSON *raiz = cJSON_ParseWithLength(ped.buf, ped.n);
    if (!raiz)
        return -1;
    int n = 0;
    const cJSON *g;
    cJSON_ArrayForEach(g, cJSON_GetObjectItemCaseSensitive(raiz, "data"))
    {
        if (n == max)
            break;
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(g, "id");
        const cJSON *nome = cJSON_GetObjectItemCaseSensitive(g, "name");
        const cJSON *data = cJSON_GetObjectItemCaseSensitive(g, "release_date");
        if (!cJSON_IsNumber(id) || !cJSON_IsString(nome))
            continue;
        out[n].id = id->valueint;
        copiar_texto(out[n].nome, sizeof(out[n].nome), nome);
        out[n].ano = 0;
        if (cJSON_IsNumber(data) && data->valuedouble > 0) {
            time_t t = (time_t)data->valuedouble;
            struct tm tm;
            if (gmtime_r(&t, &tm))
                out[n].ano = tm.tm_year + 1900;
        }
        n++;
    }
    cJSON_Delete(raiz);
    return n;
}

// So o endereco e o autor de cada grade PNG do CDN.
// min_lado: descarta imagens menores (so quando o JSON diz a largura)
static int grades_brutas; // quantas imagens o ultimo ler_grades recebeu, antes de filtrar (registro de uso)

static int ler_grades(grade_t *out, int max, int min_lado)
{
    cJSON *raiz = cJSON_ParseWithLength(ped.buf, ped.n);
    if (!raiz)
        return -1;
    int n = 0;
    grades_brutas = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(raiz, "data"));
    const cJSON *g;
    cJSON_ArrayForEach(g, cJSON_GetObjectItemCaseSensitive(raiz, "data"))
    {
        if (n == max)
            break;
        const cJSON *url = cJSON_GetObjectItemCaseSensitive(g, "url");
        const cJSON *mime = cJSON_GetObjectItemCaseSensitive(g, "mime");
        const cJSON *autor = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(g, "author"), "name");
        const cJSON *largura = cJSON_GetObjectItemCaseSensitive(g, "width");
        if (!cJSON_IsString(url) || !url_do_cdn(url->valuestring) || strlen(url->valuestring) >= MAX_CAMINHO ||
            (cJSON_IsString(mime) && strcmp(mime->valuestring, "image/png") != 0) ||
            (cJSON_IsNumber(largura) && largura->valueint < min_lado))
            continue;
        memset(&out[n], 0, sizeof(out[n]));
        snprintf(out[n].url, sizeof(out[n].url), "%s", url->valuestring);
        copiar_texto(out[n].autor, sizeof(out[n].autor), autor);
        n++;
    }
    cJSON_Delete(raiz);
    return n;
}

// O resultado com o mesmo nome do jogo; sem nenhum, o primeiro (o mais relevante).
static int melhor_achado(const achado_t *a, int n, const char *termo)
{
    char alvo[MAX_NOME * 2], nome[MAX_NOME * 2];
    normalizar(termo, alvo, sizeof(alvo));
    for (int i = 0; i < n; i++) {
        normalizar(a[i].nome, nome, sizeof(nome));
        if (strcmp(nome, alvo) == 0)
            return i;
    }
    return 0;
}

static void url_busca(const char *termo, char *url, size_t n)
{
    char cod[MAX_NOME * 3];
    url_codificar(termo, cod, sizeof(cod));
    snprintf(url, n, "%s/search/autocomplete/%s", sgdb_base(), cod);
}

typedef enum { FONTE_QUADRADA,
               FONTE_ICONE,
               FONTE_VERTICAL,
               FONTE_LARGA,
               FONTE_HEROI } fonte_t;

static const char *const FONTE_NOME[] = {"quadrada", "icone", "vertical", "larga", "heroi"}; // ordem de fonte_t

// Registro de uso: o que a busca devolveu (para saber quais jogos ficam sem capa e por que)
static void reg_achados(const char *modo, const char *termo, const achado_t *a, int n, int escolhido)
{
    char alvo[MAX_NOME * 2], nome[MAX_NOME * 2];
    normalizar(termo, alvo, sizeof(alvo));
    normalizar(a[escolhido].nome, nome, sizeof(nome));
    registro_evento(REG_LAUNCHER, "capa_achados", "modo=%s termo=%s achados=%d nome_exato=%d escolhido=%s", modo, termo,
                    n, strcmp(alvo, nome) == 0, a[escolhido].nome);
}

static void reg_grades(const char *modo, fonte_t fonte, int aceitas)
{
    registro_evento(REG_LAUNCHER, "capa_grades", "modo=%s fonte=%s recebidas=%d aceitas=%d", modo, FONTE_NOME[fonte],
                    grades_brutas, aceitas);
}

typedef struct {
    fonte_t fonte;
    int grupo; // passos do mesmo grupo se somam; o proximo grupo so entra se o anterior veio vazio
} passo_t;

static const passo_t PLANO_QUADRADO[] = {{FONTE_QUADRADA, 0}, {FONTE_ICONE, 0}, {FONTE_VERTICAL, 1}};
static const passo_t PLANO_VERTICAL[] = {{FONTE_VERTICAL, 0}, {FONTE_QUADRADA, 1}, {FONTE_ICONE, 1}};
static const passo_t PLANO_LARGO[] = {{FONTE_LARGA, 0}, {FONTE_HEROI, 0}};

#define LADO_MIN_ICONE 128 // icones menores que isso ficam borrados no label

// O que buscar, e em que ordem, para o label do cartucho do sistema (pela
// proporcao do label: largo >= 3:2, vertical <= 2:3, o resto quadrado).
static const passo_t *plano_do_sistema(sistema_t s, int *n)
{
    SDL_Rect lb = moldes[s].label_foco;
    if (lb.w * 2 >= lb.h * 3) {
        *n = (int)(sizeof(PLANO_LARGO) / sizeof(PLANO_LARGO[0]));
        return PLANO_LARGO;
    }
    if (lb.w * 3 <= lb.h * 2) {
        *n = (int)(sizeof(PLANO_VERTICAL) / sizeof(PLANO_VERTICAL[0]));
        return PLANO_VERTICAL;
    }
    *n = (int)(sizeof(PLANO_QUADRADO) / sizeof(PLANO_QUADRADO[0]));
    return PLANO_QUADRADO;
}

static void url_fonte(int id, fonte_t f, char *url, size_t n)
{
    // Sem o heroi de 3840x1240: o PNG passa de 8 MB (SGDB_RESPOSTA_MAX)
    static const char *const DIMENSOES[] = {"512x512,1024x1024", NULL, "600x900,342x482,660x930", "460x215,920x430",
                                            "1600x650,1920x620"};
    if (f == FONTE_ICONE)
        snprintf(url, n, "%s/icons/game/%d?types=static&mimes=image/png&nsfw=false", sgdb_base(), id);
    else
        snprintf(url, n, "%s/%s/game/%d?dimensions=%s&types=static&mimes=image/png&nsfw=false", sgdb_base(),
                 f == FONTE_HEROI ? "heroes" : "grids", id, DIMENSOES[f]);
}

// Imagem baixada -> a que se guarda e se mostra. Sem recorte: a imagem inteira,
// reduzida para ter ao menos CAPA_CAIXA px nos dois lados (nunca ampliada),
// porque quem corta e o launcher, na posicao que a pessoa escolheu em
// Posicionar arte. Partes transparentes ficam sobre preto, como num label
// impresso.
#define CAPA_CAIXA 240

static SDL_Surface *decodificar_capa(void)
{
    SDL_RWops *rw = SDL_RWFromConstMem(ped.buf, (int)ped.n);
    SDL_Surface *img = rw ? IMG_Load_RW(rw, 1) : NULL;
    if (!img) {
        registro_resultado(REG_LAUNCHER, "erro_imagem", "falha", REGISTRO_SEM_MS,
                           "arquivo=steamgriddb motivo=%s bytes=%zu", IMG_GetError(), ped.n);
        return NULL;
    }
    if (img->flags & SDL_SRCALPHA) {
        SDL_Surface *opaca = superficie_32(img->w, img->h);
        SDL_FillRect(opaca, NULL, mapear(opaca, PRETO));
        SDL_BlitSurface(img, NULL, opaca, NULL);
        SDL_FreeSurface(img);
        img = opaca;
    }
    double escala = fmax(CAPA_CAIXA / (double)img->w, CAPA_CAIXA / (double)img->h);
    if (escala >= 1)
        return img;
    SDL_Surface *capa = escalar_preencher(img, (int)ceil(img->w * escala), (int)ceil(img->h * escala));
    SDL_FreeSurface(img);
    return capa;
}

// Grava a capa como a imagem do cartao do jogo (arquivo temporario e rename:
// sem PNG pela metade se faltar energia).
static bool gravar_capa(const jogo_t *j, SDL_Surface *label)
{
    char img[MAX_CAMINHO * 2], tmp[MAX_CAMINHO * 2 + 8];
    caminho_imagem(j->caminho, img, sizeof(img));
    char *barra = strrchr(img, '/');
    if (barra) {
        *barra = '\0';
        mkdir(img, 0755); // a pasta Imgs pode nao existir ainda
        *barra = '/';
    }
    Uint8 *rgba = malloc((size_t)label->w * label->h * 4);
    if (!rgba)
        return false;
    SDL_LockSurface(label);
    for (int y = 0; y < label->h; y++) {
        Uint32 *px = (Uint32 *)((Uint8 *)label->pixels + y * label->pitch);
        for (int x = 0; x < label->w; x++) {
            Uint8 *d = rgba + ((size_t)y * label->w + x) * 4;
            SDL_GetRGB(px[x], label->format, &d[0], &d[1], &d[2]);
            d[3] = 255;
        }
    }
    SDL_UnlockSurface(label);
    snprintf(tmp, sizeof(tmp), "%s.tmp", img);
    bool ok = salvar_png(tmp, rgba, label->w, label->h) && rename(tmp, img) == 0;
    if (!ok)
        remove(tmp);
    free(rgba);
    return ok;
}

// -------------------------------------------------------------------- estado

typedef enum { ET_FECHADO,
               ET_MENSAGEM, // aviso ou erro; B volta para `volta`
               ET_ESPERA,   // pedido em andamento; B cancela e volta para `volta`
               ET_LISTA,    // jogos encontrados
               ET_DIGITAR,  // teclado na tela: a pessoa digita o nome a buscar
               ET_GRADES,   // capas sobre o cartucho
               ET_LOTE,     // buscar capas para todos
               ET_LOTE_FIM } etapa_t;

static etapa_t etapa = ET_FECHADO, volta = ET_FECHADO;
static const char *titulo = "SteamGridDB";
static char aviso[3][160]; // ET_MENSAGEM
static icone_t aviso_icone;
static bool aviso_e_erro;
static bool aviso_digitar;                                // o aviso oferece X Digitar nome (busca sem resultado)
static etapa_t digitar_volta;                             // para onde B/cancelar volta do teclado
static char espera_msg[64], espera_detalhe[MAX_NOME + 8]; // ET_ESPERA

static int jogo_idx = -1; // jogo das Opcoes
static const char *arq_capas;
static char termo[MAX_NOME];
static achado_t achados[SGDB_LISTA_MAX];
static int num_achados, achado_sel;
static grade_t grades[SGDB_GRADES_MAX];
static int num_grades, grade_sel;
static bool aplicar_pendente; // A antes da previa chegar: aplica quando ela vier
static bool trocou;
static SDL_Surface *cartucho_vazio; // molde com o label liso, enquanto a previa nao vem

// Lote
static int lote[MAX_JOGOS], lote_n, lote_i, lote_aplicadas, lote_sem_capa;
static char lote_sem_nomes[SGDB_LOTE_NOMES][MAX_NOME];
static bool lote_parado, lote_erro;
static long long lote_desde; // registro de uso: quanto o lote levou
static aviso_t lote_aviso;
static SDL_Surface *lote_cartucho; // ultima capa aplicada (ou o jogo atual, antes da primeira)
static int lote_cartucho_idx = -1;
static int lote_id;               // jogo do SteamGridDB que o lote esta buscando
static const passo_t *lote_plano; // fontes de capa do jogo do lote, na ordem
static int lote_plano_n, lote_plano_i;

static void mostrar_aviso(aviso_t a, bool erro, etapa_t depois)
{
    aviso_digitar = false;
    for (int i = 0; i < 3; i++)
        snprintf(aviso[i], sizeof(aviso[i]), "%s", a.linha[i]);
    aviso_icone = a.icone;
    aviso_e_erro = erro;
    volta = depois;
    etapa = ET_MENSAGEM;
}

static void esperar(const char *msg, const char *detalhe, etapa_t depois)
{
    snprintf(espera_msg, sizeof(espera_msg), "%s", msg);
    snprintf(espera_detalhe, sizeof(espera_detalhe), "“%s”", detalhe);
    volta = depois;
    etapa = ET_ESPERA;
}

static void liberar_grades(void)
{
    for (int i = 0; i < num_grades; i++) {
        if (grades[i].label)
            SDL_FreeSurface(grades[i].label);
        if (grades[i].cartucho)
            SDL_FreeSurface(grades[i].cartucho);
    }
    num_grades = grade_sel = 0;
    aplicar_pendente = false;
}

static void trocar_lote_cartucho(SDL_Surface *c, int idx)
{
    if (lote_cartucho)
        SDL_FreeSurface(lote_cartucho);
    lote_cartucho = c;
    lote_cartucho_idx = idx;
}

void sgdb_fechar(void)
{
    cancelar_pedido();
    liberar_grades();
    trocar_lote_cartucho(NULL, -1);
    if (cartucho_vazio)
        SDL_FreeSurface(cartucho_vazio);
    cartucho_vazio = NULL;
    if (tique)
        SDL_RemoveTimer(tique);
    tique = NULL;
    free(ped.buf);
    ped.buf = NULL;
    ped.cap = 0;
    if (lote_aplicadas)
        sync(); // capas novas no cartao antes de a pessoa desligar
    lote_aplicadas = 0;
    etapa = ET_FECHADO;
}

bool sgdb_aberto(void) { return etapa != ET_FECHADO; }

bool sgdb_trocou_capa(void)
{
    bool t = trocou && etapa == ET_FECHADO;
    if (t)
        trocou = false;
    return t;
}

static void falha_pedido(etapa_t depois)
{
    mostrar_aviso((aviso_t){{"Não deu para buscar agora.", "Tente de novo daqui a pouco.", ""}, IC_CAPAS}, true, depois);
}

// ---------------------------------------------------------------- um jogo

static const passo_t *plano; // fontes de capa do jogo das Opcoes, na ordem
static int plano_n, plano_i;

static void pedir_passo(void)
{
    char url[MAX_CAMINHO];
    url_fonte(achados[achado_sel].id, plano[plano_i].fonte, url, sizeof(url));
    etapa_t depois = num_achados > 1 ? ET_LISTA : ET_FECHADO;
    if (!pedir(PED_GRADES, 0, url, true))
        falha_pedido(depois);
    else
        esperar("Buscando capas", achados[achado_sel].nome, depois);
}

static void buscar_grades(int i)
{
    achado_sel = i;
    liberar_grades();
    plano = plano_do_sistema(jogos[jogo_idx].sistema, &plano_n);
    plano_i = 0;
    pedir_passo();
}

// Baixa a previa da grade escolhida e, depois, das vizinhas (uma de cada lado).
static void proxima_previa(void)
{
    if (ped.pid > 0)
        return;
    static const int ORDEM[] = {0, 1, -1};
    for (size_t k = 0; k < sizeof(ORDEM) / sizeof(ORDEM[0]); k++) {
        int i = grade_sel + ORDEM[k];
        if (i < 0 || i >= num_grades || grades[i].label || grades[i].erro)
            continue;
        if (!pedir(PED_PREVIA, i, grades[i].url, false))
            grades[i].erro = "Não deu para baixar.";
        return;
    }
}

static void aplicar(grade_t *g)
{
    jogo_t *j = &jogos[jogo_idx];
    if (!gravar_capa(j, g->label)) {
        g->erro = "Não deu para gravar no cartão.";
        registro_resultado(REG_LAUNCHER, "capa_busca", "gravar", REGISTRO_SEM_MS, "pedido=%s", "aplicar");
        aplicar_pendente = false;
        return;
    }
    sync();
    j->capa = CAPA_CARTAO;                  // quem escolheu a capa quer ve-la no cartucho
    j->capa_x = j->capa_y = POSICAO_CENTRO; // capa nova, arte no centro
    salvar_capas(arq_capas, jogos, num_jogos);
    esvaziar_cache(); // o carrossel recompoe o cartucho com a capa nova
    trocou = true;
    registro_evento(REG_LAUNCHER, "capa_aplicada", "sistema=%s nome=%s fonte=steamgriddb", SISTEMAS[j->sistema].chave,
                    j->nome);
    sgdb_fechar(); // volta as Opcoes, que mostram a capa aplicada
}

void sgdb_abrir_jogo(int idx, const char *capas)
{
    char chave[128], url[MAX_CAMINHO];
    sgdb_fechar();
    titulo = "SteamGridDB";
    jogo_idx = idx;
    arq_capas = capas;
    num_achados = 0;
    termo_busca(jogos[idx].nome, termo, sizeof(termo));
    sistema_t s = jogos[idx].sistema;
    cartucho_vazio = copiar(moldes[s].foco);
    SDL_FillRect(cartucho_vazio, &moldes[s].label_foco, mapear(cartucho_vazio, COR_DESTAQUE));
    if (!ler_chave(chave, sizeof(chave))) {
        mostrar_aviso(AVISO_SEM_CHAVE, false, ET_FECHADO);
        registro_resultado(REG_LAUNCHER, "capa_busca", "sem_chave", REGISTRO_SEM_MS, "pedido=%s", "busca");
        return;
    }
    url_busca(termo, url, sizeof(url));
    if (!pedir(PED_BUSCA, 0, url, true))
        falha_pedido(ET_FECHADO);
    else
        esperar("Buscando", termo, ET_FECHADO);
}

static void concluir_busca(void)
{
    resultado_t r = resultado();
    int n = r == RES_OK ? ler_achados(achados, SGDB_LISTA_MAX) : r == RES_VAZIO ? 0
                                                                                : -1;
    if (r != RES_OK && r != RES_VAZIO) {
        mostrar_aviso(aviso_erro(r), true, ET_FECHADO);
        return;
    }
    if (n < 0) {
        mostrar_aviso(aviso_erro(RES_RESPOSTA), true, ET_FECHADO);
        return;
    }
    num_achados = n;
    if (n == 0) {
        char l1[160];
        snprintf(l1, sizeof(l1), "Nada encontrado para “%s”.", termo);
        registro_resultado(REG_LAUNCHER, "capa_busca", "nada_encontrado", REGISTRO_SEM_MS, "pedido=busca termo=%s",
                           termo);
        mostrar_aviso((aviso_t){{l1, "Tente digitar outro nome.", "Ou envie a imagem pelo celular."}, IC_CAPAS},
                      false, ET_FECHADO);
        aviso_digitar = true;
        return;
    }
    // Um resultado so, ou um com o mesmo nome do jogo: direto para as capas
    // (B volta a lista). Senao, a pessoa escolhe o jogo.
    char alvo[MAX_NOME * 2], nome[MAX_NOME * 2];
    achado_sel = melhor_achado(achados, n, termo);
    reg_achados("busca", termo, achados, n, achado_sel);
    normalizar(termo, alvo, sizeof(alvo));
    normalizar(achados[achado_sel].nome, nome, sizeof(nome));
    if (n == 1 || strcmp(alvo, nome) == 0)
        buscar_grades(achado_sel);
    else
        etapa = ET_LISTA;
}

static void concluir_grades(void)
{
    resultado_t r = resultado();
    etapa_t depois = num_achados > 1 ? ET_LISTA : ET_FECHADO;
    if (r != RES_OK && r != RES_VAZIO) {
        mostrar_aviso(aviso_erro(r), true, depois);
        return;
    }
    int n = r == RES_OK ? ler_grades(grades + num_grades, SGDB_GRADES_MAX - num_grades,
                                     plano[plano_i].fonte == FONTE_ICONE ? LADO_MIN_ICONE : 0)
                        : 0;
    if (n < 0) {
        mostrar_aviso(aviso_erro(RES_RESPOSTA), true, depois);
        return;
    }
    reg_grades("busca", plano[plano_i].fonte, n);
    num_grades += n;
    grade_sel = 0;
    // Mais uma fonte do mesmo grupo (grades e depois icones), ou, sem nada
    // ate aqui, o grupo seguinte (o outro formato).
    if (plano_i + 1 < plano_n && (plano[plano_i + 1].grupo == plano[plano_i].grupo || num_grades == 0)) {
        plano_i++;
        pedir_passo();
        return;
    }
    if (num_grades == 0) {
        bool largo = plano[0].fonte == FONTE_LARGA;
        registro_resultado(REG_LAUNCHER, "capa_busca", "sem_formato", REGISTRO_SEM_MS, "pedido=grades nome=%s",
                           jogos[jogo_idx].nome);
        mostrar_aviso((aviso_t){{largo ? "Nenhuma capa larga para este jogo." : "Nenhuma capa neste formato.",
                                 "Tente digitar outro nome.", "Ou envie a imagem pelo celular."},
                                IC_CAPAS},
                      false, depois);
        aviso_digitar = true;
        return;
    }
    etapa = ET_GRADES;
    proxima_previa();
}

static void concluir_previa(void)
{
    grade_t *g = &grades[ped.alvo];
    resultado_t r = resultado();
    if (r == RES_SEM_INTERNET)
        g->erro = "Sem internet.";
    else if (r != RES_OK)
        g->erro = "Não deu para baixar.";
    else if (!(g->label = decodificar_capa()))
        g->erro = "Não deu para abrir a imagem.";
    else
        g->cartucho = compor_foco(jogos[jogo_idx].sistema, jogos[jogo_idx].nome, g->label, POSICAO_CENTRO, POSICAO_CENTRO);
    if (aplicar_pendente && ped.alvo == grade_sel) {
        if (g->label) {
            aplicar(g);
            return;
        }
        aplicar_pendente = false;
    }
    proxima_previa();
}

// ------------------------------------------------------------------- lote

static int comparar_lote(const void *a, const void *b)
{
    const jogo_t *x = &jogos[*(const int *)a], *y = &jogos[*(const int *)b];
    if (x->sistema != y->sistema)
        return x->sistema - y->sistema;
    return strcasecmp(x->nome, y->nome);
}

static void lote_fim(void)
{
    const char *como = "ok";
    if (lote_erro)
        como = "erro";
    else if (lote_parado)
        como = "parado";
    registro_resultado(REG_LAUNCHER, "capas_lote", como, registro_fim(lote_desde),
                       "jogos=%d feitos=%d aplicadas=%d sem_capa=%d", lote_n, lote_i, lote_aplicadas, lote_sem_capa);
    cancelar_pedido();
    if (lote_aplicadas)
        sync();
    etapa = ET_LOTE_FIM;
}

static void lote_sem(void)
{
    if (lote_sem_capa < SGDB_LOTE_NOMES)
        snprintf(lote_sem_nomes[lote_sem_capa], MAX_NOME, "%s", jogos[lote[lote_i]].nome);
    lote_sem_capa++;
}

// Proximo jogo da lista: busca pelo nome.
static void lote_proximo(void)
{
    if (lote_i >= lote_n) {
        lote_fim();
        return;
    }
    const jogo_t *j = &jogos[lote[lote_i]];
    if (!lote_aplicadas)
        trocar_lote_cartucho(montar_previa(j->sistema, j), lote[lote_i]);
    char url[MAX_CAMINHO];
    termo_busca(j->nome, termo, sizeof(termo));
    url_busca(termo, url, sizeof(url));
    if (!pedir(PED_BUSCA, 0, url, true)) {
        lote_erro = true;
        lote_aviso = (aviso_t){{"Não deu para buscar agora.", "Tente de novo daqui a pouco.", ""}, IC_CAPAS};
        lote_fim();
    }
}

static void lote_avancar(void)
{
    lote_i++;
    lote_proximo();
}

// A fonte atual do lote veio sem capa: pede a proxima do plano. false: nao ha mais.
static bool lote_proxima_fonte(void)
{
    if (lote_plano_i + 1 >= lote_plano_n)
        return false;
    lote_plano_i++;
    char url[MAX_CAMINHO];
    url_fonte(lote_id, lote_plano[lote_plano_i].fonte, url, sizeof(url));
    if (!pedir(PED_GRADES, 0, url, true)) {
        lote_sem();
        lote_avancar();
    }
    return true;
}

// Um pedido do lote terminou: segue para o proximo passo do jogo ou o
// proximo jogo. Sem internet ou chave recusada, para tudo.
static void lote_concluir(void)
{
    resultado_t r = resultado();
    if (erro_geral(r)) {
        cancelar_pedido();
        if (lote_i == 0) { // logo no primeiro jogo: o aviso inteiro, como na busca de um jogo
            mostrar_aviso(aviso_erro(r), true, ET_FECHADO);
            return;
        }
        lote_erro = true;
        lote_aviso = aviso_erro(r);
        lote_fim();
        return;
    }
    const jogo_t *j = &jogos[lote[lote_i]];
    char url[MAX_CAMINHO];
    if (ped.tipo == PED_GRADES && r == RES_VAZIO && lote_proxima_fonte())
        return;
    if (r != RES_OK) {
        lote_sem();
        lote_avancar();
        return;
    }
    if (ped.tipo == PED_BUSCA) {
        achado_t a[SGDB_LISTA_MAX];
        int n = ler_achados(a, SGDB_LISTA_MAX);
        if (n <= 0) {
            lote_sem();
            lote_avancar();
            return;
        }
        int melhor = melhor_achado(a, n, termo);
        reg_achados("lote", termo, a, n, melhor);
        lote_id = a[melhor].id;
        lote_plano = plano_do_sistema(j->sistema, &lote_plano_n);
        lote_plano_i = 0;
        url_fonte(lote_id, lote_plano[0].fonte, url, sizeof(url));
        if (!pedir(PED_GRADES, 0, url, true)) {
            lote_sem();
            lote_avancar();
        }
        return;
    }
    if (ped.tipo == PED_GRADES) {
        grade_t g[1];
        int ng = ler_grades(g, 1, lote_plano[lote_plano_i].fonte == FONTE_ICONE ? LADO_MIN_ICONE : 0);
        reg_grades("lote", lote_plano[lote_plano_i].fonte, ng > 0 ? ng : 0);
        if (ng <= 0 && lote_proxima_fonte())
            return;
        if (ng <= 0 || !pedir(PED_IMAGEM, 0, g[0].url, false)) {
            lote_sem();
            lote_avancar();
        }
        return;
    }
    SDL_Surface *label = decodificar_capa();
    if (label && gravar_capa(j, label)) {
        lote_aplicadas++;
        esvaziar_cache();
        trocar_lote_cartucho(compor_foco(j->sistema, j->nome, label, POSICAO_CENTRO, POSICAO_CENTRO), lote[lote_i]);
    }
    else
        lote_sem();
    if (label)
        SDL_FreeSurface(label);
    lote_avancar();
}

void sgdb_abrir_lote(void)
{
    char chave[128];
    sgdb_fechar();
    titulo = "Buscar capas";
    lote_n = lote_i = lote_aplicadas = lote_sem_capa = 0;
    lote_parado = lote_erro = false;
    int pico8 = 0;
    for (int i = 0; i < num_jogos; i++) {
        char img[MAX_CAMINHO * 2];
        if (jogos[i].sistema == SIS_PICO8) { // tem o proprio label; "celeste" traria o jogo de PC
            pico8++;
            continue;
        }
        caminho_imagem(jogos[i].caminho, img, sizeof(img));
        if (jogos[i].capa == CAPA_AUTO && !existe(img))
            lote[lote_n++] = i;
    }
    if (num_jogos == 0) {
        mostrar_aviso((aviso_t){{"Nenhum jogo no cartão.", "", ""}, IC_CAPAS}, false, ET_FECHADO);
        return;
    }
    if (lote_n == 0) {
        mostrar_aviso((aviso_t){{"Todos os jogos já têm capa.",
                                 pico8 ? "Os de PICO-8 usam o label" : "",
                                 pico8 ? "do próprio cartucho." : ""},
                                IC_CAPAS},
                      false, ET_FECHADO);
        return;
    }
    if (!ler_chave(chave, sizeof(chave))) {
        mostrar_aviso(AVISO_SEM_CHAVE, false, ET_FECHADO);
        registro_resultado(REG_LAUNCHER, "capa_busca", "sem_chave", REGISTRO_SEM_MS, "pedido=%s", "lote");
        return;
    }
    qsort(lote, lote_n, sizeof(int), comparar_lote);
    etapa = ET_LOTE;
    lote_desde = registro_inicio();
    lote_proximo();
}

// ------------------------------------------------------------- atualizar

void sgdb_atualizar(void)
{
    if (etapa == ET_FECHADO || !ler_pedido()) {
        if (ped.pid < 0 && tique) {
            SDL_RemoveTimer(tique);
            tique = NULL;
        }
        return;
    }
    pedido_tipo_t tipo = ped.tipo;
    ped.tipo = PED_NADA;
    if (etapa == ET_LOTE) {
        ped.tipo = tipo; // lote_concluir olha qual passo terminou
        lote_concluir();
    }
    else if (tipo == PED_BUSCA)
        concluir_busca();
    else if (tipo == PED_GRADES)
        concluir_grades();
    else if (tipo == PED_PREVIA)
        concluir_previa();
    if (ped.pid < 0 && tique) {
        SDL_RemoveTimer(tique);
        tique = NULL;
    }
}

// ---------------------------------------------------------------- digitar
//
// X na lista de jogos, nas capas e nos avisos de busca sem resultado: abre o
// teclado com o termo atual; Buscar refaz a busca com o texto digitado.

static void abrir_digitar(void)
{
    if (jogo_idx < 0 || etapa == ET_LOTE || etapa == ET_LOTE_FIM)
        return;
    digitar_volta = etapa;
    teclado_abrir("SteamGridDB", "Nome do jogo", "Buscar", termo, 1, MAX_NOME - 1);
    teclado_selecionar_tudo(); // trocar o nome e o caso comum: digitar ja substitui
    etapa = ET_DIGITAR;
}

static void buscar_digitado(const char *texto)
{
    char url[MAX_CAMINHO];
    cancelar_pedido();
    liberar_grades();
    num_achados = 0;
    digitar_volta = ET_FECHADO; // lista e capas antigas se foram: cancelar o teclado depois fecha a tela
    snprintf(termo, sizeof(termo), "%s", texto);
    registro_evento(REG_LAUNCHER, "capa_busca_digitada", "sistema=%s nome=%s", SISTEMAS[jogos[jogo_idx].sistema].chave,
                    jogos[jogo_idx].nome);
    url_busca(termo, url, sizeof(url));
    if (!pedir(PED_BUSCA, 0, url, true))
        falha_pedido(ET_DIGITAR);
    else
        esperar("Buscando", termo, ET_DIGITAR); // B cancela e volta ao teclado, com o texto digitado
}

// ----------------------------------------------------------------- teclas

void sgdb_tecla(SDLKey k)
{
    switch (etapa) {
    case ET_DIGITAR: {
        teclado_resultado_t r = teclado_tecla(k);
        if (r == TECLADO_OK)
            buscar_digitado(teclado_texto());
        else if (r == TECLADO_CANCELA) {
            etapa = digitar_volta;
            if (etapa == ET_FECHADO)
                sgdb_fechar();
            else if (etapa == ET_GRADES)
                proxima_previa(); // as previas que faltam seguem baixando
        }
        break;
    }
    case ET_MENSAGEM:
        if ((k == BTN_A || k == BTN_X) && aviso_digitar)
            abrir_digitar();
        else if (k == BTN_B || k == BTN_A) {
            etapa = volta;
            if (etapa == ET_FECHADO)
                sgdb_fechar();
        }
        break;
    case ET_ESPERA:
        if (k == BTN_B) {
            cancelar_pedido();
            etapa = volta;
            if (etapa == ET_FECHADO)
                sgdb_fechar();
        }
        break;
    case ET_LISTA:
        if (k == BTN_UP && achado_sel > 0)
            achado_sel--;
        else if (k == BTN_DOWN && achado_sel < num_achados - 1)
            achado_sel++;
        else if (k == BTN_A || k == BTN_RIGHT)
            buscar_grades(achado_sel);
        else if (k == BTN_X)
            abrir_digitar();
        else if (k == BTN_B)
            sgdb_fechar();
        break;
    case ET_GRADES:
        if ((k == BTN_LEFT && grade_sel > 0) || (k == BTN_RIGHT && grade_sel < num_grades - 1)) {
            grade_sel += k == BTN_LEFT ? -1 : 1;
            aplicar_pendente = false;
            // a previa que esta vindo ficou longe: da lugar a da escolhida
            if (ped.tipo == PED_PREVIA && abs(ped.alvo - grade_sel) > 1)
                cancelar_pedido();
            proxima_previa();
        }
        else if (k == BTN_A) {
            grade_t *g = &grades[grade_sel];
            if (g->label)
                aplicar(g);
            else {
                g->erro = NULL; // A numa previa que falhou tenta de novo
                aplicar_pendente = true;
                proxima_previa();
            }
        }
        else if (k == BTN_X) {
            aplicar_pendente = false;
            abrir_digitar();
        }
        else if (k == BTN_B) {
            if (aplicar_pendente)
                aplicar_pendente = false;
            else {
                cancelar_pedido();
                liberar_grades();
                if (num_achados > 1)
                    etapa = ET_LISTA;
                else
                    sgdb_fechar();
            }
        }
        break;
    case ET_LOTE:
        if (k == BTN_B) {
            lote_parado = true;
            lote_fim();
        }
        break;
    case ET_LOTE_FIM:
        if (k == BTN_B || k == BTN_A)
            sgdb_fechar();
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- desenho

#define COL_X (OPCOES_LISTA_X + PILULA_PADDING)
#define COL_W (640 - MARGEM - PILULA_PADDING - COL_X)
#define COL_TOPO (AJUSTES_TOPO + AJUSTES_LINHA / 2)

// "Buscando" com as reticencias andando, alinhado a esquerda.
static void andando(const char *s, Uint32 cor, int x, int cy)
{
    char msg[96];
    snprintf(msg, sizeof(msg), "%s%.*s", s, (int)(SDL_GetTicks() / 400 % 4), "...");
    texto(fonte_body, msg, cor, x, cy, false);
}

// Cartucho a esquerda, com sombra, como nas Opcoes.
static void desenhar_cartucho(SDL_Surface *c, sistema_t s)
{
    SDL_Rect sombra = {OPCOES_CARTUCHO_CX - c->w / 2 + SOMBRA_DESLOC, cartucho_cy(s) - c->h / 2 + SOMBRA_DESLOC, 0, 0};
    SDL_BlitSurface(moldes[s].foco_sombra, NULL, screen, &sombra);
    blit_centro(c, OPCOES_CARTUCHO_CX, cartucho_cy(s));
}

// Pilula sob o cartucho, em ate 2 linhas (mesma regra do nome nas Opcoes).
static void pilula_cartucho(const char *s, sistema_t sis)
{
    char linhas[2][MAX_NOME];
    int n = quebrar(fonte_body, s, 2 * (OPCOES_CARTUCHO_CX - MARGEM - PILULA_PADDING), linhas, 2);
    int w = 0;
    for (int i = 0; i < n; i++)
        if (largura_texto(fonte_body, linhas[i]) > w)
            w = largura_texto(fonte_body, linhas[i]);
    w += 2 * PILULA_PADDING;
    pilula(OPCOES_CARTUCHO_CX - w / 2, nome_cy(sis) - PILULA_ALTURA / 2, w, PILULA_ALTURA + (n - 1) * TIPO_BODY, 0);
    for (int i = 0; i < n; i++)
        texto(fonte_body, linhas[i], COR_TEXTO, OPCOES_CARTUCHO_CX, nome_cy(sis) + i * TIPO_BODY, true);
}

// Barra de acoes com tres botoes: esquerda, X no meio e direita.
static void acoes_com_digitar(const char *rotulo_esq, const char *botao_esq, const char *rotulo_dir)
{
    const item_t esq[] = {{IT_BOTAO, botao_esq, 0, 0}, {IT_TEXTO, rotulo_esq, 0, 0}};
    const item_t meio[] = {{IT_BOTAO, "X", 0, 0}, {IT_TEXTO, "Digitar nome", 0, 0}};
    const item_t dir[] = {{IT_BOTAO, "B", 0, 0}, {IT_TEXTO, rotulo_dir, 0, 0}};
    chip(MARGEM, BASE_CY, ANCORA_ESQ, COR_ACAO, esq, 2);
    chip(320, BASE_CY, ANCORA_CENTRO, 0, meio, 2);
    chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, dir, 2);
}

// Texto na coluna da direita, em ate `max` linhas; devolve o cy da proxima.
static int coluna(const char *s, Uint32 cor, int cy, int max)
{
    char linhas[3][MAX_NOME];
    int n = quebrar(fonte_body, s, COL_W, linhas, max > 3 ? 3 : max);
    for (int i = 0; i < n; i++, cy += SGDB_COLUNA_LINHA)
        texto(fonte_body, linhas[i], cor, COL_X, cy, false);
    return cy;
}

static void desenhar_aviso(void)
{
    desenhar_icone(aviso_icone, 320, AVISO_ICONE_CY, aviso_e_erro ? COR_PERIGO : COR_TEXTO_SECUNDARIO);
    texto_cortado(fonte_body, aviso[0], COR_TEXTO, 320, AVISO_LINHA1_CY, 640 - 2 * MARGEM, true);
    texto_cortado(fonte_body, aviso[1], COR_TEXTO_SECUNDARIO, 320, AVISO_LINHA2_CY, 640 - 2 * MARGEM, true);
    texto_cortado(fonte_body, aviso[2], COR_TEXTO_SECUNDARIO, 320, AVISO_LINHA3_CY, 640 - 2 * MARGEM, true);
    if (aviso_digitar)
        desenhar_acoes("A", "Digitar o nome", COR_ACAO, "B", "Voltar");
    else
        desenhar_acoes("B", "Voltar", 0, NULL, NULL);
}

static void desenhar_espera(void)
{
    desenhar_icone(IC_CAPAS, 320, AVISO_ICONE_CY, COR_TEXTO_SECUNDARIO);
    texto_andando(espera_msg, COR_TEXTO, AVISO_LINHA1_CY);
    texto_cortado(fonte_body, espera_detalhe, COR_TEXTO_SECUNDARIO, 320, AVISO_LINHA2_CY, 640 - 2 * MARGEM, true);
    desenhar_acoes("B", "Cancelar", 0, NULL, NULL);
}

static void desenhar_lista(void)
{
    char pergunta[MAX_NOME + 32];
    snprintf(pergunta, sizeof(pergunta), "Qual destes é “%s”?", termo);
    texto_cortado(fonte_body, pergunta, COR_TEXTO_SECUNDARIO, MARGEM + PILULA_PADDING,
                  (AJUSTES_TOPO + SGDB_LISTA_TOPO) / 2 - ESPACO_1, 640 - 2 * (MARGEM + PILULA_PADDING), false);
    for (int i = 0; i < num_achados; i++) {
        int y = SGDB_LISTA_TOPO + i * (AJUSTES_LINHA + ESPACO_2), cy = y + AJUSTES_LINHA / 2;
        if (i == achado_sel)
            faixa_foco(MARGEM, y, 640 - 2 * MARGEM, AJUSTES_LINHA);
        char ano[8] = "";
        if (achados[i].ano)
            snprintf(ano, sizeof(ano), "%d", achados[i].ano);
        int w_ano = largura_texto(fonte_body, ano), x_dir = 640 - MARGEM - PILULA_PADDING;
        texto(fonte_body, ano, i == achado_sel ? COR_TEXTO : COR_TEXTO_SECUNDARIO, x_dir - w_ano, cy, false);
        texto_cortado(fonte_body, achados[i].nome, COR_TEXTO, MARGEM + PILULA_PADDING, cy,
                      x_dir - w_ano - ESPACO_4 - MARGEM - PILULA_PADDING, false);
    }
    acoes_com_digitar("Ver capas", "A", "Voltar");
}

static void desenhar_grades(void)
{
    const jogo_t *j = &jogos[jogo_idx];
    grade_t *g = &grades[grade_sel];
    desenhar_cartucho(g->cartucho ? g->cartucho : cartucho_vazio, j->sistema);
    char pos[32];
    if (num_grades > 1)
        snprintf(pos, sizeof(pos), "< %d de %d >", grade_sel + 1, num_grades);
    else
        snprintf(pos, sizeof(pos), "1 capa");
    pilula_cartucho(pos, jogos[jogo_idx].sistema);

    const achado_t *a = &achados[achado_sel];
    int cy = coluna(a->nome, COR_TEXTO, COL_TOPO, 3);
    if (a->ano) {
        char ano[8];
        snprintf(ano, sizeof(ano), "%d", a->ano);
        cy = coluna(ano, COR_TEXTO_SECUNDARIO, cy, 1);
    }
    if (g->autor[0]) {
        char autor[96];
        snprintf(autor, sizeof(autor), "Capa de %s", g->autor);
        coluna(autor, COR_TEXTO_SECUNDARIO, cy + ESPACO_4, 2);
    }
    // Situacao da previa, na altura da pilula sob o cartucho
    if (aplicar_pendente && !g->erro)
        andando("Baixando a capa", COR_TEXTO, COL_X, nome_cy(jogos[jogo_idx].sistema));
    else if (g->erro)
        coluna(g->erro, COR_PERIGO, nome_cy(jogos[jogo_idx].sistema), 2);
    else if (!g->label)
        andando("Baixando a prévia", COR_TEXTO_SECUNDARIO, COL_X, nome_cy(jogos[jogo_idx].sistema));

    const char *b = aplicar_pendente ? "Cancelar" : num_achados > 1 ? "Outro jogo"
                                                                    : "Voltar";
    if (aplicar_pendente)
        desenhar_acoes("A", "Usar capa", COR_ACAO, "B", b);
    else
        acoes_com_digitar("Usar capa", "A", b);
}

static void barra(int cy, int feitos, int total)
{
    int y = cy - ESPACO_2 / 2;
    retangulo_cortado(COL_X, y, COL_W, ESPACO_2, COR_BORDA);
    int w = total ? COL_W * feitos / total : 0;
    if (w >= 2 * CANTO)
        retangulo_cortado(COL_X, y, w, ESPACO_2, COR_ACAO);
}

static void desenhar_lote(void)
{
    if (lote_cartucho && lote_cartucho_idx >= 0) {
        desenhar_cartucho(lote_cartucho, jogos[lote_cartucho_idx].sistema);
        pilula_cartucho(jogos[lote_cartucho_idx].nome, jogos[lote_cartucho_idx].sistema);
    }
    char linha[MAX_NOME + 32];
    int cy = COL_TOPO;
    bool fim = etapa == ET_LOTE_FIM;
    if (!fim)
        andando("Buscando capas", COR_TEXTO, COL_X, cy);
    else if (lote_erro)
        cy = coluna(lote_aviso.linha[0], COR_PERIGO, cy, 2) - SGDB_COLUNA_LINHA;
    else if (lote_parado) {
        snprintf(linha, sizeof(linha), "Parado em %d de %d.", lote_i + 1 > lote_n ? lote_n : lote_i + 1, lote_n);
        texto(fonte_body, linha, COR_TEXTO, COL_X, cy, false);
    }
    else
        texto(fonte_body, "Pronto.", COR_TEXTO, COL_X, cy, false);
    cy += SGDB_COLUNA_LINHA;

    if (fim && lote_erro) { // o que fazer: "Ligue o Wi-Fi em Ajustes."
        cy = coluna(lote_aviso.linha[1], COR_TEXTO_SECUNDARIO, cy, 2);
        cy = coluna(lote_aviso.linha[2], COR_TEXTO_SECUNDARIO, cy, 2);
    }
    else if (!fim) {
        snprintf(linha, sizeof(linha), "%d de %d", lote_i + 1, lote_n);
        texto(fonte_body, linha, COR_TEXTO_SECUNDARIO, COL_X, cy, false);
        cy += SGDB_COLUNA_LINHA;
    }
    barra(cy - ESPACO_2, fim && !lote_parado && !lote_erro ? lote_n : lote_i, lote_n);
    cy += SGDB_COLUNA_LINHA;

    if (!fim) // jogo da vez
        cy = coluna(jogos[lote[lote_i]].nome, COR_TEXTO, cy, 2);
    cy += ESPACO_2;
    if (lote_aplicadas)
        snprintf(linha, sizeof(linha), "%d %s", lote_aplicadas, lote_aplicadas == 1 ? "capa aplicada" : "capas aplicadas");
    else
        snprintf(linha, sizeof(linha), "Nenhuma capa aplicada");
    cy = coluna(linha, COR_TEXTO, cy, 2);
    if (lote_sem_capa) {
        snprintf(linha, sizeof(linha), "%d sem capa%s", lote_sem_capa, fim && !lote_erro ? ":" : "");
        cy = coluna(linha, COR_TEXTO_SECUNDARIO, cy, 1);
    }
    // Quais ficaram sem capa e o que fazer (com um erro na tela, nao cabe)
    if (fim && lote_sem_capa && !lote_erro) {
        int n = lote_sem_capa < SGDB_LOTE_NOMES ? lote_sem_capa : SGDB_LOTE_NOMES;
        for (int i = 0; i < n; i++, cy += SGDB_COLUNA_LINHA)
            texto_cortado(fonte_body, lote_sem_nomes[i], COR_TEXTO_SECUNDARIO, COL_X, cy, COL_W, false);
        if (lote_sem_capa > n) {
            snprintf(linha, sizeof(linha), "e mais %d", lote_sem_capa - n);
            cy = coluna(linha, COR_TEXTO_SECUNDARIO, cy, 1);
        }
        coluna("Nesses, use Y › Buscar capa.", COR_TEXTO_SECUNDARIO, cy + ESPACO_2, 2);
    }
    if (fim)
        desenhar_acoes("B", "Voltar", 0, NULL, NULL);
    else
        desenhar_acoes("B", "Parar", 0, NULL, NULL);
}

void sgdb_desenhar(void)
{
    if (etapa == ET_DIGITAR) { // o teclado desenha a tela inteira
        teclado_desenhar();
        return;
    }
    desenhar_fundo();
    desenhar_topo(titulo, NULL);
    switch (etapa) {
    case ET_MENSAGEM:
        desenhar_aviso();
        break;
    case ET_ESPERA:
        desenhar_espera();
        break;
    case ET_LISTA:
        desenhar_lista();
        break;
    case ET_GRADES:
        desenhar_grades();
        break;
    case ET_LOTE:
    case ET_LOTE_FIM:
        desenhar_lote();
        break;
    default:
        break;
    }
}
