// Dirige a parte de rede do OTA como a tela fara (ota_atualizar em laco),
// contra o GitHub falso (ota_falso.py). Usado por ota_teste.sh.
//
// ota_teste <canal> <instalada> <pasta> <ca> [--cancelar-apos BYTES] [--so-buscar]
// Imprime uma linha final: etapa=... falha=... tag=... inicio=... baixados=...
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "atualizacao_rede.h"

static const char *ETAPA[] = {"ocioso", "buscando", "em_dia", "disponivel",
                              "baixando", "conferindo", "baixado", "falhou"};
static const char *FALHA[] = {"nenhuma", "sem_internet", "sem_curl", "limite", "resposta",
                              "sem_espaco", "rede", "defeito", "cartao", "cancelado"};

static int usos;
static void usar_rede(void) { usos++; }

static OtaEtapa esperar(long long cancelar_apos)
{
    OtaEtapa e;
    for (int i = 0; i < 60 * 200; i++) { // ate 60 s
        e = ota_atualizar();
        if (cancelar_apos > 0 && e == OTA_BAIXANDO && ota_baixados() >= cancelar_apos) {
            ota_cancelar();
            return ota_etapa();
        }
        if (e != OTA_BUSCANDO && e != OTA_BAIXANDO && e != OTA_CONFERINDO)
            return e;
        usleep(5000);
    }
    return ota_etapa();
}

int main(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "uso: %s <estavel|beta> <instalada> <pasta> <ca> [--cancelar-apos N] [--so-buscar]\n",
                argv[0]);
        return 2;
    }
    long long cancelar_apos = 0;
    int so_buscar = 0;
    for (int i = 5; i < argc; i++) {
        if (!strcmp(argv[i], "--cancelar-apos") && i + 1 < argc)
            cancelar_apos = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--so-buscar"))
            so_buscar = 1;
    }
    OtaConfig cfg = {.api = OTA_API_PADRAO, .pasta = argv[3], .curl = NULL, .ca = argv[4], .usar_rede = usar_rede};
    ota_configurar(&cfg);
    long long inicio = -1;
    ota_buscar(strcmp(argv[1], "beta") == 0 ? CANAL_BETA : CANAL_ESTAVEL, argv[2]);
    OtaEtapa e = esperar(0);
    if (e == OTA_DISPONIVEL && !so_buscar) {
        ota_baixar();
        inicio = ota_baixados(); // o que ja estava no cartao: retomada ou pacote pronto
        e = esperar(cancelar_apos);
    }
    const Release *r = ota_release();
    printf("etapa=%s falha=%s tag=%s inicio=%lld baixados=%lld total=%ld usos_rede=%s\n", ETAPA[e],
           FALHA[ota_falha()], r ? r->tag : "-", inicio, ota_baixados(), r ? r->tamanho : 0L,
           usos > 0 ? "sim" : "nao");
    return 0;
}
