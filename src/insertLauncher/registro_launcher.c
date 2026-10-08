// Registro de uso no launcher (registro_launcher.h).
#include "registro_launcher.h"

#include <stdio.h>
#include <string.h>

static const char *tela_atual; // sempre um texto fixo de quem chama
static long long tela_desde;

void reg_tela(const char *tela)
{
    // Chamada a cada quadro desenhado: o caso comum (mesma tela) e so comparar ponteiros
    if (tela == tela_atual || (tela_atual && strcmp(tela, tela_atual) == 0))
        return;
    long long agora = registro_inicio();
    if (tela_atual) // a primeira (biblioteca ao abrir) ja esta no launcher_aberto
        registro_resultado(REG_LAUNCHER, "tela_aberta", NULL, agora - tela_desde, "tela=%s anterior=%s", tela,
                           tela_atual);
    tela_atual = tela;
    tela_desde = agora;
}

void reg_imagem_falhou(const char *arquivo, const char *motivo)
{
    static char ultima[512];
    if (strcmp(arquivo, ultima) == 0)
        return;
    snprintf(ultima, sizeof(ultima), "%s", arquivo);
    registro_resultado(REG_LAUNCHER, "erro_imagem", "falha", REGISTRO_SEM_MS, "arquivo=%s motivo=%s", arquivo,
                       motivo && *motivo ? motivo : "desconhecido");
}
