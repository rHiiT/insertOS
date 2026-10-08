// Saida de audio no PC: SDL 1.2 com um buffer em anel do tamanho da
// latencia (64 ms a 48 kHz = 12288 bytes, o mesmo dos 12 fragmentos de
// 1 KiB que o OSS do Onion pede no aparelho). A callback do SDL tira do anel;
// faltando dados, completa com silencio e conta um subrun.
#ifndef MOTOR_MIYOO

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL/SDL.h>

#include "saida.h"

#define ESPERA_MAX_MS 250 // sem consumo por mais que isso: o dispositivo travou

static struct {
    Uint8 *anel;
    size_t cap, ini, ocupado, bloco; // bytes
    SDL_mutex *trava;
    SDL_cond *consumiu;
    bool tocando;  // ja recebeu dados: so entao a falta conta como subrun
    unsigned taxa; // quadros por segundo
    saida_consumo_t c;
} s;

static void callback(void *u, Uint8 *saida, int bytes)
{
    (void)u;
    size_t n = (size_t)bytes, dado;
    SDL_mutexP(s.trava);
    if (s.tocando) { // antes do primeiro dado, o anel vazio nao conta
        double ocup = (double)s.ocupado / s.cap;
        s.c.amostras++;
        s.c.ocupacao_soma += ocup;
        if (ocup < s.c.ocupacao_min)
            s.c.ocupacao_min = ocup;
        if (ocup > s.c.ocupacao_max)
            s.c.ocupacao_max = ocup;
    }
    dado = n < s.ocupado ? n : s.ocupado;
    for (size_t feito = 0; feito < dado;) {
        size_t pedaco = s.cap - s.ini;
        if (pedaco > dado - feito)
            pedaco = dado - feito;
        memcpy(saida + feito, s.anel + s.ini, pedaco);
        s.ini = (s.ini + pedaco) % s.cap;
        feito += pedaco;
    }
    s.ocupado -= dado;
    if (dado < n) {
        memset(saida + dado, 0, n - dado);
        if (s.tocando)
            s.c.subruns++;
    }
    s.c.quadros += n / 4;
    SDL_CondSignal(s.consumiu);
    SDL_mutexV(s.trava);
    if (saida_gravador)
        saida_gravador(saida, n);
}

static bool abrir(unsigned taxa, unsigned latencia_ms, unsigned *taxa_real)
{
    memset(&s, 0, sizeof(s));
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "[audio] SDL_INIT_AUDIO: %s\n", SDL_GetError());
        return false;
    }
    SDL_AudioSpec pedido, obtido;
    memset(&pedido, 0, sizeof(pedido));
    pedido.freq = (int)taxa;
    pedido.format = AUDIO_S16SYS;
    pedido.channels = 2;
    // 512 quadros por callback (10,7 ms a 48 kHz): bem menos que a metade
    // do anel. Potencia de 2, como o SDL 1.2 pede: com 480 o driver dummy do
    // SDL2 (por baixo do sdl12-compat) escreve alem do proprio buffer (ASan).
    // O dummy dorme 10 ms inteiros por callback e consome ~6% rapido; para
    // medir o ritmo no PC, use um dispositivo de verdade (docs/motor).
    pedido.samples = 512;
    pedido.callback = callback;
    if (SDL_OpenAudio(&pedido, &obtido) < 0) {
        fprintf(stderr, "[audio] SDL_OpenAudio: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    if (obtido.format != AUDIO_S16SYS || obtido.channels != 2) {
        fprintf(stderr, "[audio] SDL abriu num formato diferente de s16 estereo\n");
        SDL_CloseAudio();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    s.taxa = (unsigned)obtido.freq;
    s.cap = ((size_t)latencia_ms * s.taxa / 1000) * 4;
    s.bloco = (size_t)obtido.samples * 4;
    s.anel = calloc(1, s.cap);
    s.trava = SDL_CreateMutex();
    s.consumiu = SDL_CreateCond();
    s.c.medido = true;
    s.c.ocupacao_min = 1;
    char nome[64];
    fprintf(stderr, "[audio] SDL (%s): %u Hz, %u quadros por callback, anel de %zu bytes (%u ms)\n",
            SDL_AudioDriverName(nome, sizeof(nome)) ? nome : "?", s.taxa, (unsigned)obtido.samples, s.cap,
            latencia_ms);
    *taxa_real = s.taxa;
    SDL_PauseAudio(0);
    return true;
}

static size_t escrever(const void *dados, size_t bytes)
{
    const Uint8 *p = dados;
    size_t feito = 0;
    SDL_mutexP(s.trava);
    while (feito < bytes) {
        size_t cabe = s.cap - s.ocupado;
        if (cabe == 0) {
            if (SDL_CondWaitTimeout(s.consumiu, s.trava, ESPERA_MAX_MS) == SDL_MUTEX_TIMEDOUT)
                break;
            continue;
        }
        if (cabe > bytes - feito)
            cabe = bytes - feito;
        size_t fim = (s.ini + s.ocupado) % s.cap;
        size_t pedaco = s.cap - fim < cabe ? s.cap - fim : cabe;
        memcpy(s.anel + fim, p + feito, pedaco);
        memcpy(s.anel, p + feito + pedaco, cabe - pedaco);
        s.ocupado += cabe;
        feito += cabe;
    }
    if (feito)
        s.tocando = true;
    SDL_mutexV(s.trava);
    return feito;
}

static size_t livre(void)
{
    SDL_mutexP(s.trava);
    size_t n = s.cap - s.ocupado;
    SDL_mutexV(s.trava);
    return n;
}

static size_t tamanho(void)
{
    return s.cap;
}

static size_t bloco(void)
{
    return s.bloco;
}

static void esperar(size_t ocupacao_max)
{
    SDL_mutexP(s.trava);
    while (s.ocupado > ocupacao_max)
        if (SDL_CondWaitTimeout(s.consumiu, s.trava, ESPERA_MAX_MS) == SDL_MUTEX_TIMEDOUT)
            break;
    SDL_mutexV(s.trava);
}

static void consumo(saida_consumo_t *c)
{
    SDL_mutexP(s.trava);
    *c = s.c;
    SDL_mutexV(s.trava);
}

static void fechar(void)
{
    SDL_CloseAudio(); // espera a callback terminar
    SDL_DestroyCond(s.consumiu);
    SDL_DestroyMutex(s.trava);
    free(s.anel);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    memset(&s, 0, sizeof(s));
}

const saida_t saida_sdl = {"sdl", abrir, escrever, livre, tamanho, bloco, esperar, consumo, true, fechar};

#endif // MOTOR_MIYOO
