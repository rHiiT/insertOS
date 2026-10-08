// Rotas da biblioteca alem do basico do insertServidor.c (ver
// rotas_biblioteca.h). Os metadados ficam onde biblioteca.h define: nome,
// oculto, nota e manual em <roms>/.insertos; versoes em
// <saves>/saves/.historico.

#define _GNU_SOURCE // timegm
#include "rotas_biblioteca.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#include "atividade.h"

#define MAX_MANUAL_ARQ (64 << 20) // por arquivo do manual (um PDF escaneado)
#define MAX_MANUAL_ENVIO 32       // arquivos por envio do manual
#define MAX_MANUAL_LISTA 200      // arquivos listados por jogo
#define MAX_BACKUP (256 << 20)    // zip enviado para restaurar
#define MAX_BACKUP_ITENS 8192     // arquivos num zip de backup
#define MAX_ESTADO (8 << 20)      // .state.auto (o do GBA tem uns 400 KB)
#define MAX_RTC 64                // .rtc do Gambatte: 8 bytes
#define MAX_IGNORADOS 20          // motivos listados na resposta

// -------------------------------------------------------------- utilidades

// Texto em UTF-8 valido, sem caracteres de controle (`linhas`: aceita \n e \t).
static bool texto_valido(const char *s, bool linhas)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        int k = -1; // bytes de continuacao
        if (*p < 0x80)
            k = 0;
        else if ((*p & 0xE0) == 0xC0)
            k = 1;
        else if ((*p & 0xF0) == 0xE0)
            k = 2;
        else if ((*p & 0xF8) == 0xF0)
            k = 3;
        bool controle = *p == 0x7F || (*p < 0x20 && !(linhas && (*p == '\n' || *p == '\t')));
        if (k < 0 || (k == 0 && controle))
            return false;
        for (int i = 1; i <= k; i++)
            if ((p[i] & 0xC0) != 0x80)
                return false;
        p += k + 1;
    }
    return true;
}

static bool termina_com(const char *s, const char *fim)
{
    size_t n = strlen(s), k = strlen(fim);
    return n > k && strcasecmp(s + n - k, fim) == 0;
}

static const char *nome_do_arquivo(const char *caminho)
{
    const char *barra = strrchr(caminho, '/');
    return barra ? barra + 1 : caminho;
}

// Jogo pelo id do pedido, com a trava ja pega; -1 e a resposta 404 enviada.
static int jogo_do_pedido(struct mg_connection *conn, const char *id)
{
    reescanear();
    int i = jogo_por_id(id);
    if (i < 0) {
        pthread_mutex_unlock(&trava);
        erro(conn, 404, "Jogo não encontrado.");
    }
    return i;
}

// Corpo urlencoded numa memoria nova (o da nota passa dos buffers da pilha).
static char *corpo_grande(struct mg_connection *conn, size_t max)
{
    char *p = malloc(max);
    if (p && !ler_corpo(conn, p, max)) {
        free(p);
        return NULL;
    }
    return p;
}

// ---------------------------------------------------- campos da biblioteca

typedef struct {
    char id[MAX_CAMINHO];
    long long segundos, ultima;
} horas_t;

static horas_t *horas;
static int num_horas, cap_horas;

static void juntar_horas(const char *id, long long segundos, long long ultima, void *dados)
{
    (void)dados;
    int i = 0;
    while (i < num_horas && strcmp(horas[i].id, id) != 0)
        i++;
    if (i == num_horas) {
        if (num_horas == cap_horas) {
            cap_horas = cap_horas ? cap_horas * 2 : 64;
            horas = realloc(horas, cap_horas * sizeof(horas_t));
        }
        snprintf(horas[i].id, sizeof(horas[i].id), "%s", id);
        horas[i].segundos = horas[i].ultima = 0;
        num_horas++;
    }
    horas[i].segundos += segundos;
    if (ultima > horas[i].ultima)
        horas[i].ultima = ultima;
}

void extras_iniciar(void)
{
    num_horas = 0;
    atividade_listar(juntar_horas, NULL);
}

static int contar_manual(const char *rom)
{
    char pasta[MAX_CAMINHO * 2];
    pasta_manual(rom, pasta, sizeof(pasta));
    DIR *d = pasta[0] ? opendir(pasta) : NULL;
    struct dirent *e;
    int n = 0;
    while (d && (e = readdir(d)))
        n += e->d_name[0] != '.';
    if (d)
        closedir(d);
    return n;
}

void extras_json(buf_t *b, const jogo_t *j)
{
    char original[MAX_NOME], nota[MAX_CAMINHO * 2];
    nome_limpo(nome_do_arquivo(j->caminho), original);
    caminho_nota(j->caminho, nota, sizeof(nota));
    bput(b, ",\"original\":");
    bstr(b, original);
    bput(b, ",\"nome_proprio\":%s,\"oculto\":%s,\"nota\":%s,\"manual\":%d", j->nome_proprio ? "true" : "false",
         j->oculto ? "true" : "false", nota[0] && existe(nota) ? "true" : "false", contar_manual(j->caminho));
    const char *id = id_do_rom(j->caminho);
    for (int i = 0; i < num_horas; i++)
        if (strcmp(horas[i].id, id) == 0 && horas[i].segundos >= 60)
            bput(b, ",\"segundos\":%lld,\"ultima\":%lld", horas[i].segundos, horas[i].ultima);
}

// ------------------------------------------------------- nome e ocultar

// POST jogo, nome. Nome vazio volta ao do arquivo.
static int api_nome(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3 + MAX_NOME * 9], id[MAX_CAMINHO], nome[MAX_NOME * 2];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)))
        return erro(conn, 400, "Pedido inválido.");
    if (!campo_opcional(corpo, "nome", nome, sizeof(nome)) || strlen(nome) >= MAX_NOME)
        return erro(conn, 400, "Nome longo demais.");
    // Espacos nas pontas saem; dentro, um so
    char limpo[MAX_NOME];
    size_t k = 0;
    for (const char *c = nome; *c && k + 1 < sizeof(limpo); c++)
        if (*c != ' ' || (k > 0 && limpo[k - 1] != ' '))
            limpo[k++] = *c;
    while (k > 0 && limpo[k - 1] == ' ')
        k--;
    limpo[k] = '\0';
    if (!texto_valido(limpo, false))
        return erro(conn, 400, "O nome tem um caractere inválido.");

    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    if (!gravar_nome(jogos[i].caminho, limpo)) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 500, "Não deu para gravar o nome no cartão.");
    }
    reescanear();
    i = jogo_por_id(id);
    buf_t b = {0};
    bput(&b, "{\"nome\":");
    bstr(&b, i >= 0 ? jogos[i].nome : limpo);
    bput(&b, ",\"nome_proprio\":%s}", i >= 0 && jogos[i].nome_proprio ? "true" : "false");
    registrar_evento(true, "Nome: %s", i >= 0 ? jogos[i].nome : limpo);
    pthread_mutex_unlock(&trava);
    return json(conn, &b);
}

