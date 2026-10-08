// Teste do registro de uso no PC (make -C src/common/registro teste): escape
// JSON, formato, rotacao, falhas de escrita, varios processos e custo. Cada
// linha gravada e conferida depois pelo json do Python (alvo `teste`).
//
// Uso: teste_registro <pasta vazia>
#define _GNU_SOURCE
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "registro.h"

static int falhas;

// Uma conferencia: se `ok` falhou, conta e mostra a linha e o porque
static void confere(int linha, bool ok, const char *fmt, ...)
{
    if (ok)
        return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "FALHOU linha %d: ", linha);
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    falhas++;
}

static char *ler(const char *caminho)
{
    FILE *f = fopen(caminho, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *p = malloc(n + 1);
    p[fread(p, 1, n, f)] = '\0';
    fclose(f);
    return p;
}

static long tamanho(const char *caminho)
{
    struct stat st;
    return stat(caminho, &st) == 0 ? (long)st.st_size : -1;
}

static int linhas(const char *texto)
{
    int n = 0;
    for (const char *c = texto; c && *c; c++)
        n += *c == '\n';
    return n;
}

static void escape(const char *pasta)
{
    char arq[512];
    snprintf(arq, sizeof(arq), "%s/escape.jsonl", pasta);
    registro_configurar(arq, 0);
    registro_evento("teste", "aspas", "v=%s", "ele disse \"oi\" \\ fim");
    registro_evento("teste", "controle", "v=%s", "a\nb\tc\rd\x01\x1f\x7f");
    registro_evento("teste", "utf8", "v=%s", "ação é 日本 🎮");
    registro_evento("teste", "invalido", "v=%s", "a\377b\303(c\300\257d\355\240\200e\365\200\200\200f\342\202");
    registro_evento("teste", "nulo", "v=%s", getenv("INSERT_TESTE_SEM_VALOR")); // NULL
    registro_evento("teste \"origem\"", "evento\nnovo", "chave\"x=%s", "y");
    char *t = ler(arq);
    confere(__LINE__, t, "sem arquivo %s", arq);
    if (!t)
        return;
    confere(__LINE__, strstr(t, "\"v\":\"ele disse \\\"oi\\\" \\\\ fim\""), "aspas e barra: %s", t);
    confere(__LINE__, strstr(t, "\"v\":\"a\\nb\\tc\\rd\\u0001\\u001f\x7f\""), "controle: %s", t);
    confere(__LINE__, strstr(t, "\"v\":\"ação é 日本 🎮\""), "utf-8 valido passa como esta: %s", t);
    confere(__LINE__, strstr(t, "\"v\":\"a\\ufffdb\\ufffd(c\\ufffd\\ufffdd\\ufffd\\ufffd\\ufffde\\ufffd\\ufffd\\ufffd\\ufffdf\\ufffd\\ufffd\""),
            "utf-8 invalido vira U+FFFD: %s", t);
    confere(__LINE__, strstr(t, "\"v\":null"), "NULL vira null: %s", t);
    confere(__LINE__, strstr(t, "\"origem\":\"teste \\\"origem\\\"\",\"evento\":\"evento\\nnovo\""), "origem/evento: %s", t);
    confere(__LINE__, strstr(t, "\"chave\\\"x\":\"y\""), "chave escapada: %s", t);
    confere(__LINE__, linhas(t) == 6, "6 linhas, veio %d", linhas(t));
    free(t);
}

static void formato(const char *pasta)
{
    char arq[512];
    snprintf(arq, sizeof(arq), "%s/formato.jsonl", pasta);
    registro_configurar(arq, 0);
    registro_resultado("teste", "tipos", "ok", 1830,
                       "s=%s d=%d i=%i u=%u ld=%ld lu=%lu lld=%lld llu=%llu zu=%zu f=%f g=%g fixo=ajustes", "x", -1,
                       2, 3u, -4L, 5UL, -6LL, 7ULL, (size_t)8, 0.5, 1e10);
    registro_resultado("teste", "sem_ms", "falha", REGISTRO_SEM_MS, "motivo=%s", "sem rede");
    registro_evento_simples("teste", "vazio");
    registro_evento("teste", "nulo", NULL);
    // Formato que a biblioteca nao entende: para ali e marca o corte
    registro_evento("teste", "ruim", "a=%d b=%p c=%d", 1, (void *)arq, 3);
    registro_evento("teste", "sem_igual", "palavra a=%d", 1);
    registro_evento("teste", "infinito", "x=%f y=%g", 1.0 / 0.0, 0.0 / 0.0);
    // Texto longo: cortado em REGISTRO_MAX_TEXTO, sem quebrar um caractere de 2 bytes
    char longo[1000];
    for (int i = 0; i < 999; i++)
        longo[i] = i % 2 ? '\xa7' : '\xc3'; // "ç" repetido
    longo[999] = '\0';
    registro_evento("teste", "longo", "v=%s", longo);
    // Dados que nao cabem: os pares que sobram saem e o evento diz que cortou
    registro_dados_t d;
    registro_dados_iniciar(&d);
    for (int i = 0; i < 40; i++)
        registro_dados_texto(&d, "campo", longo);
    registro_escrever("teste", "cheio", NULL, REGISTRO_SEM_MS, &d);
    confere(__LINE__, d.cortado, "dados cheios marcam cortado");
    registro_dados_iniciar(&d);
    registro_dados_bool(&d, "sim", true);
    registro_dados_bool(&d, "nao", false);
    registro_dados_int(&d, "n", 42);
    registro_dados_real(&d, "r", 2.25);
    registro_escrever(NULL, NULL, NULL, -5, &d);

    char *t = ler(arq);
    confere(__LINE__, t, "sem arquivo %s", arq);
    if (!t)
        return;
    const char *tipos = "\"dados\":{\"s\":\"x\",\"d\":-1,\"i\":2,\"u\":3,\"ld\":-4,\"lu\":5,\"lld\":-6,\"llu\":7,\"zu\":8,\"f\":0.5,\"g\":1e+10,\"fixo\":\"ajustes\"},\"resultado\":\"ok\",\"ms\":1830}\n";
    confere(__LINE__, strstr(t, tipos), "tipos: %s", t);
    confere(__LINE__, strstr(t, "\"evento\":\"sem_ms\",\"dados\":{\"motivo\":\"sem rede\"},\"resultado\":\"falha\"}\n"), "sem ms: %s",
            t);
    confere(__LINE__, strstr(t, "\"evento\":\"vazio\",\"dados\":{}}\n"), "vazio: %s", t);
    confere(__LINE__, strstr(t, "\"evento\":\"nulo\",\"dados\":{}}\n"), "fmt NULL: %s", t);
    confere(__LINE__, strstr(t, "\"evento\":\"ruim\",\"dados\":{\"a\":1,\"_cortado\":true}}"), "formato ruim: %s", t);
    confere(__LINE__, strstr(t, "\"evento\":\"sem_igual\",\"dados\":{\"_cortado\":true}}"), "sem igual: %s", t);
    confere(__LINE__, strstr(t, "\"x\":null,\"y\":null"), "infinito e NaN: %s", t);
    const char *l = strstr(t, "\"evento\":\"longo\"");
    confere(__LINE__, l && strstr(l, "ç...\"}"), "longo cortado com reticencias");
    confere(__LINE__, strstr(t, "\"origem\":\"?\",\"evento\":\"?\",\"dados\":{\"sim\":true,\"nao\":false,\"n\":42,\"r\":2.25}}\n"),
            "construtor: %s", t);
    free(t);
}

static void rotacao(const char *pasta)
{
    char arq[512], velho[512], velho2[512];
    snprintf(arq, sizeof(arq), "%s/uso.jsonl", pasta);
    snprintf(velho, sizeof(velho), "%s/uso.1.jsonl", pasta);
    snprintf(velho2, sizeof(velho2), "%s/uso.2.jsonl", pasta);
    registro_configurar(arq, 4096);
    for (int i = 0; i < 500; i++)
        registro_evento("teste", "rotacao", "i=%d nome=%s", i, "Pokémon - Edição Cristal");
    long a = tamanho(arq), b = tamanho(velho);
    confere(__LINE__, a > 0 && a < 4096 + 512, "atual com %ld bytes", a);
    confere(__LINE__, b >= 4096 && b < 4096 + 512, "anterior com %ld bytes", b);
    confere(__LINE__, tamanho(velho2) < 0, "so dois arquivos");
    char *t = ler(arq);
    confere(__LINE__, t && strstr(t, "\"i\":499,"), "o ultimo evento fica no atual");
    free(t);
}

static void falha_de_escrita(const char *pasta)
{
    char longo[1200];
    memset(longo, 'a', sizeof(longo) - 1);
    longo[0] = '/';
    longo[sizeof(longo) - 1] = '\0';
    const char *ruins[] = {"/proc/registro/uso.jsonl", "/proc/version", pasta, "/nao/existe/mesmo/uso.jsonl", longo,
                           "/dev/full"};
    for (size_t i = 0; i < sizeof(ruins) / sizeof(ruins[0]); i++) {
        registro_configurar(ruins[i], 0);
        errno = 1234;
        registro_evento("teste", "falha", "i=%zu", i);
        registro_sincronizar();
        confere(__LINE__, errno == 1234, "errno mudou com %s", ruins[i]);
    }
    // Vazio: desligado
    registro_configurar("", 0);
    registro_evento_simples("teste", "desligado");
    // Pasta logs/ que ainda nao existe: criada no primeiro evento
    char arq[512];
    snprintf(arq, sizeof(arq), "%s/logs_novos/uso.jsonl", pasta);
    registro_configurar(arq, 0);
    registro_evento_simples("teste", "pasta_nova");
    confere(__LINE__, tamanho(arq) > 0, "pasta criada");
    // Somente leitura: nada acontece
    char ro[512];
    snprintf(ro, sizeof(ro), "%s/somente_leitura.jsonl", pasta);
    FILE *f = fopen(ro, "w");
    fclose(f);
    chmod(ro, 0444);
    registro_configurar(ro, 0);
    registro_evento_simples("teste", "ro");
    confere(__LINE__, geteuid() == 0 || tamanho(ro) == 0, "arquivo somente leitura ficou como estava");
}

// Quatro processos no mesmo arquivo, com rotacao: nenhuma linha misturada
static void processos(const char *pasta)
{
    char arq[512];
    snprintf(arq, sizeof(arq), "%s/varios.jsonl", pasta);
    registro_configurar(arq, 64 * 1024);
    fflush(NULL);
    pid_t filhos[4];
    for (int p = 0; p < 4; p++) {
        filhos[p] = fork();
        if (filhos[p] == 0) {
            for (int i = 0; i < 1000; i++)
                registro_evento("teste", "processo", "p=%d i=%d texto=%s", p, i, "um texto para encher a linha");
            _exit(0);
        }
    }
    for (int p = 0; p < 4; p++)
        waitpid(filhos[p], NULL, 0);
}

static void custo(const char *pasta)
{
    char arq[512];
    snprintf(arq, sizeof(arq), "%s/custo.jsonl", pasta);
    registro_configurar(arq, 0);
    const int N = 20000;
    long long t0 = registro_inicio();
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < N; i++)
        registro_resultado("launcher", "jogo_inserido", "ok", 1830, "sistema=%s nome=%s capa=%s i=%d", "GBA",
                           "Pokémon - Edição \"Esmeralda\"", "cartao", i);
    clock_gettime(CLOCK_MONOTONIC, &b);
    double us = ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e3 / N;
    printf("custo: %.2f us por evento (%d eventos, %lld ms; arquivo de %ld bytes)\n", us, N, registro_fim(t0),
           tamanho(arq));
    confere(__LINE__, us < 200, "evento caro demais: %.1f us", us);
    remove(arq); // grande e repetido: nao vale conferir linha a linha
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "uso: %s <pasta vazia>\n", argv[0]);
        return 2;
    }
    mkdir(argv[1], 0755);
    escape(argv[1]);
    formato(argv[1]);
    rotacao(argv[1]);
    falha_de_escrita(argv[1]);
    processos(argv[1]);
    custo(argv[1]);
    if (falhas) {
        fprintf(stderr, "%d falha(s)\n", falhas);
        return 1;
    }
    printf("registro: tudo certo\n");
    return 0;
}
