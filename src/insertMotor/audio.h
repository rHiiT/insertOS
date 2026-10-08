// Audio do core ate o dispositivo, como o RetroArch do insertOS no Miyoo
// (static/configs/RetroArch/.retroarch/retroarch.cfg): saida a 48 kHz,
// buffer de 64 ms, reamostragem nearest, controle dinamico de taxa (DRC) com
// delta 0,005 e a taxa do core corrigida para o jogo andar no ritmo de uma
// tela de 60 Hz (GB/GBA a 60,00 q/s). O ritmo do laco vem do audio: as
// callbacks do core bloqueiam ate o dispositivo consumir o buffer ate a
// metade. Detalhes e numeros em docs/motor/levantamento.md (marco 2).
#ifndef INSERT_MOTOR_AUDIO_H
#define INSERT_MOTOR_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Abre o dispositivo para um core com `taxa_core` Hz a `fps` quadros por
// segundo. false: sem audio (sem dispositivo, taxa invalida); o motor volta
// ao ritmo por timing.fps.
bool audio_iniciar(double taxa_core, double fps);

// O core trocou o ritmo (SET_SYSTEM_AV_INFO): recalcula a taxa de entrada.
void audio_ajustar(double taxa_core, double fps);

// Callbacks retro_audio_sample_t e retro_audio_sample_batch_t.
void audio_amostra(int16_t esq, int16_t dir);
size_t audio_lote(const int16_t *dados, size_t quadros);

bool audio_ativo(void);
// true se o core mandou som desde a ultima chamada (o quadro foi
// cadenciado pelo audio). Zera ao ler.
bool audio_teve_som(void);
// Tempo bloqueado esperando o dispositivo desde a ultima chamada (us). Zera ao ler.
long long audio_espera_us(void);
// Quadros de audio (L+R) que o core entregou desde o inicio.
unsigned long long audio_quadros_core(void);

// Linha [audio] da janela de medicao (e zera a janela) ou, com `final`, do jogo todo.
void audio_relatar(bool final);

// Mostra o resumo final, fecha o WAV e o dispositivo.
void audio_encerrar(void);

#endif // INSERT_MOTOR_AUDIO_H
