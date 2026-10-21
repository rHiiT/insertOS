// Atualizacao pelo console, parte da rede: buscar a release do canal, baixar o
// zip e conferir o sha256. Sem tela e sem SDL: a tela (Ajustes > Atualizacao)
// chama ota_atualizar a cada quadro e desenha a etapa. Fluxo e textos:
// docs/ux/atualizacao-no-console.md.
//
// O curl roda num processo filho (como em sgdb.c), com o pacote de CAs do
// cartao. O zip vai para <pasta>/pacote.zip.parcial e so vira pacote.zip
// depois de conferido (tamanho e sha256); pacote.info diz de qual release e o
// parcial, para retomar o mesmo download e descartar o de outra versao.
#ifndef INSERT_ATUALIZACAO_REDE_H
#define INSERT_ATUALIZACAO_REDE_H

#include <stdbool.h>

#include "atualizacao_versoes.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *api;   // https://api.github.com/repos/<dono>/<repo> (sem a barra final)
    const char *pasta; // area de preparo no cartao, criada se faltar
    const char *curl;  // programa; NULL ou inexistente = "curl" do PATH
    const char *ca;    // pacote de CAs para o --cacert; NULL = o do curl
    // Chamado durante busca e download (a cada ota_atualizar): o vigia do
    // Wi-Fi nao desliga a rede no meio (wifi_marcar_uso no launcher).
    void (*usar_rede)(void);
} OtaConfig;

// Caminhos do aparelho. INSERT_OTA_API troca a API (servidor falso nos testes).
#define OTA_API_PADRAO "https://api.github.com/repos/rHiiT/insertOS"
#define OTA_PASTA_PADRAO "/mnt/SDCARD/.insertOS-atualizacao"

typedef enum {
    OTA_OCIOSO,
    OTA_BUSCANDO,
    OTA_EM_DIA,
    OTA_DISPONIVEL, // ota_release() preenchida
    OTA_BAIXANDO,   // ota_baixados() / ota_release()->tamanho
    OTA_CONFERINDO, // ota_conferidos() / ota_release()->tamanho
    OTA_BAIXADO,    // ota_pacote() conferido, pronto para a instalacao (parte 3)
    OTA_FALHOU      // ota_falha() diz o motivo
} OtaEtapa;

typedef enum {
    OTA_FALHA_NENHUMA,
    OTA_FALHA_SEM_INTERNET, // nao resolveu o nome, nao conectou ou esgotou o tempo
    OTA_FALHA_SEM_CURL,
    OTA_FALHA_LIMITE,   // API recusou por excesso de consultas (403/429)
    OTA_FALHA_RESPOSTA, // HTTP inesperado ou lista ilegivel
    OTA_FALHA_SEM_ESPACO,
    OTA_FALHA_REDE,     // o download caiu e nao voltou depois das retomadas
    OTA_FALHA_DEFEITO,  // tamanho ou sha256 nao conferem: pacote apagado
    OTA_FALHA_CARTAO,   // nao deu para criar ou escrever na pasta de preparo
    OTA_FALHA_CANCELADO // B
} OtaFalha;

void ota_configurar(const OtaConfig *cfg);

// Comeca a busca (OTA_BUSCANDO). false se ja ha algo em andamento.
bool ota_buscar(Canal canal, const char *instalada);

// Espaco para baixar e preparar: o zip, o extraido e folga (4x o zip, menos
// o que ja foi baixado). livre_bytes < 0 = consulta o cartao.
bool ota_espaco_suficiente(long long livre_bytes);

// Baixa a release achada (depois de OTA_DISPONIVEL). Retoma o parcial da
// mesma release; um pacote ja baixado e so conferido de novo.
bool ota_baixar(void);

// Para o que estiver em andamento (OTA_FALHOU com OTA_FALHA_CANCELADO). O
// parcial fica para retomar; ota_descartar apaga a pasta de preparo.
void ota_cancelar(void);
void ota_descartar(void);

OtaEtapa ota_atualizar(void); // avanca: le o curl, confere um pedaco do hash
OtaEtapa ota_etapa(void);
OtaFalha ota_falha(void);
const Release *ota_release(void);
long long ota_baixados(void);
long long ota_conferidos(void);
const char *ota_pacote(void); // <pasta>/pacote.zip

#ifdef __cplusplus
}
#endif

#endif
