#include "saves.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <zlib.h>

#include "ambiente.h"

#define ALINHAR8(x) (((x) + 7) & ~(size_t)7)

// RZIP do RA (libretro-common/streams/rzip_stream.c)
#define RZIP_MAGIC "#RZIPv\x01#"
#define RZIP_CABECALHO 20
#define RZIP_PEDACO 131072
#define RZIP_NIVEL 6

// ---------------------------------------------------------------- arquivo

// mkdir -p do diretorio do arquivo.
static void criar_pastas(const char *arquivo)
{
    char d[MOTOR_CAMINHO];
    snprintf(d, sizeof(d), "%s", arquivo);
    for (char *p = d + 1; *p; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        mkdir(d, 0755);
        *p = '/';
    }
}

// Grava em <arquivo>.tmp, sincroniza e renomeia.
static bool gravar_atomico(const char *arquivo, const void *dados, size_t tam)
{
    char tmp[MOTOR_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", arquivo);
    criar_pastas(arquivo);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "[motor] nao gravou %s: %s\n", tmp, strerror(errno));
        return false;
    }
    bool ok = fwrite(dados, 1, tam, f) == tam && fflush(f) == 0 && fsync(fileno(f)) == 0;
    ok = fclose(f) == 0 && ok;
    if (ok && rename(tmp, arquivo) != 0)
        ok = false;
    if (!ok) {
        fprintf(stderr, "[motor] nao gravou %s: %s\n", arquivo, strerror(errno));
        unlink(tmp);
    }
    return ok;
}

// Le o arquivo inteiro; NULL se nao existe. *tam recebe o tamanho.
static uint8_t *ler_tudo(const char *caminho, size_t *tam)
{
    FILE *f = fopen(caminho, "rb");
    if (!f)
        return NULL;
    uint8_t *buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long n = ftell(f);
        if (n >= 0 && fseek(f, 0, SEEK_SET) == 0 && (buf = malloc(n > 0 ? (size_t)n : 1))) {
            if (fread(buf, 1, (size_t)n, f) == (size_t)n)
                *tam = (size_t)n;
            else {
                free(buf);
                buf = NULL;
            }
        }
    }
    fclose(f);
    return buf;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }
