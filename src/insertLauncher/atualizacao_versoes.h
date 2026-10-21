// Regras da atualizacao pelo console (OTA), sem tela e sem rede: comparar
// versoes, ler o canal escolhido em Ajustes e escolher, na lista de releases
// do GitHub, a que o aparelho deve baixar. Fluxo: docs/ux/atualizacao-no-console.md.
//
// Canais: Estavel recebe so releases que nao sao pre-lancamento; Beta recebe
// so pre-lancamentos (-alpha.N, -beta.N). Nunca se oferece versao igual ou
// mais velha que a instalada.
#ifndef INSERT_ATUALIZACAO_VERSOES_H
#define INSERT_ATUALIZACAO_VERSOES_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// SemVer: MAIOR.MENOR.CORRECAO[-pre][+build]. O "v" inicial das tags e
// aceito; o +build e ignorado na comparacao, como manda o SemVer.
typedef struct {
    long maior, menor, correcao;
    char pre[48]; // "beta.2"; vazio na versao final
} Versao;

bool versao_ler(const char *texto, Versao *v);

// <0 se a < b, 0 se iguais, >0 se a > b. Ordem do SemVer:
// 0.1.0-alpha.8 < 0.1.0-beta.1 < 0.1.0-beta.2 < 0.1.0 < 0.2.0-beta.1.
int versao_comparar(const Versao *a, const Versao *b);

// Le a versao instalada (version.txt do cartao, "v0.1.0-beta.2\n").
bool versao_instalada_ler(const char *caminho, char *saida, size_t n);

typedef enum {
    CANAL_ESTAVEL = 0,
    CANAL_BETA = 1
} Canal;

// Fica em config/, que a atualizacao preserva como os outros ajustes.
#define ATUALIZACAO_ARQ_CANAL "/mnt/SDCARD/.tmp_update/config/insert_canal_atualizacao"

// Arquivo ausente ou com outro conteudo = Estavel (o padrao).
Canal canal_ler(const char *caminho);
bool canal_gravar(const char *caminho, Canal canal);
const char *canal_nome(Canal canal); // "estavel" / "beta", o que vai no arquivo

typedef struct {
    char tag[64];     // "v0.1.0-beta.3"
    char url[512];    // browser_download_url do insertOS-<tag>.zip
    char sha256[65];  // do campo digest ("sha256:<hex>") do asset
    long tamanho;     // bytes do zip
    char notas[2048]; // corpo da release, cortado sem partir UTF-8
} Release;

typedef enum {
    ESCOLHA_DISPONIVEL, // *saida preenchida
    ESCOLHA_EM_DIA,     // nada mais novo no canal
    ESCOLHA_ERRO        // JSON invalido ou versao instalada ilegivel
} Escolha;

// json: resposta de GET /repos/<dono>/<repo>/releases (uma lista). Ignora
// rascunhos, releases do outro canal, tags fora do SemVer e releases sem o
// zip ou sem o sha256 (sem hash nao ha como conferir o download).
Escolha atualizacao_escolher(const char *json, size_t n, Canal canal,
                             const char *instalada, Release *saida);

#ifdef __cplusplus
}
#endif

#endif
