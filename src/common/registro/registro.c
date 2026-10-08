// Registro de uso do insertOS (registro.h, docs/registro.md).
#define _GNU_SOURCE
#include "registro.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// Linha inteira: cabecalho, dados e fim cabem com folga
#define TAM_LINHA (REGISTRO_MAX_DADOS + 640)
#define TAM_CAMINHO 512

static const char *caminho_fixo; // registro_configurar
static long max_fixo;

// --------------------------------------------------------------- texto JSON

// Tamanho de um caractere UTF-8 valido em `s`, ou 0 (byte solto, sequencia
// curta ou longa demais, surrogate, acima de U+10FFFF). O '\0' do fim nunca
// e continuacao, entao nao se le alem da string.
static int utf8_tam(const unsigned char *s)
{
    unsigned c = s[0], cp, min;
    int n;
    if (c < 0x80)
        return 1;
    if (c >= 0xC2 && c <= 0xDF) {
        n = 2;
        cp = c & 0x1F;
        min = 0x80;
    }
    else if (c >= 0xE0 && c <= 0xEF) {
        n = 3;
        cp = c & 0x0F;
        min = 0x800;
    }
    else if (c >= 0xF0 && c <= 0xF4) {
        n = 4;
        cp = c & 0x07;
        min = 0x10000;
    }
    else
        return 0;
    for (int k = 1; k < n; k++) {
        if ((s[k] & 0xC0) != 0x80)
            return 0;
        cp = cp << 6 | (s[k] & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
        return 0;
    return n;
}

// Acrescenta `k` bytes em out[*n]; false se nao couber (sobra 1 para o '\0')
static bool por(char *out, size_t cap, size_t *n, const char *s, size_t k)
{
    if (*n + k >= cap)
        return false;
    memcpy(out + *n, s, k);
    *n += k;
    out[*n] = '\0';
    return true;
}

// `s` como string JSON, com aspas. Controle vira \n, \t ou \u00XX; byte que
// nao e UTF-8 valido vira U+FFFD (o arquivo fica sempre UTF-8 valido). Mais
// de REGISTRO_MAX_TEXTO bytes: corta num limite de caractere e poe "...".
static bool por_texto(char *out, size_t cap, size_t *n, const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    size_t lidos = 0;
    if (!por(out, cap, n, "\"", 1))
        return false;
    while (*p) {
        int k = utf8_tam(p);
        if (lidos + (k ? k : 1) > REGISTRO_MAX_TEXTO) {
            if (!por(out, cap, n, "...", 3))
                return false;
            break;
        }
        char esc[8];
        const char *v = esc;
        size_t m;
        if (k == 0) {
            v = "\\ufffd";
            m = 6;
            k = 1;
        }
        else if (*p == '"' || *p == '\\') {
            esc[0] = '\\';
            esc[1] = (char)*p;
            m = 2;
        }
        else if (*p == '\n') {
            v = "\\n";
            m = 2;
        }
        else if (*p == '\t') {
            v = "\\t";
            m = 2;
        }
        else if (*p == '\r') {
            v = "\\r";
            m = 2;
        }
        else if (*p < 0x20) {
            m = (size_t)snprintf(esc, sizeof(esc), "\\u%04x", *p);
        }
        else {
            v = (const char *)p;
            m = (size_t)k;
        }
        if (!por(out, cap, n, v, m))
            return false;
        p += k;
        lidos += k;
    }
    return por(out, cap, n, "\"", 1);
}

// ------------------------------------------------------------------- dados

void registro_dados_iniciar(registro_dados_t *d)
{
    d->n = 0;
    d->json[0] = '\0';
    d->cortado = false;
}

// ,"chave": antes do valor. Devolve onde o par comeca (para desfazer).
static bool comecar_par(registro_dados_t *d, const char *chave, size_t *antes)
{
    *antes = d->n;
    if (d->n && !por(d->json, sizeof(d->json), &d->n, ",", 1))
        return false;
    return por_texto(d->json, sizeof(d->json), &d->n, chave ? chave : "") &&
           por(d->json, sizeof(d->json), &d->n, ":", 1);
}

// Nao coube: o par inteiro sai e o evento avisa que foi cortado
static void desfazer(registro_dados_t *d, size_t antes)
{
    d->n = antes;
    d->json[antes] = '\0';
    d->cortado = true;
}

static void par_cru(registro_dados_t *d, const char *chave, const char *valor)
{
    size_t antes;
    if (!comecar_par(d, chave, &antes) || !por(d->json, sizeof(d->json), &d->n, valor, strlen(valor)))
        desfazer(d, antes);
}

void registro_dados_texto(registro_dados_t *d, const char *chave, const char *valor)
{
    size_t antes;
    if (!valor) {
        par_cru(d, chave, "null");
        return;
    }
    if (!comecar_par(d, chave, &antes) || !por_texto(d->json, sizeof(d->json), &d->n, valor))
        desfazer(d, antes);
}

void registro_dados_int(registro_dados_t *d, const char *chave, long long valor)
{
    char v[24];
    snprintf(v, sizeof(v), "%lld", valor);
    par_cru(d, chave, v);
}

void registro_dados_real(registro_dados_t *d, const char *chave, double valor)
{
    char v[32];
    if (isfinite(valor)) // NaN e infinito nao existem em JSON
        snprintf(v, sizeof(v), "%.6g", valor);
    else
        snprintf(v, sizeof(v), "null");
    par_cru(d, chave, v);
}

void registro_dados_bool(registro_dados_t *d, const char *chave, bool valor)
{
    par_cru(d, chave, valor ? "true" : "false");
}

// "chave=%s chave2=%d ..." (registro.h). Formato que nao se entende: para
// ali (os argumentos seguintes nao tem tipo conhecido) e marca o corte.
static void dados_por_formato(registro_dados_t *d, const char *fmt, va_list ap)
{
    const char *p = fmt;
    while (p && *p) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        size_t k = strcspn(p, "= ");
        if (p[k] != '=' || k == 0) {
            d->cortado = true;
            return;
        }
        char chave[64];
        snprintf(chave, sizeof(chave), "%.*s", (int)(k < sizeof(chave) ? k : sizeof(chave) - 1), p);
        p += k + 1;
        if (*p != '%') { // valor fixo, ate o proximo espaco
            char valor[REGISTRO_MAX_TEXTO];
            size_t m = strcspn(p, " ");
            snprintf(valor, sizeof(valor), "%.*s", (int)(m < sizeof(valor) ? m : sizeof(valor) - 1), p);
            registro_dados_texto(d, chave, valor);
            p += m;
            continue;
        }
        p++;
        int longo = 0;
        bool z = false;
        while (*p == 'l' && longo < 2) {
            longo++;
            p++;
        }
        if (*p == 'z' && longo == 0) {
            z = true;
            p++;
        }
        char c = *p ? *p++ : '\0';
        if (c == 's' && longo == 0 && !z)
            registro_dados_texto(d, chave, va_arg(ap, const char *));
        else if ((c == 'd' || c == 'i') && !z) {
            long long v;
            if (longo == 2)
                v = va_arg(ap, long long);
            else if (longo == 1)
                v = va_arg(ap, long);
            else
                v = va_arg(ap, int);
            registro_dados_int(d, chave, v);
        }
        else if (c == 'u') {
            unsigned long long v;
            if (z)
                v = va_arg(ap, size_t);
            else if (longo == 2)
                v = va_arg(ap, unsigned long long);
            else if (longo == 1)
                v = va_arg(ap, unsigned long);
            else
                v = va_arg(ap, unsigned);
            registro_dados_int(d, chave, (long long)v);
        }
        else if ((c == 'f' || c == 'g') && !z && longo < 2)
            registro_dados_real(d, chave, va_arg(ap, double));
        else {
            d->cortado = true;
            return;
        }
    }
}

// ------------------------------------------------------------------- tempo

long long registro_inicio(void)
{
    struct timespec ts;
#ifdef CLOCK_BOOTTIME
    if (clock_gettime(CLOCK_BOOTTIME, &ts) != 0)
#endif
        clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

long long registro_fim(long long inicio) { return registro_inicio() - inicio; }

// ---------------------------------------------------------------- arquivo

void registro_configurar(const char *caminho, long max_bytes)
{
    caminho_fixo = caminho;
    max_fixo = max_bytes;
}

// Arquivo do registro, ou NULL se desligado (INSERT_REGISTRO vazio)
static const char *caminho_atual(void)
{
    if (caminho_fixo)
        return *caminho_fixo ? caminho_fixo : NULL;
    const char *env = getenv("INSERT_REGISTRO");
    if (env)
        return *env ? env : NULL;
    return REGISTRO_ARQUIVO;
}

static long max_atual(void)
{
    if (max_fixo > 0)
        return max_fixo;
    const char *env = getenv("INSERT_REGISTRO_MAX");
    long v = env ? atol(env) : 0;
    return v > 0 ? v : REGISTRO_MAX_BYTES;
}

static int abrir(const char *caminho)
{
    int fd = open(caminho, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0 && errno == ENOENT) { // logs/ ainda nao existe (cartao novo)
        char pasta[TAM_CAMINHO];
        snprintf(pasta, sizeof(pasta), "%s", caminho);
        char *barra = strrchr(pasta, '/');
        if (barra && barra != pasta) {
            *barra = '\0';
            mkdir(pasta, 0755);
            fd = open(caminho, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
        }
    }
    return fd;
}

// Passou do limite: uso.jsonl vira uso.1.jsonl (o .1 anterior sai). So
// renomeia se o arquivo no caminho ainda e o que escrevemos: outro programa
// pode ter girado antes.
static void girar(int fd, const char *caminho)
{
    struct stat meu, atual;
    if (fstat(fd, &meu) != 0 || meu.st_size < max_atual())
        return;
    if (stat(caminho, &atual) != 0 || atual.st_ino != meu.st_ino || atual.st_dev != meu.st_dev)
        return;
    char antigo[TAM_CAMINHO + 8];
    size_t n = strlen(caminho);
    if (n > 6 && strcmp(caminho + n - 6, ".jsonl") == 0)
        snprintf(antigo, sizeof(antigo), "%.*s.1.jsonl", (int)(n - 6), caminho);
    else
        snprintf(antigo, sizeof(antigo), "%s.1", caminho);
    rename(caminho, antigo);
}

static void gravar(const char *linha, size_t n)
{
    const char *caminho = caminho_atual();
    if (!caminho || strlen(caminho) >= TAM_CAMINHO)
        return;
    int fd = abrir(caminho);
    if (fd < 0)
        return;
    ssize_t r;
    do
        r = write(fd, linha, n);
    while (r < 0 && errno == EINTR);
    if (r > 0)
        girar(fd, caminho);
    close(fd);
}

void registro_sincronizar(void)
{
    int erro = errno;
    const char *caminho = caminho_atual();
    int fd = caminho ? open(caminho, O_WRONLY | O_APPEND | O_CLOEXEC) : -1;
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
    errno = erro;
}

// ------------------------------------------------------------------ evento

void registro_escrever(const char *origem, const char *evento, const char *resultado, long long ms,
                       const registro_dados_t *d)
{
    int erro = errno; // quem chama pode estar no meio de tratar um erro
    char linha[TAM_LINHA], t[32];
    size_t n = 0;
    time_t agora = time(NULL);
    struct tm tm;
    if (!gmtime_r(&agora, &tm) || !strftime(t, sizeof(t), "%Y-%m-%dT%H:%M:%SZ", &tm))
        snprintf(t, sizeof(t), "1970-01-01T00:00:00Z");
    n = (size_t)snprintf(linha, sizeof(linha), "{\"t\":\"%s\",\"mono\":%lld,\"origem\":", t, registro_inicio());
    bool ok = n < sizeof(linha) && por_texto(linha, sizeof(linha), &n, origem ? origem : "?") &&
              por(linha, sizeof(linha), &n, ",\"evento\":", 10) &&
              por_texto(linha, sizeof(linha), &n, evento ? evento : "?") &&
              por(linha, sizeof(linha), &n, ",\"dados\":{", 10);
    if (ok && d && d->n)
        ok = por(linha, sizeof(linha), &n, d->json, d->n);
    if (ok && d && d->cortado)
        ok = por(linha, sizeof(linha), &n, d->n ? ",\"_cortado\":true" : "\"_cortado\":true", d->n ? 16 : 15);
    ok = ok && por(linha, sizeof(linha), &n, "}", 1);
    if (ok && resultado)
        ok = por(linha, sizeof(linha), &n, ",\"resultado\":", 13) && por_texto(linha, sizeof(linha), &n, resultado);
    if (ok && ms >= 0) {
        char v[32];
        int k = snprintf(v, sizeof(v), ",\"ms\":%lld", ms);
        ok = por(linha, sizeof(linha), &n, v, (size_t)k);
    }
    if (ok && por(linha, sizeof(linha), &n, "}\n", 2))
        gravar(linha, n);
    errno = erro;
}

void registro_evento(const char *origem, const char *evento, const char *fmt, ...)
{
    registro_dados_t d;
    registro_dados_iniciar(&d);
    va_list ap;
    va_start(ap, fmt);
    dados_por_formato(&d, fmt, ap);
    va_end(ap);
    registro_escrever(origem, evento, NULL, REGISTRO_SEM_MS, &d);
}

void registro_evento_simples(const char *origem, const char *evento)
{
    registro_escrever(origem, evento, NULL, REGISTRO_SEM_MS, NULL);
}

void registro_resultado(const char *origem, const char *evento, const char *resultado, long long ms,
                        const char *fmt, ...)
{
    registro_dados_t d;
    registro_dados_iniciar(&d);
    va_list ap;
    va_start(ap, fmt);
    dados_por_formato(&d, fmt, ap);
    va_end(ap);
    registro_escrever(origem, evento, resultado, ms, &d);
}
