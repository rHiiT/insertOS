// Reamostragem: a taxa do core (ex. 32768 Hz, ajustada para 32917) vira a
// do dispositivo (48000 Hz). A razao muda a cada lote (controle dinamico de
// taxa, audio.c). Interface pronta para outro metodo (ex. o sinc do
// libretro-common) entrar ao lado do nearest, que e o que o insertOS usa no
// RetroArch (audio_resampler = "nearest").
#ifndef INSERT_MOTOR_REAMOSTRAGEM_H
#define INSERT_MOTOR_REAMOSTRAGEM_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *nome;
    void *(*criar)(double razao);
    // `entrada`: `quadros` quadros s16 estereo. Escreve em `saida` (cabe
    // `quadros * razao` + 1 quadros) e devolve quantos quadros saiu.
    // razao = taxa de saida / taxa de entrada.
    size_t (*processar)(void *estado, const int16_t *entrada, size_t quadros, int16_t *saida, double razao);
    void (*liberar)(void *estado);
} reamostrador_t;

extern const reamostrador_t reamostrador_nearest;

#endif // INSERT_MOTOR_REAMOSTRAGEM_H
