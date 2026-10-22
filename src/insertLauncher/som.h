// Sons da interface (docs/ux/sons.md): tiques e sinos curtos ao navegar, confirmar, voltar,
// trocar de sistema, inserir e ejetar o cartucho. Os WAVs (48 kHz, estereo, 16 bits) saem de
// tools/sons/gerar_sons.py e ficam em <res>/sons. No aparelho tocam pelo /dev/dsp do
// audioserver (o mesmo caminho do motor, com o libpadsp no LD_PRELOAD): o volume e o mudo
// do sistema valem. Se o dispositivo nao abrir, fica mudo e a navegacao segue igual.
#ifndef INSERT_SOM_H
#define INSERT_SOM_H

#include <stdbool.h>

typedef enum {
    SOM_MOVER, // direcional: 3 variacoes de afinacao em rodizio, para o tique nao cansar
    SOM_CONFIRMAR,
    SOM_VOLTAR,
    SOM_SISTEMA, // L1/R1: troca de pilha
    SOM_INSERIR, // o cartucho entra no console
    SOM_EJETAR,
    SOM_NUM
} som_t;

// Carrega os WAVs de `res`/sons e liga o som (`ligado`). Nao abre o dispositivo: isso
// acontece no primeiro som, numa thread, para nunca segurar o primeiro quadro nem a tecla.
void som_iniciar(const char *res, bool ligado);

// Ajustes > Sons. Desligado, som_tocar nao faz nada e o dispositivo e fechado.
void som_ligar(bool ligado);
bool som_ligado(void);

// Nao bloqueia. Varios sons ao mesmo tempo se misturam (ate 4). No PC e sem efeito.
void som_tocar(som_t som);

// Encerra a thread de saida (sem esperar o dispositivo).
void som_fechar(void);

#endif // INSERT_SOM_H
