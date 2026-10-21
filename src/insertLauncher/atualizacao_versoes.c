// Regras da atualizacao pelo console: ver atualizacao_versoes.h.
#include "atualizacao_versoes.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cjson/cJSON.h"

// Numero do nucleo: so digitos, sem zero a esquerda (SemVer).
static const char *ler_numero(const char *p, long *saida)
{
    if (!isdigit((unsigned char)*p))
        return NULL;
    if (p[0] == '0' && isdigit((unsigned char)p[1]))
        return NULL;
    char *fim;
    errno = 0;
    long n = strtol(p, &fim, 10);
    if (errno || n < 0)
        return NULL;
    *saida = n;
    return fim;
}

static bool id_numerico(const char *id, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (!isdigit((unsigned char)id[i]))
            return false;
    return n > 0;
}

// Identificadores [0-9A-Za-z-] separados por ponto, nenhum vazio. No
// pre-lancamento os numericos nao tem zero a esquerda; no +build podem ter.
static bool ids_validos(const char *p, size_t n, bool zero_ok)
{
    if (n == 0)
        return false;
    size_t ini = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && p[i] != '.') {
            if (!isalnum((unsigned char)p[i]) && p[i] != '-')
                return false;
            continue;
        }
        size_t tam = i - ini;
        if (tam == 0)
            return false;
        if (!zero_ok && id_numerico(p + ini, tam) && tam > 1 && p[ini] == '0')
            return false;
        ini = i + 1;
    }
    return true;
}

bool versao_ler(const char *texto, Versao *v)
{
    if (!texto || !v)
        return false;
    const char *p = texto;
    if (*p == 'v' || *p == 'V')
        p++;
    Versao r;
    memset(&r, 0, sizeof(r));
    if (!(p = ler_numero(p, &r.maior)) || *p++ != '.')
        return false;
    if (!(p = ler_numero(p, &r.menor)) || *p++ != '.')
        return false;
    if (!(p = ler_numero(p, &r.correcao)))
        return false;
    if (*p == '-') {
        p++;
        size_t n = strcspn(p, "+");
        if (!ids_validos(p, n, false) || n >= sizeof(r.pre))
            return false;
        memcpy(r.pre, p, n);
        r.pre[n] = '\0';
        p += n;
    }
    if (*p == '+') {
        p++;
        size_t n = strlen(p);
        if (!ids_validos(p, n, true))
            return false;
        p += n;
    }
    if (*p != '\0')
        return false;
    *v = r;
    return true;
}

static int comparar_long(long a, long b)
{
    return (a > b) - (a < b);
}

// Compara um identificador do pre-lancamento: numericos pelo valor e antes
// dos alfanumericos; alfanumericos pela ordem ASCII.
static int comparar_id(const char *a, size_t na, const char *b, size_t nb)
{
    bool num_a = id_numerico(a, na), num_b = id_numerico(b, nb);
    if (num_a && num_b) {
        if (na != nb) // sem zero a esquerda: mais digitos = maior
            return na < nb ? -1 : 1;
        int c = memcmp(a, b, na);
        return (c > 0) - (c < 0);
    }
    if (num_a != num_b)
        return num_a ? -1 : 1;
    size_t m = na < nb ? na : nb;
    int c = memcmp(a, b, m);
    if (c)
        return (c > 0) - (c < 0);
    return comparar_long((long)na, (long)nb);
}

int versao_comparar(const Versao *a, const Versao *b)
{
    int c;
    if ((c = comparar_long(a->maior, b->maior)))
        return c;
    if ((c = comparar_long(a->menor, b->menor)))
        return c;
    if ((c = comparar_long(a->correcao, b->correcao)))
        return c;
    // Versao final vem depois de qualquer pre-lancamento dela.
    if (!a->pre[0] || !b->pre[0])
        return (!a->pre[0]) - (!b->pre[0]);

    const char *pa = a->pre, *pb = b->pre;
    for (;;) {
        size_t na = strcspn(pa, "."), nb = strcspn(pb, ".");
        if ((c = comparar_id(pa, na, pb, nb)))
            return c;
        pa += na;
        pb += nb;
        if (!*pa || !*pb) // mais identificadores = maior
            return (*pa != '\0') - (*pb != '\0');
        pa++;
        pb++;
    }
}

static void aparar(char *s)
{
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1]))
        s[--n] = '\0';
    size_t i = 0;
    while (s[i] && isspace((unsigned char)s[i]))
        i++;
    if (i)
        memmove(s, s + i, n - i + 1);
}

bool versao_instalada_ler(const char *caminho, char *saida, size_t n)
{
    if (!n)
        return false;
    saida[0] = '\0';
    FILE *f = fopen(caminho, "r");
    if (!f)
        return false;
    bool ok = fgets(saida, (int)n, f) != NULL;
    fclose(f);
    if (!ok)
        return false;
    aparar(saida);
    Versao v;
    return versao_ler(saida, &v);
}

