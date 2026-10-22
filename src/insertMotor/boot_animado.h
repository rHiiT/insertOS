#ifndef INSERT_MOTOR_BOOT_ANIMADO_H
#define INSERT_MOTOR_BOOT_ANIMADO_H

#include <stdbool.h>

// O bootScreen "Boot" gira o cartucho em segundo plano, direto no framebuffer, e
// deixa o pid em /tmp/boot_animado.pid. No resumo ao ligar o runtime.sh o deixa
// girando para o motor: o init de video leva ~2,3 s no primeiro uso depois do
// boot e a ROM mais um pouco, e o cartucho cobre essa espera (o launcher faz o
// mesmo no primeiro quadro dele).

// Verdadeiro se o bootScreen ainda esta girando (o pid confere com o nome do processo).
bool boot_animado_ativo(void);

// Manda parar (SIGUSR1) e espera ate 300 ms ele sair. Devolve os ms esperados.
// Chamar antes de qualquer escrita na tela.
int boot_animado_parar(void);

#endif // INSERT_MOTOR_BOOT_ANIMADO_H