// POST jogo, oculto=1|0
static int api_ocultar(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3 + 32], id[MAX_CAMINHO], oculto[4];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)) ||
        !campo(corpo, "oculto", oculto, sizeof(oculto)) || (strcmp(oculto, "1") != 0 && strcmp(oculto, "0") != 0))
        return erro(conn, 400, "Pedido inválido.");
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    bool ocultar = oculto[0] == '1';
    if (!gravar_oculto(jogos[i].caminho, ocultar)) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 500, "Não deu para gravar no cartão.");
    }
    registrar_evento(true, "%s: %s", ocultar ? "Oculto" : "Visível", jogos[i].nome);
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

// ------------------------------------------------------ nota e manual

static const struct {
    const char *ext, *tipo;
} MANUAL_TIPOS[] = {
    {".pdf", "application/pdf"},
    {".jpg", "image/jpeg"},
    {".jpeg", "image/jpeg"},
    {".png", "image/png"},
    {".gif", "image/gif"},
    {".webp", "image/webp"},
    {".heic", "image/heic"},
    {".heif", "image/heif"},
};
#define NUM_MANUAL_TIPOS (int)(sizeof(MANUAL_TIPOS) / sizeof(MANUAL_TIPOS[0]))

static const char *tipo_do_manual(const char *nome)
{
    for (int i = 0; i < NUM_MANUAL_TIPOS; i++)
        if (termina_com(nome, MANUAL_TIPOS[i].ext))
            return MANUAL_TIPOS[i].tipo;
    return NULL;
}

typedef struct {
    char nome[MAX_NOME];
    long long tamanho, data;
} arquivo_t;

static int por_nome(const void *a, const void *b)
{
    return strcasecmp(((const arquivo_t *)a)->nome, ((const arquivo_t *)b)->nome);
}

typedef struct {
    buf_t *b;
    bool primeira;
} lista_t;

static void versao_json(const char *core, const char *save, const char *versao, const char *caminho, void *dados)
{
    lista_t *l = dados;
    char atual[MAX_CAMINHO * 3];
    snprintf(atual, sizeof(atual), "%s/saves/%s/%s", pasta_saves(), core, save);
    // Data pelo nome (AAAAMMDD-HHMMSS, UTC), para a pagina mostrar na hora do celular
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    long long data = 0;
    if (sscanf(versao, "%4d%2d%2d-%2d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min,
               &tm.tm_sec) == 6) {
        tm.tm_year -= 1900;
        tm.tm_mon -= 1;
        data = (long long)timegm(&tm);
    }
    bput(l->b, "%s{\"core\":", l->primeira ? "" : ",");
    bstr(l->b, core);
    bput(l->b, ",\"save\":");
    bstr(l->b, save);
    bput(l->b, ",\"versao\":");
    bstr(l->b, versao);
    bput(l->b, ",\"tamanho\":%lld,\"data\":%lld,\"atual\":%s}", tamanho(caminho), data,
         arquivos_iguais(caminho, atual) ? "true" : "false");
    l->primeira = false;
}