const char *canal_nome(Canal canal)
{
    return canal == CANAL_BETA ? "beta" : "estavel";
}

Canal canal_ler(const char *caminho)
{
    char buf[32] = "";
    FILE *f = fopen(caminho, "r");
    if (!f)
        return CANAL_ESTAVEL;
    if (!fgets(buf, sizeof(buf), f))
        buf[0] = '\0';
    fclose(f);
    aparar(buf);
    return strcmp(buf, "beta") == 0 ? CANAL_BETA : CANAL_ESTAVEL;
}

bool canal_gravar(const char *caminho, Canal canal)
{
    // Grava num temporario e troca com rename(): energia caindo no meio nao
    // deixa o arquivo pela metade.
    char tmp[512];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", caminho) >= (int)sizeof(tmp))
        return false;
    FILE *f = fopen(tmp, "w");
    if (!f)
        return false;
    bool ok = fprintf(f, "%s\n", canal_nome(canal)) > 0;
    ok = (fclose(f) == 0) && ok;
    if (!ok || rename(tmp, caminho) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

// Copia cortando no limite sem partir um caractere UTF-8 no meio.
static void copiar_utf8(char *dest, size_t n, const char *orig)
{
    size_t tam = strlen(orig);
    if (tam >= n) {
        tam = n - 1;
        while (tam && ((unsigned char)orig[tam] & 0xC0) == 0x80)
            tam--;
    }
    memcpy(dest, orig, tam);
    dest[tam] = '\0';
}

static bool hex64(const char *s)
{
    if (strlen(s) != 64)
        return false;
    for (int i = 0; i < 64; i++)
        if (!isxdigit((unsigned char)s[i]))
            return false;
    return true;
}

static const char *texto(const cJSON *obj, const char *campo)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, campo);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

// Preenche *r com o zip insertOS-<tag>.zip da release; false se faltar algo.
static bool ler_asset(const cJSON *rel, const char *tag, Release *r)
{
    char esperado[96];
    if (snprintf(esperado, sizeof(esperado), "insertOS-%s.zip", tag) >= (int)sizeof(esperado))
        return false;
    const cJSON *a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(rel, "assets"))
    {
        const char *nome = texto(a, "name");
        if (!nome || strcmp(nome, esperado) != 0)
            continue;
        const char *url = texto(a, "browser_download_url");
        const char *digest = texto(a, "digest");
        const cJSON *tam = cJSON_GetObjectItemCaseSensitive(a, "size");
        if (!url || strncmp(url, "https://", 8) != 0 || strlen(url) >= sizeof(r->url))
            return false;
        if (!digest || strncmp(digest, "sha256:", 7) != 0 || !hex64(digest + 7))
            return false;
        if (!cJSON_IsNumber(tam) || tam->valuedouble <= 0)
            return false;
        snprintf(r->url, sizeof(r->url), "%s", url);
        for (int i = 0; i < 64; i++)
            r->sha256[i] = (char)tolower((unsigned char)digest[7 + i]);
        r->sha256[64] = '\0';
        r->tamanho = (long)tam->valuedouble;
        return true;
    }
    return false;
}

Escolha atualizacao_escolher(const char *json, size_t n, Canal canal,
                             const char *instalada, Release *saida)
{
    Versao atual;
    if (!json || !saida || !versao_ler(instalada, &atual))
        return ESCOLHA_ERRO;
    cJSON *raiz = cJSON_ParseWithLength(json, n);
    if (!cJSON_IsArray(raiz)) {
        cJSON_Delete(raiz);
        return ESCOLHA_ERRO;
    }

    bool achou = false;
    Versao melhor = atual; // so serve o que for mais novo que a instalada
    const cJSON *rel;
    cJSON_ArrayForEach(rel, raiz)
    {
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "draft")))
            continue;
        bool pre = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "prerelease"));
        if (pre != (canal == CANAL_BETA))
            continue;
        const char *tag = texto(rel, "tag_name");
        Versao v;
        if (!tag || strlen(tag) >= sizeof(saida->tag) || !versao_ler(tag, &v))
            continue;
        // A flag e o nome precisam concordar: tag com -pre marcada como
        // estavel (ou o contrario) e erro de publicacao, nao se oferece.
        if ((v.pre[0] != '\0') != pre)
            continue;
        if (versao_comparar(&v, &melhor) <= 0)
            continue;
        Release r;
        memset(&r, 0, sizeof(r));
        if (!ler_asset(rel, tag, &r))
            continue;
        snprintf(r.tag, sizeof(r.tag), "%s", tag);
        const char *corpo = texto(rel, "body");
        copiar_utf8(r.notas, sizeof(r.notas), corpo ? corpo : "");
        *saida = r;
        melhor = v;
        achou = true;
    }
    cJSON_Delete(raiz);
    return achou ? ESCOLHA_DISPONIVEL : ESCOLHA_EM_DIA;
}