static void poe32(uint8_t *p, uint32_t v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

// ------------------------------------------------------------------- SRAM

static void carregar_memoria(const core_t *c, unsigned id, const char *arquivo)
{
    uint8_t *mem = c->get_memory_data(id);
    size_t tam_mem = c->get_memory_size(id);
    if (!mem || !tam_mem)
        return;
    size_t tam = 0;
    uint8_t *dados = ler_tudo(arquivo, &tam);
    if (!dados)
        return;
    if (tam > tam_mem) {
        fprintf(stderr, "[motor] %s: %zu bytes, o core so guarda %zu; o resto foi ignorado\n", arquivo, tam, tam_mem);
        tam = tam_mem;
    }
    memcpy(mem, dados, tam);
    free(dados);
    fprintf(stderr, "[motor] carregou %s (%zu bytes)\n", arquivo, tam);
}

void saves_carregar_sram(const core_t *c)
{
    carregar_memoria(c, RETRO_MEMORY_SAVE_RAM, amb.arquivo_srm);
    carregar_memoria(c, RETRO_MEMORY_RTC, amb.arquivo_rtc);
}

static bool gravar_memoria(const core_t *c, unsigned id, const char *arquivo)
{
    const void *mem = c->get_memory_data(id);
    size_t tam = c->get_memory_size(id);
    if (!mem || !tam) // o core nao tem esse tipo de memoria
        return true;
    return gravar_atomico(arquivo, mem, tam);
}

bool saves_gravar_sram(const core_t *c)
{
    bool a = gravar_memoria(c, RETRO_MEMORY_SAVE_RAM, amb.arquivo_srm);
    bool b = gravar_memoria(c, RETRO_MEMORY_RTC, amb.arquivo_rtc);
    return a && b;
}

// ------------------------------------------------------------------- RZIP

// Descomprime um RZIP. NULL se nao for RZIP valido (o chamador trata o
// arquivo como cru).
static uint8_t *rzip_ler(const uint8_t *in, size_t tam_in, size_t *tam_out)
{
    if (tam_in < RZIP_CABECALHO || memcmp(in, RZIP_MAGIC, 8) != 0)
        return NULL;
    uint32_t pedaco = le32(in + 8);
    uint64_t total = le64(in + 12);
    if (!pedaco || total > (uint64_t)256 * 1024 * 1024)
        return NULL;
    uint8_t *out = malloc(total ? (size_t)total : 1);
    if (!out)
        return NULL;
    size_t pos = RZIP_CABECALHO, feito = 0;
    while (feito < total) {
        if (pos + 4 > tam_in)
            goto erro;
        uint32_t comp = le32(in + pos);
        pos += 4;
        if (comp > tam_in - pos)
            goto erro;
        uLongf saida = (uLongf)(total - feito < pedaco ? total - feito : pedaco);
        if (uncompress(out + feito, &saida, in + pos, comp) != Z_OK || saida == 0)
            goto erro;
        pos += comp;
        feito += saida;
    }
    *tam_out = (size_t)total;
    return out;
erro:
    free(out);
    return NULL;
}

// Comprime em RZIP (zlib nivel 6, pedacos de 128 KiB) como o RA.
static uint8_t *rzip_gravar(const uint8_t *in, size_t tam_in, size_t *tam_out)
{
    size_t pedacos = (tam_in + RZIP_PEDACO - 1) / RZIP_PEDACO;
    size_t cap = RZIP_CABECALHO + pedacos * (4 + compressBound(RZIP_PEDACO));
    uint8_t *out = malloc(cap);
    if (!out)
        return NULL;
    memcpy(out, RZIP_MAGIC, 8);
    poe32(out + 8, RZIP_PEDACO);
    poe32(out + 12, (uint32_t)tam_in);
    poe32(out + 16, (uint32_t)((uint64_t)tam_in >> 32));
    size_t pos = RZIP_CABECALHO;
    for (size_t feito = 0; feito < tam_in; feito += RZIP_PEDACO) {
        size_t n = tam_in - feito < RZIP_PEDACO ? tam_in - feito : RZIP_PEDACO;
        uLongf comp = compressBound(RZIP_PEDACO);
        if (compress2(out + pos + 4, &comp, in + feito, n, RZIP_NIVEL) != Z_OK) {
            free(out);
            return NULL;
        }
        poe32(out + pos, (uint32_t)comp);
        pos += 4 + comp;
    }
    *tam_out = pos;
    return out;
}

// ----------------------------------------------------------------- estado

bool saves_gravar_estado(const core_t *c, const char *caminho)
{
    size_t n = c->serialize_size();
    if (!n)
        return false;
    // RASTATE v1: "RASTATE\1", "MEM " + tamanho + dados alinhados a 8, "END " + 0
    size_t tam = 8 + 8 + ALINHAR8(n) + 8;
    uint8_t *est = calloc(1, tam);
    if (!est)
        return false;
    memcpy(est, "RASTATE\x01", 8);
    memcpy(est + 8, "MEM ", 4);
    poe32(est + 12, (uint32_t)n);
    if (!c->serialize(est + 16, n)) {
        fprintf(stderr, "[motor] o core nao serializou o estado\n");
        free(est);
        return false;
    }
    memcpy(est + 16 + ALINHAR8(n), "END ", 4);

    size_t tam_zip = 0;
    uint8_t *zip = rzip_gravar(est, tam, &tam_zip);
    free(est);
    if (!zip)
        return false;
    bool ok = gravar_atomico(caminho, zip, tam_zip);
    free(zip);
    if (ok)
        fprintf(stderr, "[motor] gravou %s (%zu bytes do core, %zu no arquivo)\n", caminho, n, tam_zip);
    return ok;
}

bool saves_carregar_estado(const core_t *c, const char *caminho)
{
    size_t tam_arq = 0;
    uint8_t *arq = ler_tudo(caminho, &tam_arq);
    if (!arq)
        return false;

    size_t tam = tam_arq;
    uint8_t *dados = rzip_ler(arq, tam_arq, &tam);
    if (dados)
        free(arq);
    else {
        dados = arq; // sem compressao
        tam = tam_arq;
    }

    const uint8_t *mem = dados;
    size_t tam_mem = tam;
    if (tam >= 8 && memcmp(dados, "RASTATE", 7) == 0 && dados[7] == 1) {
        mem = NULL;
        // Blocos: tag(4) + tamanho u32 + dados alinhados a 8; para no "END ".
        for (size_t pos = 8; pos + 8 <= tam;) {
            uint32_t n = le32(dados + pos + 4);
            if (memcmp(dados + pos, "END ", 4) == 0)
                break;
            if (n > tam - pos - 8)
                break;
            if (memcmp(dados + pos, "MEM ", 4) == 0) {
                mem = dados + pos + 8;
                tam_mem = n;
                break;
            }
            pos += 8 + ALINHAR8(n); // ACHV, RPLY e desconhecidos
        }
    }
    // Sem cabecalho RASTATE: formato antigo, o arquivo inteiro e do core.

    bool ok = mem && c->unserialize(mem, tam_mem);
    if (ok)
        fprintf(stderr, "[motor] carregou o estado %s (%zu bytes do core)\n", caminho, tam_mem);
    else
        fprintf(stderr, "[motor] o core recusou o estado %s\n", caminho);
    free(dados);
    return ok;
}