// GET ?jogo= -> {"nota":"...","manual":[{arquivo,tamanho,tipo}],"versoes":[...]}
static int api_jogo(struct mg_connection *conn, const char *query)
{
    char id[MAX_CAMINHO];
    if (!campo(query, "jogo", id, sizeof(id)))
        return erro(conn, 400, "Pedido inválido.");
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    const jogo_t *j = &jogos[i];
    buf_t b = {0};
    char *nota = malloc(MAX_NOTA + 1);
    ler_nota(j->caminho, nota, MAX_NOTA + 1);
    bput(&b, "{\"nota\":");
    bstr(&b, nota);
    free(nota);

    bput(&b, ",\"manual\":[");
    char pasta[MAX_CAMINHO * 2];
    pasta_manual(j->caminho, pasta, sizeof(pasta));
    arquivo_t *arqs = calloc(MAX_MANUAL_LISTA, sizeof(arquivo_t));
    int n = 0;
    DIR *d = pasta[0] ? opendir(pasta) : NULL;
    struct dirent *e;
    while (d && n < MAX_MANUAL_LISTA && (e = readdir(d))) {
        char caminho[MAX_CAMINHO * 3];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        struct stat st;
        if (!nome_seguro(e->d_name) || !tipo_do_manual(e->d_name) || lstat(caminho, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        snprintf(arqs[n].nome, sizeof(arqs[n].nome), "%.*s", MAX_NOME - 1, e->d_name);
        arqs[n].tamanho = st.st_size;
        arqs[n].data = st.st_mtime;
        n++;
    }
    if (d)
        closedir(d);
    qsort(arqs, n, sizeof(arquivo_t), por_nome);
    for (int k = 0; k < n; k++) {
        bput(&b, "%s{\"arquivo\":", k ? "," : "");
        bstr(&b, arqs[k].nome);
        bput(&b, ",\"tamanho\":%lld,\"tipo\":\"%s\"}", arqs[k].tamanho,
             strcmp(tipo_do_manual(arqs[k].nome), "application/pdf") == 0 ? "pdf" : "imagem");
    }
    free(arqs);
    bput(&b, "],\"versoes\":[");
    lista_t l = {&b, true};
    historico_listar(j->caminho, versao_json, &l);
    bput(&b, "]}");
    pthread_mutex_unlock(&trava);
    return json(conn, &b);
}

// POST jogo, nota. Nota vazia apaga.
static int api_nota(struct mg_connection *conn)
{
    size_t max = MAX_NOTA * 3 + MAX_CAMINHO * 3 + 64; // urlencoded: ate 3 bytes por byte ("%C3")
    char *corpo = corpo_grande(conn, max), id[MAX_CAMINHO];
    char *nota = malloc(MAX_NOTA + 2);
    int r = 0;
    if (!corpo || !campo_opcional(corpo, "nota", nota, MAX_NOTA + 2) || strlen(nota) > MAX_NOTA)
        r = erro(conn, 400, "A nota passou do limite de 16 KB.");
    else if (!campo(corpo, "jogo", id, sizeof(id)))
        r = erro(conn, 400, "Pedido inválido.");
    free(corpo);
    if (r) {
        free(nota);
        return r;
    }
    // \r\n do navegador vira \n; espacos e linhas vazias no fim saem
    size_t k = 0;
    for (const char *c = nota; *c; c++)
        if (*c != '\r')
            nota[k++] = *c;
    while (k > 0 && (nota[k - 1] == '\n' || nota[k - 1] == ' ' || nota[k - 1] == '\t'))
        k--;
    nota[k] = '\0';
    if (!texto_valido(nota, true)) {
        free(nota);
        return erro(conn, 400, "A nota tem um caractere inválido.");
    }
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0) {
        free(nota);
        return 404;
    }
    bool gravou = gravar_nota(jogos[i].caminho, nota);
    if (gravou)
        registrar_evento(false, "%s: %s", *nota ? "Nota" : "Nota apagada", jogos[i].nome);
    pthread_mutex_unlock(&trava);
    free(nota);
    return gravou ? ok(conn) : erro(conn, 500, "Não deu para gravar a nota no cartão.");
}

// Caminho de um arquivo do manual do jogo; false se o nome nao serve ou nao existe.
static bool arquivo_do_manual(const jogo_t *j, const char *nome, char *caminho, size_t n)
{
    char pasta[MAX_CAMINHO * 2];
    pasta_manual(j->caminho, pasta, sizeof(pasta));
    if (!pasta[0] || !nome_seguro(nome) || !tipo_do_manual(nome))
        return false;
    snprintf(caminho, n, "%s/%s", pasta, nome);
    struct stat st;
    return lstat(caminho, &st) == 0 && S_ISREG(st.st_mode);
}

// GET ?jogo=&arquivo=[&baixar=1]: na pagina (inline) ou como anexo
static int api_manual_get(struct mg_connection *conn, const char *query)
{
    char id[MAX_CAMINHO], nome[MAX_NOME], baixar[4] = "", caminho[MAX_CAMINHO * 3];
    if (!campo(query, "jogo", id, sizeof(id)) || !campo(query, "arquivo", nome, sizeof(nome)))
        return erro(conn, 400, "Pedido inválido.");
    campo(query, "baixar", baixar, sizeof(baixar));
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    bool achou = arquivo_do_manual(&jogos[i], nome, caminho, sizeof(caminho));
    pthread_mutex_unlock(&trava);
    if (!achou)
        return erro(conn, 404, "Arquivo não encontrado.");
    for (char *c = nome; *c; c++)
        if (*c == '"')
            *c = '_';
    char cabecalho[MAX_NOME + 96];
    snprintf(cabecalho, sizeof(cabecalho), "Content-Disposition: %s; filename=\"%s\"\r\nCache-Control: no-store\r\n",
             strcmp(baixar, "1") == 0 ? "attachment" : "inline", nome);
    mg_send_mime_file2(conn, caminho, tipo_do_manual(nome), cabecalho);
    return 200;
}

static int api_manual_apagar(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3 + MAX_NOME * 3 + 32], id[MAX_CAMINHO], nome[MAX_NOME], caminho[MAX_CAMINHO * 3];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)) ||
        !campo(corpo, "arquivo", nome, sizeof(nome)))
        return erro(conn, 400, "Pedido inválido.");
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    bool achou = arquivo_do_manual(&jogos[i], nome, caminho, sizeof(caminho));
    bool apagou = achou && remove(caminho) == 0;
    if (apagou) {
        char pasta[MAX_CAMINHO * 2];
        pasta_manual(jogos[i].caminho, pasta, sizeof(pasta));
        rmdir(pasta); // vazia: sai
        registrar_evento(false, "Manual: arquivo apagado de %s", jogos[i].nome);
    }
    pthread_mutex_unlock(&trava);
    if (!achou)
        return erro(conn, 404, "Arquivo não encontrado.");
    return apagou ? ok(conn) : erro(conn, 500, "Não deu para apagar o arquivo.");
}

// ------------------------------------------------------------- envios
//
// Multipart como em receber(): cada arquivo chega como ".<nome>.parcial" na
// pasta de destino e so ganha o nome final inteiro.

typedef enum { REC_MANUAL,
               REC_BACKUP } rec_tipo_t;

typedef struct {
    rec_tipo_t tipo;
    char pasta[MAX_CAMINHO * 2]; // manual: pasta do jogo; backup: arquivo final
    char final[MAX_MANUAL_ENVIO][MAX_CAMINHO * 3];
    char parcial[MAX_MANUAL_ENVIO][MAX_CAMINHO * 3 + 16];
    char nome[MAX_MANUAL_ENVIO][MAX_NOME];
    const char *falha[MAX_MANUAL_ENVIO];
    int n, recebidos, vaga;
} rec_t;

static void parcial_do(const char *final, char *saida, size_t n)
{
    const char *barra = strrchr(final, '/');
    snprintf(saida, n, "%.*s/.%s.parcial", (int)(barra - final), final, barra + 1);
}

static int rec_campo(const char *key, const char *filename, char *path, size_t pathlen, void *dados)
{
    (void)key;
    rec_t *r = dados;
    int max = r->tipo == REC_MANUAL ? MAX_MANUAL_ENVIO : 1;
    if (!filename || !*filename || r->n == max)
        return MG_FORM_FIELD_STORAGE_SKIP;
    int k = r->n++;
    snprintf(r->nome[k], sizeof(r->nome[k]), "%s", filename);
    r->falha[k] = NULL;
    pthread_mutex_lock(&trava);
    envio_arquivo(r->vaga, filename);
    pthread_mutex_unlock(&trava);
    if (r->tipo == REC_BACKUP) {
        criar_pastas(pasta_saves());
        snprintf(r->final[k], sizeof(r->final[k]), "%s", r->pasta);
    }
    else {
        if (!nome_seguro(filename) || !tipo_do_manual(filename)) {
            r->falha[k] = nome_seguro(filename) ? "só fotos (JPG, PNG, HEIC, WebP, GIF) ou PDF" : "nome de arquivo inválido";
            return MG_FORM_FIELD_STORAGE_SKIP;
        }
        if (!criar_pastas(r->pasta)) {
            r->falha[k] = "não deu para gravar no cartão";
            return MG_FORM_FIELD_STORAGE_SKIP;
        }
        // Mesmo nome de um que ja esta la: "manual (2).pdf"
        snprintf(r->final[k], sizeof(r->final[k]), "%s/%s", r->pasta, filename);
        const char *ponto = strrchr(filename, '.');
        for (int s = 2; existe(r->final[k]) && s < 100; s++)
            snprintf(r->final[k], sizeof(r->final[k]), "%s/%.*s (%d)%s", r->pasta, (int)(ponto - filename), filename, s,
                     ponto);
    }
    parcial_do(r->final[k], r->parcial[k], sizeof(r->parcial[k]));
    snprintf(path, pathlen, "%s", r->parcial[k]);
    return MG_FORM_FIELD_STORAGE_STORE;
}

