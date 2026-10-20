// Regras da biblioteca do insertOS, comuns ao launcher e ao insertServidor:
// sistemas e extensoes, nome limpo, capas, saves, recentes e apagar jogo.
// Sem SDL: o servidor nao desenha nada.
#ifndef INSERT_BIBLIOTECA_H
#define INSERT_BIBLIOTECA_H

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
// grava) e, sem nenhuma, o label vazio (CAPA_GERADA: a chave "gerada" segue
// gravada no cartao, mas o cartucho fica sem adesivo, no cinza do plastico).
typedef enum { CAPA_AUTO,
               CAPA_GERADA,
               CAPA_JOGO,
               CAPA_CARTAO,
               NUM_CAPAS } capa_t;

extern const char *CAPA_CHAVE[NUM_CAPAS];
extern const char *CAPA_ROTULO[NUM_CAPAS];

#define POSICAO_CENTRO 50

typedef struct {
    char caminho[MAX_CAMINHO];
    char nome[MAX_NOME]; // de exibicao: o escolhido pela pessoa ou o limpo do arquivo
    sistema_t sistema;
    capa_t capa;        // escolha de quem usa; AUTO por padrao
    int capa_x, capa_y; // onde a arte fica no label quando sobra imagem: 0 a 100, POSICAO_CENTRO por padrao
    bool nome_proprio;  // nome escolhido pela pessoa (Roms/.insertos/nomes)
    bool oculto;        // fora do carrossel, mas no cartao (Roms/.insertos/ocultos)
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

// Escolhas de capa, ao lado do estado do launcher: "<rom>\t<chave>" por linha
// e, se a arte foi movida, "<rom>\t<chave>\t<x>\t<y>"; so o que difere de AUTO
// e do centro.
void carregar_capas(const char *arquivo, jogo_t *jogos, int n);
void salvar_capas(const char *arquivo, const jogo_t *jogos, int n);

// Pasta de saves do RetroArch (INSERT_SAVES ou a do aparelho).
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

// Apaga a ROM, a imagem da Imgs, a entrada nos recentes, o nome escolhido, a
// marca de oculto e, se pedido, os saves (com o historico de versoes), a nota
// e o manual. A escolha de capa sai junto quando quem chama regrava as capas
// sem o jogo.
void apagar_arquivos_do_jogo(const char *rom, bool com_saves, const char *arq_recentes);

// --------------------------------------------------------------- metadados
//
// O que a pessoa diz sobre cada jogo fica no cartao, em <roms>/.insertos:
//   nomes                    "<id>\t<nome>" por linha: nome de exibicao escolhido
//   ocultos                  "<id>" por linha: jogos fora do carrossel
//   jogos/<id>/nota.txt      anotacao de texto (senhas, dicas)
//   jogos/<id>/manual/       fotos e PDF do manual
// <id> e o caminho relativo a pasta de ROMs ("GB/Tetris (World).gb"). Fica
// na pasta Roms, e nao em .tmp_update, para sobreviver a atualizacoes do
// sistema e ir junto quando os jogos mudam de cartao; o ponto inicial a deixa
// de fora da biblioteca. Mudar o nome nao mexe no arquivo: saves e capas
// continuam pelo nome do arquivo.

#define MAX_NOTA (16 << 10) // bytes de uma nota

// Pasta de ROMs de onde saem os ids (launcher e servidor definem ao iniciar).
void definir_raiz_roms(const char *roms);

// Id do jogo: caminho relativo a raiz ("GB/Tetris.gb"), ou o proprio caminho fora dela.
const char *id_do_rom(const char *rom);

// escanear() da raiz com os metadados (nome escolhido e oculto) aplicados.
int escanear_biblioteca(const char *roms, jogo_t *jogos, int max);
void carregar_metadados(jogo_t *jogos, int n);

// Nome de exibicao: vazio (ou igual ao do arquivo) volta ao nome do arquivo.
bool gravar_nome(const char *rom, const char *nome);
bool gravar_oculto(const char *rom, bool oculto);

// <roms>/.insertos/jogos/<id> e, dentro dela, nota.txt e manual/.
void pasta_do_jogo(const char *rom, char *saida, size_t n);
void caminho_nota(const char *rom, char *saida, size_t n);
void pasta_manual(const char *rom, char *saida, size_t n);
// Nota inteira em `saida` (ate n - 1 bytes); false se nao ha nota.
bool ler_nota(const char *rom, char *saida, size_t n);
// Texto vazio apaga a nota.
bool gravar_nota(const char *rom, const char *texto);

// mkdir -p
bool criar_pastas(const char *caminho);

// ------------------------------------------------------ historico de saves
//
// Alem da copia anterior (.bak), as ultimas versoes de cada .srm, com data:
// <saves>/saves/.historico/<core>/<arquivo .srm>/<AAAAMMDD-HHMMSS>.srm, a
// data da gravacao em UTC. Uma versao nova entra quando o save muda (envio
// pela pagina e, no runtime.sh, antes e depois de cada jogo) e nao repete o
// conteudo de uma versao guardada. Ficam HISTORICO_VERSOES por save e, no
// total, ate HISTORICO_LIMITE: passou disso, saem as mais antigas.

#define HISTORICO_VERSOES 5
#define HISTORICO_LIMITE (16 << 20)

// Guarda os .srm do jogo que mudaram. Devolve quantas versoes entraram.
int historico_registrar(const char *rom);

// Chama `cb` para cada versao guardada de cada .srm do jogo, em qualquer
// ordem. `save` e o nome do .srm ("Tetris.srm"); `versao`, o da versao.
typedef void (*cada_versao_fn)(const char *core, const char *save, const char *versao, const char *caminho,
                               void *dados);
void historico_listar(const char *rom, cada_versao_fn cb, void *dados);

// <saves>/saves/.historico/<core>/<save>
void pasta_historico(const char *core, const char *save, char *saida, size_t n);

bool arquivos_iguais(const char *a, const char *b);
// Copia por um temporario ao lado do destino (quem le nunca ve pela metade).
bool copiar_arquivo(const char *de, const char *para);

// O save do jogo mudou por fora (envio, versao, backup): com savestate_auto_load
// o estado automatico entraria por cima dele. O estado vira copia anterior
// (".bak", restaurar devolve os dois) e a miniatura dele sai.
void afastar_estado_auto(const char *rom, const char *core);

#endif
