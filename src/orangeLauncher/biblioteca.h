// Regras da biblioteca do OrangeOS, comuns ao launcher e ao orangeServidor:
// sistemas e extensoes, nome limpo, capas, saves, recentes e apagar jogo.
// Sem SDL: o servidor nao desenha nada.
#ifndef ORANGE_BIBLIOTECA_H
#define ORANGE_BIBLIOTECA_H

#include <stdbool.h>
#include <stddef.h>

#define MAX_JOGOS 2048
#define MAX_CAMINHO 512
#define MAX_NOME 128

typedef enum { SIS_GB,
               SIS_GBC,
               SIS_GBA,
               SIS_PICO8,
               NUM_SISTEMAS } sistema_t;

typedef struct {
    const char *chave;
    const char *rotulo;
    const char *emu;   // pasta do emulador no SD do Onion (Emu/<emu>/launch.sh)
    const char *pasta; // pasta das ROMs (Roms/<pasta>), destino dos jogos enviados
    const char *core;  // pasta de saves do core padrao (saves/<core>/), destino dos saves enviados
} sistema_info_t;

extern const sistema_info_t SISTEMAS[NUM_SISTEMAS];

// De onde vem a imagem do label. AUTO usa a melhor disponivel: a do proprio
// jogo (so PICO-8), a imagem do cartao (pasta Imgs, como o scraper do Onion
// grava) e, sem nenhuma, o label gerado.
typedef enum { CAPA_AUTO,
               CAPA_GERADA,
               CAPA_JOGO,
               CAPA_CARTAO,
               NUM_CAPAS } capa_t;

extern const char *CAPA_CHAVE[NUM_CAPAS];
extern const char *CAPA_ROTULO[NUM_CAPAS];

typedef struct {
    char caminho[MAX_CAMINHO];
    char nome[MAX_NOME];
    sistema_t sistema;
    capa_t capa; // escolha de quem usa; AUTO por padrao
} jogo_t;

// Sistema pela extensao do arquivo, ou -1 se nao for jogo.
int sistema_por_extensao(const char *arquivo);

// Nome para exibir: sem extensao, sem tags "(USA)" / "[!]", "_" vira espaco.
void nome_limpo(const char *arquivo, char *saida);

// Acrescenta a `jogos` (que ja tem `n`) os jogos de `pasta`, descendo
// `profundidade` niveis. Devolve o novo total.
int escanear(const char *pasta, int profundidade, jogo_t *jogos, int n, int max);

// Arquivo sem a extensao (".p8.png" conta como uma so).
void sem_extensao(const char *arquivo, char *saida, size_t n);

// Imagem do cartao: <pasta da ROM>/Imgs/<nome do arquivo sem extensao>.png
void caminho_imagem(const char *rom, char *saida, size_t n);

bool existe(const char *caminho);

// Escolhas de capa, ao lado do estado do launcher: "<rom>\t<chave>" por linha,
// so o que difere de AUTO.
void carregar_capas(const char *arquivo, jogo_t *jogos, int n);
void salvar_capas(const char *arquivo, const jogo_t *jogos, int n);

// Pasta de saves do RetroArch (ORANGE_SAVES ou a do aparelho).
const char *pasta_saves(void);

// Prefixo dos saves e estados do jogo: "<arquivo sem extensao>." (com o ponto:
// "Tetris." nao casa com "Tetris DX.").
void prefixo_saves(const char *rom, char *saida, size_t n);

// Chama `cb` para cada save ou estado do jogo em <saves>/{saves,states}/<core>/.
// `tipo` e "saves" ou "states".
typedef void (*cada_save_fn)(const char *tipo, const char *core, const char *arquivo, const char *caminho,
                             void *dados);
void listar_saves(const char *rom, cada_save_fn cb, void *dados);

void apagar_saves(const char *rom);

// Escreve `s` como string JSON (com aspas) em `out`, de tamanho `n`.
void json_string(char *out, size_t n, const char *s);

// Lista de recentes do Onion: um JSON por linha, o mais recente primeiro.
void registrar_recente(const char *arquivo, const char *nome, const char *rom, const char *launch);
void remover_recente(const char *arquivo, const char *rom);

// Apaga a ROM, a imagem da Imgs, a entrada nos recentes e, se pedido, os saves.
// A escolha de capa sai junto quando quem chama regrava as capas sem o jogo.
void apagar_arquivos_do_jogo(const char *rom, bool com_saves, const char *arq_recentes);

#endif