static int rec_valor(const char *key, const char *value, size_t n, void *dados)
{
    (void)key;
    (void)value;
    (void)n;
    (void)dados;
    return MG_FORM_FIELD_HANDLE_NEXT;
}

static int rec_guardado(const char *path, long long tam, void *dados)
{
    rec_t *r = dados;
    int k = r->n - 1;
    if (strcmp(path, r->parcial[k]) != 0)
        return MG_FORM_FIELD_HANDLE_NEXT;
    long long max = r->tipo == REC_MANUAL ? MAX_MANUAL_ARQ : MAX_BACKUP;
    if (tam <= 0 || tam > max) {
        r->falha[k] = tam <= 0 ? "arquivo vazio" : "grande demais";
        remove(path);
    }
    else if (rename(path, r->final[k]) != 0) {
        r->falha[k] = "não deu para gravar no cartão";
        remove(path);
    }
    else
        r->recebidos++;
    return MG_FORM_FIELD_HANDLE_NEXT;
}

// Recebe sem a trava (um PDF grande leva tempo); a vaga aparece no status.
static void receber_arquivos(struct mg_connection *conn, rec_t *r)
{
    pthread_mutex_lock(&trava);
    r->vaga = envio_ocupar();
    pthread_mutex_unlock(&trava);
    struct mg_form_data_handler fdh = {rec_campo, rec_valor, rec_guardado, r};
    mg_handle_form_request(conn, &fdh);
    if (r->n > 0 && existe(r->parcial[r->n - 1])) { // conexao caiu no meio
        remove(r->parcial[r->n - 1]);
        if (!r->falha[r->n - 1])
            r->falha[r->n - 1] = "envio interrompido";
    }
    pthread_mutex_lock(&trava);
    envio_liberar(r->vaga);
    pthread_mutex_unlock(&trava);
}

// POST ?jogo= (multipart, varios arquivos) -> {"recebidos":n,"arquivos":[{nome,erro}]}
static int api_manual_enviar(struct mg_connection *conn, const char *query)
{
    char id[MAX_CAMINHO] = "", nome_jogo[MAX_NOME];
    campo(query, "jogo", id, sizeof(id));
    rec_t *r = calloc(1, sizeof(rec_t));
    r->tipo = REC_MANUAL;
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0) {
        free(r);
        return 404;
    }
    pasta_manual(jogos[i].caminho, r->pasta, sizeof(r->pasta));
    snprintf(nome_jogo, sizeof(nome_jogo), "%s", jogos[i].nome);
    pthread_mutex_unlock(&trava);

    receber_arquivos(conn, r);
    if (r->recebidos > 0) {
        pthread_mutex_lock(&trava);
        registrar_evento(false, "Manual: %s", nome_jogo);
        pthread_mutex_unlock(&trava);
    }
    buf_t b = {0};
    bput(&b, "{\"recebidos\":%d,\"arquivos\":[", r->recebidos);
    for (int k = 0; k < r->n; k++) {
        bput(&b, "%s{\"nome\":", k ? "," : "");
        bstr(&b, r->nome[k]);
        bput(&b, ",\"erro\":");
        if (r->falha[k])
            bstr(&b, r->falha[k]);
        else
            bput(&b, "null");
        bput(&b, "}");
    }
    bput(&b, "]}");
    free(r);
    return json(conn, &b);
}

// --------------------------------------------------- versoes do save

// Confere core e versao do pedido e monta os caminhos da versao e do save atual.
static bool versao_do_pedido(const jogo_t *j, const char *core, const char *versao, char *caminho, size_t n,
                             char *atual, size_t m, char *save, size_t s)
{
    char prefixo[MAX_CAMINHO];
    prefixo_saves(j->caminho, prefixo, sizeof(prefixo));
    snprintf(save, s, "%ssrm", prefixo);
    if (!nome_seguro(core) || !nome_seguro(versao) || !termina_com(versao, ".srm"))
        return false;
    char pasta[MAX_CAMINHO * 3];
    pasta_historico(core, save, pasta, sizeof(pasta));
    snprintf(caminho, n, "%s/%s", pasta, versao);
    snprintf(atual, m, "%s/saves/%s/%s", pasta_saves(), core, save);
    struct stat st;
    return lstat(caminho, &st) == 0 && S_ISREG(st.st_mode);
}

// GET ?jogo=&core=&versao=: a versao como anexo ("Tetris 20261008-173200.srm")
static int api_versao_get(struct mg_connection *conn, const char *query)
{
    char id[MAX_CAMINHO], core[MAX_NOME], versao[MAX_NOME];
    if (!campo(query, "jogo", id, sizeof(id)) || !campo(query, "core", core, sizeof(core)) ||
        !campo(query, "versao", versao, sizeof(versao)))
        return erro(conn, 400, "Pedido inválido.");
    char caminho[MAX_CAMINHO * 4], atual[MAX_CAMINHO * 3], save[MAX_CAMINHO + 4];
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    bool achou = versao_do_pedido(&jogos[i], core, versao, caminho, sizeof(caminho), atual, sizeof(atual), save,
                                  sizeof(save));
    pthread_mutex_unlock(&trava);
    if (!achou)
        return erro(conn, 404, "Versão não encontrada.");
    char nome[MAX_CAMINHO * 2], cabecalho[MAX_CAMINHO * 2 + 64];
    snprintf(nome, sizeof(nome), "%.*s %.*s.srm", (int)strlen(save) - 4, save, (int)strlen(versao) - 4, versao);
    for (char *c = nome; *c; c++)
        if (*c == '"')
            *c = '_';
    snprintf(cabecalho, sizeof(cabecalho), "Content-Disposition: attachment; filename=\"%s\"\r\n", nome);
    mg_send_mime_file2(conn, caminho, "application/octet-stream", cabecalho);
    return 200;
}

