// Sons da interface (docs/ux/sons.md): tiques e sinos curtos ao navegar, confirmar, voltar,
// trocar de sistema, inserir e ejetar o cartucho. Os WAVs (48 kHz, estereo, 16 bits) saem de
// tools/sons/gerar_sons.py e ficam em <res>/sons. No aparelho tocam pelo /dev/dsp do
// audioserver (o mesmo caminho do motor, com o libpadsp no LD_PRELOAD): o volume e o mudo
// do sistema valem. Se o dispositivo nao abrir, fica mudo e a navegacao segue igual.
#ifndef INSERT_SOM_H
#define INSERT_SOM_H

#include <stdbool.h>

typedef enum {
    SOM_MOVER,     // cursor: direcional, saltar de letra
    SOM_SISTEMA,   // L1/R1: troca de pilha de sistema
    SOM_CONFIRMAR, // A
    SOM_VOLTAR,    // B, fechar painel ou tela
    SOM_ABRIR,     // abrir painel ou tela (Ajustes, Opcoes, subtelas)
    SOM_LIGAR,     // alternar para ligado/ativo (Sons, Wi-Fi, tema claro, tela cheia)
    SOM_DESLIGAR,  // alternar para desligado
    SOM_AVISO,     // pede confirmacao antes de algo que nao volta (apagar, ocultar, jogar do inicio)
    SOM_APAGAR,    // o item foi apagado ou ocultado
    SOM_SUCESSO,   // terminou bem (capa aplicada, rede conectada)
    SOM_ERRO,      // nao deu ou nao pode (sem internet, senha errada, nada para abrir)
    SOM_INSERIR,   // o cartucho entra no console
    SOM_EJETAR,    // o cartucho sai (volta de um jogo)
    SOM_LIMITE,    // o direcional bateu no fim da lista
    SOM_BOOT,      // o aparelho ligou
    SOM_ADEUS,     // o aparelho vai desligar
    SOM_SUSPENDER, // a tela vai apagar (suspensao)
    SOM_ACORDAR,   // voltou da suspensao
    SOM_NUM
} som_t;

// Um som por quadro. Quem trata a tecla, a tela e o resultado pede o seu com a prioridade do que
// o motivou; no fim do quadro toca o de maior prioridade (empate: o ultimo pedido). Assim apertar
// A e abrir uma tela toca "abrir" uma vez so, e a capa aplicada toca "sucesso" e nao o "voltar"
// da tela que fecha.
typedef enum {
    SOM_PRIO_TECLA = 1,     // o que o botao faz sozinho: mover, confirmar, voltar, trocar sistema
    SOM_PRIO_TELA = 2,      // uma tela abriu ou fechou
    SOM_PRIO_RESULTADO = 3, // o que a acao resultou: ligar/desligar, aviso, apagar, sucesso, erro
} som_prio_t;
void som_marcar(som_t som, som_prio_t prio);
void som_resolver(void); // chamar uma vez por quadro, depois de desenhar

// Carrega os WAVs de `res`/sons e liga o som (`ligado`). Nao abre o dispositivo: isso
// acontece no primeiro som, numa thread, para nunca segurar o primeiro quadro nem a tecla.
void som_iniciar(const char *res, bool ligado);

// Ajustes > Sons. Desligado, som_tocar nao faz nada e o dispositivo e fechado.
void som_ligar(bool ligado);
bool som_ligado(void);

// Toca na hora, sem passar pela prioridade (inserir/ejetar, que vem das animacoes). Nao bloqueia.
// Varios sons ao mesmo tempo se misturam (ate 4).
void som_tocar(som_t som);

// Encerra a thread de saida (sem esperar o dispositivo).
void som_fechar(void);

// Para o modo `insertLauncher --som <nome>` (boot, desligar e suspender, que nao tem o launcher aberto):
bool som_nome(const char *nome, som_t *som); // "boot" -> SOM_BOOT
unsigned som_duracao_ms(som_t som);          // 0 se o arquivo nao foi lido
bool som_abriu(void);                        // o dispositivo ja abriu (o som esta tocando)
void som_tentar_logo(void);                  // se o dispositivo nao abrir, tenta de novo a cada 150 ms, nao a cada 2 s

#endif // INSERT_SOM_H
