// Saida de audio: o buffer do dispositivo, em s16 estereo intercalado.
// No PC, SDL 1.2 com um buffer em anel (saida_sdl.c); no aparelho, o OSS do
// Onion (saida_oss.c, com MOTOR_MIYOO). Uma saida aberta por vez.
//
// O ritmo do motor vem daqui (audio.c): `esperar` segura o laco ate o
// dispositivo consumir o buffer ate a ocupacao pedida, e `escrever` bloqueia
// se o buffer encher, como a escrita bloqueante do OSS no RetroArch.
#ifndef INSERT_MOTOR_SAIDA_H
#define INSERT_MOTOR_SAIDA_H

#include <stdbool.h>
#include <stddef.h>

// Medido no consumo. `quadros` sempre vale (no OSS, estimado pelo que foi
// escrito); subruns e ocupacao so quando o driver sabe (`medido`).
typedef struct {
    bool medido;
    unsigned long long quadros; // quadros (L+R) entregues ao dispositivo
    unsigned long subruns;      // vezes que o dispositivo pediu e o buffer nao tinha
    unsigned long amostras;     // leituras da ocupacao no consumo
    double ocupacao_soma;       // em fracao do buffer (0..1)
    double ocupacao_min, ocupacao_max;
} saida_consumo_t;

typedef struct {
    const char *nome;
    // Abre na taxa pedida (Hz) com buffer de `latencia_ms`. Devolve a taxa
    // obtida em *taxa_real. false: sem dispositivo (o motor segue sem som).
    bool (*abrir)(unsigned taxa, unsigned latencia_ms, unsigned *taxa_real);
    // Escreve tudo, bloqueando enquanto o buffer estiver cheio. Devolve os
    // bytes aceitos (menos que `bytes` so se o dispositivo travar).
    size_t (*escrever)(const void *dados, size_t bytes);
    size_t (*livre)(void);   // bytes livres no buffer agora
    size_t (*tamanho)(void); // capacidade do buffer em bytes
    // Quanto o dispositivo tira do buffer de uma vez (callback do SDL,
    // fragmento do OSS): a ocupacao lida cai em degraus desse tamanho.
    size_t (*bloco)(void);
    // Bloqueia ate a ocupacao cair a `ocupacao_max` bytes (ou o dispositivo
    // parar de consumir por muito tempo).
    void (*esperar)(size_t ocupacao_max);
    // Copia o que foi medido no consumo desde a abertura.
    void (*consumo)(saida_consumo_t *c);
    // true: chama saida_gravador com o que o dispositivo toca, inclusive o
    // silencio de um subrun; false: audio.c grava o que escreve.
    bool grava_no_consumo;
    void (*fechar)(void);
} saida_t;

// Gravacao do WAV (INSERT_AUDIO_WAV), definida em audio.c. NULL: sem gravacao.
extern void (*saida_gravador)(const void *dados, size_t bytes);

#ifdef MOTOR_MIYOO
extern const saida_t saida_oss;
#else
extern const saida_t saida_sdl;
#endif

#endif // INSERT_MOTOR_SAIDA_H