// POST jogo, core, versao: a versao vira o save atual. O atual fica no
// historico e como copia anterior (.bak), e o estado automatico sai do
// caminho, como no envio de um save.
static int api_versao_restaurar(struct mg_connection *conn)
{
    char corpo[MAX_CAMINHO * 3 + MAX_NOME * 6 + 32], id[MAX_CAMINHO], core[MAX_NOME], versao[MAX_NOME];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "jogo", id, sizeof(id)) ||
        !campo(corpo, "core", core, sizeof(core)) || !campo(corpo, "versao", versao, sizeof(versao)))
        return erro(conn, 400, "Pedido inválido.");
    char caminho[MAX_CAMINHO * 4], atual[MAX_CAMINHO * 3], save[MAX_CAMINHO + 4], bak[MAX_CAMINHO * 3 + 8];
    pthread_mutex_lock(&trava);
    int i = jogo_do_pedido(conn, id);
    if (i < 0)
        return 404;
    const jogo_t *j = &jogos[i];
    if (!versao_do_pedido(j, core, versao, caminho, sizeof(caminho), atual, sizeof(atual), save, sizeof(save))) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 404, "Versão não encontrada.");
    }
    historico_registrar(j->caminho);
    char pasta[MAX_CAMINHO * 2];
    snprintf(pasta, sizeof(pasta), "%s/saves/%s", pasta_saves(), core);
    criar_pastas(pasta);
    snprintf(bak, sizeof(bak), "%s.bak", atual);
    bool tinha = existe(atual);
    if (tinha && !copiar_arquivo(atual, bak)) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 500, "Não deu para guardar o save atual.");
    }
    if (!copiar_arquivo(caminho, atual)) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 500, "Não deu para gravar o save no cartão.");
    }
    afastar_estado_auto(j->caminho, core);
    feitos.saves++;
    registrar_evento(true, "Versão do save restaurada: %s", j->nome);
    pthread_mutex_unlock(&trava);
    return ok(conn);
}

// ------------------------------------------------------ backup dos saves
//
// Baixar: zip stored com os saves (.srm, .rtc) e estados automaticos
// (.state.auto) de todos os cores, na arvore de Saves/CurrentProfile
// ("saves/Gambatte/Tetris.srm"), mais um LEIAME.txt. Copias anteriores
// (.bak), o historico e outros estados ficam de fora.
//
// Restaurar, em dois passos: o zip chega e e conferido (o que entra, o que
// substitui, o que fica de fora e por que); com a confirmacao, e aplicado.
// Aceita zip stored e deflate (zlib), com ou sem pasta em volta.

static bool arquivo_de_backup(const char *tipo, const char *nome)
{
    if (nome[0] == '.')
        return false;
    if (strcmp(tipo, "saves") == 0)
        return termina_com(nome, ".srm") || termina_com(nome, ".rtc");
    return termina_com(nome, ".state.auto");
}

static int api_backup_get(struct mg_connection *conn)
{
    int cap = 256, n = 0;
    zip_item_t *itens = calloc(cap, sizeof(zip_item_t));
    const char *tipos[] = {"saves", "states"};
    for (int t = 0; t < 2; t++) {
        char pasta[MAX_CAMINHO];
        snprintf(pasta, sizeof(pasta), "%s/%s", pasta_saves(), tipos[t]);
        DIR *d = opendir(pasta);
        struct dirent *core;
        while (d && (core = readdir(d))) {
            if (core->d_name[0] == '.')
                continue;
            char sub[MAX_CAMINHO * 2];
            snprintf(sub, sizeof(sub), "%s/%s", pasta, core->d_name);
            DIR *ds = opendir(sub);
            struct dirent *e;
            while (ds && n < MAX_BACKUP_ITENS && (e = readdir(ds))) {
                char caminho[MAX_CAMINHO * 3];
                struct stat st;
                snprintf(caminho, sizeof(caminho), "%s/%s", sub, e->d_name);
                if (!arquivo_de_backup(tipos[t], e->d_name) || lstat(caminho, &st) != 0 || !S_ISREG(st.st_mode) ||
                    strlen(core->d_name) > 200 || strlen(e->d_name) > 300 ||
                    strlen(caminho) >= sizeof(itens[0].caminho))
                    continue;
                if (n + 1 == cap) // sempre sobra uma vaga para o LEIAME
                    itens = realloc(itens, (cap *= 2) * sizeof(zip_item_t));
                zip_item_t *z = &itens[n];
                memset(z, 0, sizeof(*z));
                snprintf(z->caminho, sizeof(z->caminho), "%.*s", (int)sizeof(z->caminho) - 1, caminho);
                snprintf(z->nome, sizeof(z->nome), "%s/%.200s/%.300s", tipos[t], core->d_name, e->d_name);
                z->inteiro = z->tam = st.st_size;
                z->mtime = st.st_mtime;
                z->tam = crc_do_arquivo(z);
                dos_hora(z->mtime, &z->hora, &z->data);
                n++;
            }
            if (ds)
                closedir(ds);
        }
        if (d)
            closedir(d);
    }
    struct tm agora;
    hora_local(time(NULL), &agora);
    char quando[32], nome_zip[64];
    strftime(quando, sizeof(quando), "%Y-%m-%d %H:%M", &agora);
    strftime(nome_zip, sizeof(nome_zip), "insertOS-saves-%Y-%m-%d-%H%M.zip", &agora);
    buf_t leia = {0};
    bput(&leia,
         "Saves do insertOS\nGerado em %s (hora do console), com %d %s.\n\n"
         "saves/<core>/  saves do cartucho (.srm) e relógios (.rtc)\n"
         "states/<core>/ estados automáticos (.state.auto)\n\n"
         "Para restaurar: Conectar celular › Ajustes › Restaurar backup.\n"
         "Os saves atuais ficam guardados como cópia anterior.\n",
         quando, n, n == 1 ? "arquivo" : "arquivos");
    zip_item_t *z = &itens[n++];
    memset(z, 0, sizeof(*z));
    snprintf(z->nome, sizeof(z->nome), "LEIAME.txt");
    z->tam = leia.n;
    z->memoria = leia.p;
    z->crc = crc_somar(0, (const unsigned char *)leia.p, leia.n);
    dos_hora(time(NULL), &z->hora, &z->data);
    zip_transmitir(conn, itens, n, nome_zip);
    free(leia.p);
    free(itens);
    return 200;
}

typedef struct {
    char nome[MAX_CAMINHO];
    uint16_t flags, metodo;
    uint32_t crc, comprimido, tam, local;
} entrada_t;

static uint16_t u16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const unsigned char *p) { return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16; }

// Lista central do zip. Devolve o numero de entradas (memoria nova em *saida)
// ou -1 se nao e um zip que da para ler.
static int ler_central(FILE *f, entrada_t **saida)
{
    *saida = NULL;
    if (fseeko(f, 0, SEEK_END) != 0)
        return -1;
    long long tam = ftello(f);
    long long janela = tam < 65557 ? tam : 65557; // fim (22) + comentario maximo
    if (janela < 22)
        return -1;
    unsigned char *fim = malloc(janela);
    if (fseeko(f, tam - janela, SEEK_SET) != 0 || fread(fim, 1, janela, f) != (size_t)janela) {
        free(fim);
        return -1;
    }
    long long eocd = -1;
    for (long long i = janela - 22; i >= 0 && eocd < 0; i--)
        if (u32(fim + i) == 0x06054b50)
            eocd = i;
    if (eocd < 0) {
        free(fim);
        return -1;
    }
    int n = u16(fim + eocd + 10);
    uint32_t tam_central = u32(fim + eocd + 12), inicio = u32(fim + eocd + 16);
    free(fim);
    // zip64 (marcas 0xFFFF) ou lista fora do arquivo: nao e um backup daqui
    if (n == 0xFFFF || inicio == 0xFFFFFFFFu || (long long)inicio + tam_central > tam || n > MAX_BACKUP_ITENS)
        return -1;
    unsigned char *central = malloc(tam_central + 1);
    if (fseeko(f, inicio, SEEK_SET) != 0 || fread(central, 1, tam_central, f) != tam_central) {
        free(central);
        return -1;
    }
    entrada_t *e = calloc(n ? n : 1, sizeof(entrada_t));
    size_t p = 0;
    int k = 0;
    for (; k < n; k++) {
        if (p + 46 > tam_central || u32(central + p) != 0x02014b50)
            break;
        unsigned char *c = central + p;
        size_t nome = u16(c + 28), extra = u16(c + 30), coment = u16(c + 32);
        if (p + 46 + nome > tam_central)
            break;
        e[k].flags = u16(c + 8);
        e[k].metodo = u16(c + 10);
        e[k].crc = u32(c + 16);
        e[k].comprimido = u32(c + 20);
        e[k].tam = u32(c + 24);
        e[k].local = u32(c + 42);
        snprintf(e[k].nome, sizeof(e[k].nome), "%.*s", nome < sizeof(e[k].nome) - 1 ? (int)nome : 0, c + 46);
        p += 46 + nome + extra + coment;
    }
    free(central);
    if (k < n) {
        free(e);
        return -1;
    }
    *saida = e;
    return n;
}

// Extrai a entrada para `destino` (stored ou deflate), conferindo tamanho e
// CRC. Devolve NULL se deu certo ou o motivo.
static const char *extrair(FILE *f, const entrada_t *e, const char *destino)
{
    unsigned char local[30];
    if (e->flags & 1)
        return "arquivo com senha";
    if (e->metodo != 0 && e->metodo != 8)
        return "compactação não suportada";
    if (fseeko(f, e->local, SEEK_SET) != 0 || fread(local, 1, 30, f) != 30 || u32(local) != 0x04034b50 ||
        fseeko(f, u16(local + 26) + u16(local + 28), SEEK_CUR) != 0)
        return "zip corrompido";
    FILE *out = fopen(destino, "wb");
    if (!out)
        return "não deu para gravar no cartão";
    unsigned char in[16384], buf[16384];
    uint32_t crc = 0, escrito = 0, lido = 0;
    const char *falha = NULL;
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (e->metodo == 8 && inflateInit2(&z, -MAX_WBITS) != Z_OK)
        falha = "zip corrompido";
    bool acabou = false;
    while (!falha && !acabou && lido < e->comprimido) {
        size_t pedir = e->comprimido - lido < sizeof(in) ? e->comprimido - lido : sizeof(in);
        size_t k = fread(in, 1, pedir, f);
        if (k == 0) {
            falha = "zip corrompido";
            break;
        }
        lido += k;
        if (e->metodo == 0) {
            if (escrito + k > e->tam || fwrite(in, 1, k, out) != k)
                falha = escrito + k > e->tam ? "zip corrompido" : "não deu para gravar no cartão";
            crc = crc_somar(crc, in, k);
            escrito += k;
            continue;
        }
        z.next_in = in;
        z.avail_in = k;
        while (!falha && z.avail_in > 0 && !acabou) {
            z.next_out = buf;
            z.avail_out = sizeof(buf);
            int r = inflate(&z, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END) {
                falha = "zip corrompido";
                break;
            }
            size_t saiu = sizeof(buf) - z.avail_out;
            if (escrito + saiu > e->tam) // maior que o declarado: nao vai encher o cartao
                falha = "zip corrompido";
            else if (saiu && fwrite(buf, 1, saiu, out) != saiu)
                falha = "não deu para gravar no cartão";
            crc = crc_somar(crc, buf, saiu);
            escrito += saiu;
            acabou = r == Z_STREAM_END;
        }
    }
    if (e->metodo == 8)
        inflateEnd(&z);
    if (fclose(out) != 0 && !falha)
        falha = "não deu para gravar no cartão";
    if (!falha && (escrito != e->tam || crc != e->crc))
        falha = "arquivo corrompido no zip";
    if (falha)
        remove(destino);
    return falha;
}

// Um arquivo do zip que vai para o cartao
typedef struct {
    int entrada, jogo;
    char tipo[8], core[MAX_NOME], arquivo[MAX_NOME];
    char final[MAX_CAMINHO * 2];
    bool estado; // .state.auto
} plano_t;

typedef struct {
    plano_t *itens;
    int n, substitui, jogos;
    buf_t ignorados; // JSON: {"nome","motivo"},...
    int num_ignorados;
} analise_t;

static void ignorar(analise_t *a, const char *nome, const char *motivo)
{
    if (a->num_ignorados++ >= MAX_IGNORADOS)
        return;
    bput(&a->ignorados, "%s{\"nome\":", a->num_ignorados > 1 ? "," : "");
    bstr(&a->ignorados, nome);
    bput(&a->ignorados, ",\"motivo\":");
    bstr(&a->ignorados, motivo);
    bput(&a->ignorados, "}");
}

// Arquivo para conferir um save do zip antes de restaurar
static void caminho_teste(char *saida, size_t n) { snprintf(saida, n, "%s/.backup-teste.srm", pasta_saves()); }

// Confere cada entrada: tem de ser saves/<core>/<save>.srm|.rtc ou
// states/<core>/<save>.state.auto (as tres ultimas partes do caminho) de um
// jogo da biblioteca, de tamanho que serve. Saves (.srm) sao extraidos e
// passam pela mesma conferencia do envio de um save (validar_save). Com a
// trava e a biblioteca relida.
static void analisar(FILE *f, entrada_t *e, int n, analise_t *a)
{
    a->itens = calloc(n ? n : 1, sizeof(plano_t));
    bool *jogo_visto = calloc(num_jogos ? num_jogos : 1, sizeof(bool));
    for (int i = 0; i < n; i++) {
        const char *nome = e[i].nome;
        size_t len = strlen(nome);
        const char *base = nome_do_arquivo(nome);
        // Pastas, sobras do macOS e o LEIAME do proprio backup: sem aviso
        if (!len || nome[len - 1] == '/' || strstr(nome, "__MACOSX") || base[0] == '.' ||
            strcasecmp(base, "LEIAME.txt") == 0)
            continue;
        // As tres ultimas partes: <tipo>/<core>/<arquivo> (com ou sem pasta em volta)
        char partes[MAX_CAMINHO];
        snprintf(partes, sizeof(partes), "%s", nome);
        char *barra = strrchr(partes, '/'), *core = NULL, *tipo = NULL;
        if (barra) {
            *barra = '\0';
            barra = strrchr(partes, '/');
            core = barra ? barra + 1 : NULL;
            if (barra) {
                *barra = '\0';
                barra = strrchr(partes, '/');
                tipo = barra ? barra + 1 : partes;
            }
        }
        plano_t *pl = &a->itens[a->n];
        memset(pl, 0, sizeof(*pl));
        if (!tipo || (strcmp(tipo, "saves") != 0 && strcmp(tipo, "states") != 0)) {
            ignorar(a, nome, "fora das pastas saves/ e states/");
            continue;
        }
        snprintf(pl->tipo, sizeof(pl->tipo), "%.7s", tipo);
        snprintf(pl->core, sizeof(pl->core), "%.*s", MAX_NOME - 1, core);
        snprintf(pl->arquivo, sizeof(pl->arquivo), "%.*s", MAX_NOME - 1, base);
        if (!nome_seguro(pl->core) || !nome_seguro(pl->arquivo) || !arquivo_de_backup(pl->tipo, pl->arquivo)) {
            ignorar(a, nome, "não é save nem estado automático");
            continue;
        }
        const char *ext = "state.auto";
        long long max = MAX_ESTADO;
        if (termina_com(pl->arquivo, ".srm")) {
            ext = "srm";
            max = MAX_SAVE_BYTES;
        }
        else if (termina_com(pl->arquivo, ".rtc")) {
            ext = "rtc";
            max = MAX_RTC;
        }
        if (e[i].tam == 0 || e[i].tam > max) {
            ignorar(a, nome, e[i].tam == 0 ? "arquivo vazio" : "grande demais para um save");
            continue;
        }
        // Jogo da biblioteca com esse nome; o do core do sistema primeiro
        int jogo = -1;
        for (int k = 0; k < num_jogos; k++) {
            char prefixo[MAX_CAMINHO];
            prefixo_saves(jogos[k].caminho, prefixo, sizeof(prefixo));
            size_t p = strlen(prefixo);
            if (strncmp(pl->arquivo, prefixo, p) != 0 || strcasecmp(pl->arquivo + p, ext) != 0)
                continue;
            if (jogo < 0 || strcmp(SISTEMAS[jogos[k].sistema].core, pl->core) == 0)
                jogo = k;
        }
        if (jogo < 0) {
            ignorar(a, nome, "o jogo não está no cartão");
            continue;
        }
        if (strcmp(ext, "srm") == 0) {
            char teste[MAX_CAMINHO + 32], msg[160];
            caminho_teste(teste, sizeof(teste));
            const char *motivo = extrair(f, &e[i], teste);
            if (!motivo)
                motivo = validar_save(&jogos[jogo], teste, e[i].tam, msg, sizeof(msg));
            remove(teste);
            if (motivo) {
                ignorar(a, nome, motivo);
                continue;
            }
        }
        pl->entrada = i;
        pl->jogo = jogo;
        pl->estado = strcmp(ext, "state.auto") == 0;
        snprintf(pl->final, sizeof(pl->final), "%s/%s/%s/%s", pasta_saves(), pl->tipo, pl->core, pl->arquivo);
        // O mesmo arquivo duas vezes (com e sem pasta em volta): vale o ultimo
        for (int k = 0; k < a->n; k++)
            if (strcmp(a->itens[k].final, pl->final) == 0) {
                a->itens[k] = *pl;
                pl = NULL;
                break;
            }
        if (!pl)
            continue;
        a->substitui += existe(pl->final);
        a->jogos += !jogo_visto[jogo];
        jogo_visto[jogo] = true;
        a->n++;
    }
    free(jogo_visto);
}

static char token_backup[33]; // o zip conferido que espera a confirmacao

static void caminho_backup(char *saida, size_t n) { snprintf(saida, n, "%s/.backup-restaurar.zip", pasta_saves()); }

void rotas_biblioteca_iniciar(void)
{
    char zip[MAX_CAMINHO + 32], parcial[MAX_CAMINHO + 48], teste[MAX_CAMINHO + 32];
    caminho_backup(zip, sizeof(zip));
    parcial_do(zip, parcial, sizeof(parcial));
    caminho_teste(teste, sizeof(teste));
    remove(zip);
    remove(parcial);
    remove(teste);
}

// Resposta da conferencia e da restauracao
static int responder_analise(struct mg_connection *conn, analise_t *a, const char *chave, int n)
{
    buf_t b = {0};
    bput(&b, "{\"%s\":%d,\"jogos\":%d,\"substitui\":%d,\"total_ignorados\":%d,\"ignorados\":[%s]", chave, n, a->jogos,
         a->substitui, a->num_ignorados, a->ignorados.p ? a->ignorados.p : "");
    if (strcmp(chave, "arquivos") == 0 && n > 0)
        bput(&b, ",\"token\":\"%s\"", token_backup);
    bput(&b, "}");
    free(a->ignorados.p);
    free(a->itens);
    return json(conn, &b);
}

// POST (multipart, o zip) -> {"arquivos","jogos","substitui","ignorados","token"}
static int api_backup_analisar(struct mg_connection *conn)
{
    rec_t *r = calloc(1, sizeof(rec_t));
    r->tipo = REC_BACKUP;
    caminho_backup(r->pasta, sizeof(r->pasta));
    pthread_mutex_lock(&trava);
    token_backup[0] = '\0'; // um zip novo substitui o que esperava
    pthread_mutex_unlock(&trava);
    receber_arquivos(conn, r);
    const char *falha = r->n == 0 ? "nenhum arquivo" : r->falha[0];
    char nome[MAX_NOME];
    snprintf(nome, sizeof(nome), "%s", r->nome[0]);
    free(r);
    if (falha) {
        char msg[160];
        snprintf(msg, sizeof(msg), "Backup recusado: %s.", falha);
        return erro(conn, 400, msg);
    }

    char zip[MAX_CAMINHO + 32];
    caminho_backup(zip, sizeof(zip));
    FILE *f = fopen(zip, "rb");
    entrada_t *e = NULL;
    int n = f ? ler_central(f, &e) : -1;
    if (n < 0) {
        if (f)
            fclose(f);
        remove(zip);
        return erro(conn, 400, "Este arquivo não é um zip de backup que o console consiga ler.");
    }
    analise_t a = {0};
    pthread_mutex_lock(&trava);
    reescanear();
    analisar(f, e, n, &a);
    fclose(f);
    free(e);
    if (a.n > 0) {
        unsigned char rnd[16];
        aleatorio(rnd, sizeof(rnd));
        for (int i = 0; i < 16; i++)
            snprintf(token_backup + i * 2, 3, "%02x", rnd[i]);
    }
    else
        remove(zip);
    int res = responder_analise(conn, &a, "arquivos", a.n);
    pthread_mutex_unlock(&trava);
    anotar("Backup de saves conferido: %s, %d arquivos", nome, a.n);
    return res;
}

// POST token -> {"restaurados","jogos","ignorados"}
static int api_backup_restaurar(struct mg_connection *conn)
{
    char corpo[128], token[40];
    if (!ler_corpo(conn, corpo, sizeof(corpo)) || !campo(corpo, "token", token, sizeof(token)) || !*token)
        return erro(conn, 400, "Pedido inválido.");
    char zip[MAX_CAMINHO + 32];
    caminho_backup(zip, sizeof(zip));
    pthread_mutex_lock(&trava);
    FILE *f = strcmp(token, token_backup) == 0 ? fopen(zip, "rb") : NULL;
    if (!f) {
        pthread_mutex_unlock(&trava);
        return erro(conn, 404, "Envie o backup de novo: o console não tem mais este arquivo.");
    }
    token_backup[0] = '\0';
    entrada_t *e = NULL;
    int n = ler_central(f, &e);
    analise_t a = {0};
    reescanear();
    if (n >= 0)
        analisar(f, e, n, &a);
    // Antes de mexer: o save atual de cada jogo entra no historico
    for (int i = 0; i < a.n; i++)
        if (!a.itens[i].estado)
            historico_registrar(jogos[a.itens[i].jogo].caminho);
    int feitos_agora = 0;
    for (int i = 0; i < a.n; i++) {
        plano_t *pl = &a.itens[i];
        char pasta[MAX_CAMINHO * 2], parcial[MAX_CAMINHO * 2 + 16], bak[MAX_CAMINHO * 2 + 8], msg[160];
        snprintf(pasta, sizeof(pasta), "%s/%s/%s", pasta_saves(), pl->tipo, pl->core);
        parcial_do(pl->final, parcial, sizeof(parcial));
        const char *motivo = criar_pastas(pasta) ? extrair(f, &e[pl->entrada], parcial) : "não deu para gravar no cartão";
        if (!motivo && termina_com(pl->arquivo, ".srm"))
            motivo = validar_save(&jogos[pl->jogo], parcial, e[pl->entrada].tam, msg, sizeof(msg));
        if (motivo) {
            remove(parcial);
            ignorar(&a, e[pl->entrada].nome, motivo);
            pl->jogo = -1;
            continue;
        }
        snprintf(bak, sizeof(bak), "%s.bak", pl->final);
        if (existe(pl->final))
            rename(pl->final, bak); // o atual vira copia anterior, como no envio de um save
        if (rename(parcial, pl->final) != 0) {
            remove(parcial);
            ignorar(&a, e[pl->entrada].nome, "não deu para gravar no cartão");
            pl->jogo = -1;
            continue;
        }
        feitos_agora++;
    }
    // Save restaurado sem o estado automatico junto: o estado de agora entraria
    // por cima dele (savestate_auto_load)
    for (int i = 0; i < a.n; i++) {
        plano_t *pl = &a.itens[i];
        if (pl->jogo < 0 || !termina_com(pl->arquivo, ".srm"))
            continue;
        bool com_estado = false;
        for (int k = 0; k < a.n && !com_estado; k++)
            com_estado = a.itens[k].jogo == pl->jogo && a.itens[k].estado && strcmp(a.itens[k].core, pl->core) == 0;
        if (!com_estado)
            afastar_estado_auto(jogos[pl->jogo].caminho, pl->core);
        historico_registrar(jogos[pl->jogo].caminho);
    }
    fclose(f);
    free(e);
    remove(zip);
    sync();
    if (feitos_agora > 0) {
        feitos.saves += feitos_agora;
        registrar_evento(true, "Backup restaurado: %d %s", feitos_agora, feitos_agora == 1 ? "arquivo" : "arquivos");
    }
    int res = responder_analise(conn, &a, "restaurados", feitos_agora);
    pthread_mutex_unlock(&trava);
    anotar("Backup de saves restaurado: %d arquivos", feitos_agora);
    return res;
}

// ----------------------------------------------------------------- rotas

int rotas_biblioteca(struct mg_connection *conn, const char *metodo, const char *uri, const char *query)
{
    bool get = strcmp(metodo, "GET") == 0, post = strcmp(metodo, "POST") == 0;
    if (get && strcmp(uri, "/api/jogo") == 0)
        return api_jogo(conn, query);
    if (post && strcmp(uri, "/api/jogo/nome") == 0)
        return api_nome(conn);
    if (post && strcmp(uri, "/api/jogo/ocultar") == 0)
        return api_ocultar(conn);
    if (post && strcmp(uri, "/api/jogo/nota") == 0)
        return api_nota(conn);
    if (get && strcmp(uri, "/api/jogo/manual") == 0)
        return api_manual_get(conn, query);
    if (post && strcmp(uri, "/api/jogo/manual") == 0)
        return api_manual_enviar(conn, query);
    if (post && strcmp(uri, "/api/jogo/manual/apagar") == 0)
        return api_manual_apagar(conn);
    if (get && strcmp(uri, "/api/saves/versao") == 0)
        return api_versao_get(conn, query);
    if (post && strcmp(uri, "/api/saves/versao/restaurar") == 0)
        return api_versao_restaurar(conn);
    if (get && strcmp(uri, "/api/saves/backup") == 0)
        return api_backup_get(conn);
    if (post && strcmp(uri, "/api/saves/backup/analisar") == 0)
        return api_backup_analisar(conn);
    if (post && strcmp(uri, "/api/saves/backup/restaurar") == 0)
        return api_backup_restaurar(conn);
    return 0;
}
