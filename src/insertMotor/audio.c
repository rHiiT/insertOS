// Audio: callbacks do core, ajuste da taxa a tela, DRC, reamostragem,
// ritmo e medicao. Copiado do RetroArch 1.22.2 (submodulo
// third-party/RetroArch-patch f9e959f, RetroArch 69a4f0e), sem gravacao,
// rewind, mixer, DSP, camera lenta e fast-forward:
//   - audio/audio_driver.c, audio_driver_sample (linha 857) e
//     audio_driver_sample_batch (900): amostras soltas juntam 512 antes de
//     despejar; lotes vao em pedacos de ate 1024 quadros;
//   - audio/audio_driver.c, audio_driver_flush (448), bloco "Readjust the
//     audio input rate" (512): o DRC;
//   - audio/audio_driver.c, audio_driver_init_internal (644, linha 783):
//     razao = taxa de saida / taxa de entrada;
//   - retroarch.c, audio_driver_monitor_adjust_system_rates (1308), chamado
//     por driver_adjust_system_rates (1374): a taxa de entrada corrigida.
//
// Ritmo: o RetroArch no Miyoo (audio_sync = true, video_vsync = false) e
// segurado pela escrita bloqueante do OSS, que so volta com o buffer cheio.
// Aqui o despejo espera o dispositivo consumir ate a METADE do buffer e so
// entao le a ocupacao para o DRC e escreve: o laco anda no ritmo do consumo
// do audio, a ocupacao fica perto da metade (o ponto neutro do DRC) e o DRC
// so corrige desvios (core lento, sono impreciso), sem empurrar o jogo para
// mais rapido. Com o buffer sempre cheio, como no RetroArch, o DRC ficaria
// preso perto de -0,5% e o jogo andaria ~0,4% acima do alvo.
//
// Pausa (SIGSTOP da tela de atalhos e do modo de espera do keymon): ao voltar
// (SIGCONT, ou mais de 250 ms sem despejo) o buffer esvaziou; em vez de deixar
// o core correr para encher de novo, completa com silencio ate a metade.
// Nunca acelera o jogo para recuperar atraso.

#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio.h"
#include "reamostragem.h"
#include "saida.h"

// Valores do retroarch.cfg do insertOS
#define TAXA_SAIDA 48000 // audio_out_rate
#define LATENCIA_MS 64   // audio_latency
#define DELTA_DRC 0.005  // audio_rate_control_delta
#define TELA_HZ 60.0f    // video_refresh_rate
#define DESVIO_MAX 0.05f // audio_max_timing_skew

// audio_driver.c, linhas 72-77
#define LOTE_AMOSTRAS 512 // AUDIO_CHUNK_SIZE_BLOCKING: amostras soltas (256 quadros)
#define LOTE_QUADROS 1024 // AUDIO_CHUNK_SIZE_NONBLOCKING >> 1: quadros por despejo
#define RAZAO_MAX 16      // AUDIO_MAX_RATIO

#define PAUSA_US 250000 // sem despejo por mais que isso: o processo ficou parado

void (*saida_gravador)(const void *dados, size_t bytes);

typedef struct {
    long long t0;
    unsigned long long entrada, saida; // quadros do core e quadros escritos
    unsigned long despejos;
    double ajuste_soma, ajuste_min, ajuste_max; // fator do DRC (1 + delta * direcao)
    double ocup_soma, ocup_min, ocup_max;       // ocupacao (0..1) lida pelo DRC
    unsigned long vazio;                        // buffer vazio na hora de escrever
    unsigned long long perdidos;                // bytes que o dispositivo nao aceitou
    unsigned long realinhados;
    long long espera_us;
    saida_consumo_t c0; // consumo no inicio da medida
} medida_t;

static struct {
    bool ativo;
    const saida_t *saida;
    const reamostrador_t *re;
    void *re_estado;
    unsigned taxa_saida, latencia_ms;
    double taxa_core, fps, taxa_entrada;
    double razao_orig, razao;
    int16_t lote[LOTE_AMOSTRAS];
    size_t lote_n;
    int16_t saida_buf[LOTE_QUADROS * RAZAO_MAX * 2];
    size_t lote_max;     // quadros do core por despejo (ver audio_iniciar)
    double alvo_extra;   // bytes acima da metade onde a espera termina (ver despejar)
    long long ultimo_us; // fim do ultimo despejo
    long long espera_us;
    bool teve_som;
    unsigned long long quadros_core;
    FILE *wav;
    unsigned long long wav_bytes;
    medida_t janela, geral;
} a;

static volatile sig_atomic_t retomou;

static long long agora_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void ao_continuar(int sinal)
{
    (void)sinal;
    retomou = 1;
}

// ------------------------------------------------------------------ WAV

static void wav_u32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v & 0xff);
    p[1] = (unsigned char)((v >> 8) & 0xff);
    p[2] = (unsigned char)((v >> 16) & 0xff);
    p[3] = (unsigned char)((v >> 24) & 0xff);
}

// Cabecalho PCM s16 estereo de 44 bytes; os tamanhos entram ao fechar.
static void wav_cabecalho(FILE *f, unsigned taxa, unsigned long long dados)
{
    unsigned char h[44];
    unsigned d = dados > 0xffffffd3ull ? 0xffffffd3u : (unsigned)dados;
    memcpy(h, "RIFF", 4);
    wav_u32(h + 4, 36 + d);
    memcpy(h + 8, "WAVEfmt ", 8);
    wav_u32(h + 16, 16);
    h[20] = 1; // PCM
    h[21] = 0;
    h[22] = 2; // canais
    h[23] = 0;
    wav_u32(h + 24, taxa);
    wav_u32(h + 28, taxa * 4);
    h[32] = 4; // bytes por quadro
    h[33] = 0;
    h[34] = 16; // bits
    h[35] = 0;
    memcpy(h + 36, "data", 4);
    wav_u32(h + 40, d);
    fwrite(h, 1, sizeof(h), f);
}

static void wav_gravar(const void *dados, size_t bytes)
{
    if (a.wav && fwrite(dados, 1, bytes, a.wav) == bytes)
        a.wav_bytes += bytes;
}

// ------------------------------------------------------------ taxa e DRC

// retroarch.c, audio_driver_monitor_adjust_system_rates (linha 1308), com
// os valores do insertOS: video_refresh_rate = 60, video_swap_interval = 1,
// video_black_frame_insertion = 0 e video_shader_subframes = 1 (a divisao
// do original por esses tres da 1), vrr_runloop_enable = false. Se o core
// estiver a ate 5% de 60 q/s, a taxa de entrada muda para o jogo andar a
// 60 q/s: 32768 Hz a 59,7275 q/s viram 32917 Hz. As contas em float sao as
// do original.
static float taxa_ajustada(double input_sample_rate, double input_fps)
{
    float inp_sample_rate = input_sample_rate;
    float target_video_sync_rate = TELA_HZ;
    float timing_skew = fabs(1.0f - input_fps / target_video_sync_rate);
    if (timing_skew <= DESVIO_MAX)
        return (inp_sample_rate * target_video_sync_rate / input_fps);
    return inp_sample_rate;
}

static void medida_zerar(medida_t *m)
{
    memset(m, 0, sizeof(*m));
    m->t0 = agora_us();
    m->ajuste_min = m->ocup_min = 1e9;
    m->ajuste_max = m->ocup_max = -1e9;
    if (a.ativo)
        a.saida->consumo(&m->c0);
}

// Completa o buffer com silencio ate a metade (abertura e volta de pausa).
static size_t completar_meio(void)
{
    size_t cap = a.saida->tamanho(), liv = a.saida->livre();
    size_t ocupado = liv < cap ? cap - liv : 0;
    if (ocupado >= cap / 2)
        return 0;
    size_t falta = (cap / 2 - ocupado) & ~(size_t)3, feito = 0;
    static const int16_t zeros[1024];
    while (feito < falta) {
        size_t n = falta - feito < sizeof(zeros) ? falta - feito : sizeof(zeros);
        if (!a.saida->grava_no_consumo)
            wav_gravar(zeros, n);
        if (a.saida->escrever(zeros, n) < n)
            break;
        feito += n;
    }
    return feito;
}

// `parado_us` < 0: voltou de um SIGSTOP (o tempo parado nao e conhecido).
static void realinhar(long long parado_us)
{
    size_t bytes = completar_meio();
    a.janela.realinhados++;
    a.geral.realinhados++;
    char motivo[64];
    if (parado_us < 0)
        snprintf(motivo, sizeof(motivo), "voltou de uma pausa (SIGCONT)");
    else
        snprintf(motivo, sizeof(motivo), "%.0f ms sem audio", parado_us / 1000.0);
    fprintf(stderr, "[audio] %s: %.1f ms de silencio para o buffer voltar a metade\n", motivo,
            bytes / 4 * 1000.0 / a.taxa_saida);
}

static void despejar(const int16_t *dados, size_t quadros)
{
    long long t = agora_us();
    if (retomou || (a.ultimo_us && t - a.ultimo_us > PAUSA_US)) {
        realinhar(retomou ? -1 : t - a.ultimo_us);
        retomou = 0;
    }

    // Ritmo: espera o dispositivo consumir ate perto da metade do buffer.
    // Ele consome em degraus (callback do SDL, fragmento do OSS) e o sono
    // pode passar do ponto, entao a ocupacao lida logo depois fica um pouco
    // abaixo do ponto de espera. A folga `alvo_extra` comeca em meio bloco e
    // se ajusta devagar ate a media lida ficar na metade: o DRC fica neutro
    // e o jogo anda na taxa de entrada, sem desvio fixo.
    size_t cap = a.saida->tamanho();
    double meio = cap / 2.0, folga_min = -(double)cap / 8, folga_max = (double)cap / 4;
    if (a.alvo_extra < folga_min)
        a.alvo_extra = folga_min;
    if (a.alvo_extra > folga_max)
        a.alvo_extra = folga_max;
    a.saida->esperar((size_t)(meio + a.alvo_extra));
    long long espera = agora_us() - t;

    // audio_driver_flush, "Readjust the audio input rate" (linha 512)
    int avail = (int)a.saida->livre();
    int half_size = (int)(cap / 2);
    int delta_mid = avail - half_size;
    double direction = (double)delta_mid / half_size;
    double adjust = 1.0 + DELTA_DRC * direction;
    a.razao = a.razao_orig * adjust;
    a.alvo_extra += 0.02 * delta_mid;

    size_t n = a.re->processar(a.re_estado, dados, quadros, a.saida_buf, a.razao);
    if (!a.saida->grava_no_consumo)
        wav_gravar(a.saida_buf, n * 4);
    size_t aceito = a.saida->escrever(a.saida_buf, n * 4);

    double ocup = cap ? 1.0 - (double)avail / cap : 0;
    medida_t *ms[2] = {&a.janela, &a.geral};
    for (int i = 0; i < 2; i++) {
        medida_t *m = ms[i];
        m->entrada += quadros;
        m->saida += aceito / 4;
        m->despejos++;
        m->ajuste_soma += adjust;
        if (adjust < m->ajuste_min)
            m->ajuste_min = adjust;
        if (adjust > m->ajuste_max)
            m->ajuste_max = adjust;
        m->ocup_soma += ocup;
        if (ocup < m->ocup_min)
            m->ocup_min = ocup;
        if (ocup > m->ocup_max)
            m->ocup_max = ocup;
        if (avail >= (int)cap)
            m->vazio++;
        m->perdidos += n * 4 - aceito;
        m->espera_us += espera;
    }
    a.espera_us += espera;
    a.ultimo_us = agora_us();
}

// ---------------------------------------------------------------- API

bool audio_iniciar(double taxa_core, double fps)
{
    memset(&a, 0, sizeof(a));
    if (taxa_core <= 0 || fps <= 0) {
        fprintf(stderr, "[audio] o core nao informou a taxa de audio: sem som\n");
        return false;
    }
#ifdef MOTOR_MIYOO
    a.saida = &saida_oss;
#else
    a.saida = &saida_sdl;
#endif
    a.re = &reamostrador_nearest;
    const char *lat = getenv("INSERT_AUDIO_LATENCIA");
    a.latencia_ms = lat && atoi(lat) >= 16 && atoi(lat) <= 500 ? (unsigned)atoi(lat) : LATENCIA_MS;
    if (!a.saida->abrir(TAXA_SAIDA, a.latencia_ms, &a.taxa_saida))
        return false;
    a.taxa_core = taxa_core;
    a.fps = fps;
    a.taxa_entrada = taxa_ajustada(taxa_core, fps);
    a.razao_orig = a.razao = (double)a.taxa_saida / a.taxa_entrada;
    if (a.razao_orig * (1 + DELTA_DRC) >= RAZAO_MAX) {
        fprintf(stderr, "[audio] taxa do core baixa demais (%.0f Hz): sem som\n", taxa_core);
        a.saida->fechar();
        return false;
    }
    a.re_estado = a.re->criar(a.razao_orig);
    if (!a.re_estado) {
        a.saida->fechar();
        return false;
    }
    a.ativo = true;
    // Ate 1024 quadros por despejo, como o RetroArch, mas sem passar de 1/4
    // do buffer na saida: um core que manda o som de dois quadros de uma vez
    // (735 quadros, 33 ms) chega a metade do buffer a 48 kHz; em pedacos,
    // cada um espera a sua vez e a ocupacao nao encosta no topo.
    a.lote_max = (size_t)(a.saida->tamanho() / 4 / 4 / (a.razao_orig * (1 + DELTA_DRC)));
    if (a.lote_max > LOTE_QUADROS)
        a.lote_max = LOTE_QUADROS;
    if (a.lote_max < 64)
        a.lote_max = 64;
    a.alvo_extra = a.saida->bloco() / 2.0;

    const char *wav = getenv("INSERT_AUDIO_WAV");
    if (wav && *wav) {
        if ((a.wav = fopen(wav, "wb")))
            wav_cabecalho(a.wav, a.taxa_saida, 0);
        else
            fprintf(stderr, "[audio] nao abriu %s: %s\n", wav, strerror(errno));
    }
    if (a.wav)
        saida_gravador = wav_gravar;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = ao_continuar;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGCONT, &sa, NULL);

    completar_meio(); // comeca na metade: sem o core correr para encher
    medida_zerar(&a.janela);
    medida_zerar(&a.geral);
    fprintf(stderr,
            "[audio] core %.0f Hz a %.4f q/s -> entrada %.2f Hz (jogo a %.4f q/s) -> saida %u Hz pelo %s, %s, DRC "
            "delta %.3f, buffer %u ms%s%s\n",
            taxa_core, fps, a.taxa_entrada, fps * a.taxa_entrada / taxa_core, a.taxa_saida, a.saida->nome,
            a.re->nome, DELTA_DRC, a.latencia_ms, a.wav ? ", gravando " : "", a.wav ? wav : "");
    return true;
}

void audio_ajustar(double taxa_core, double fps)
{
    if (!a.ativo || taxa_core <= 0 || fps <= 0)
        return;
    a.taxa_core = taxa_core;
    a.fps = fps;
    a.taxa_entrada = taxa_ajustada(taxa_core, fps);
    a.razao_orig = (double)a.taxa_saida / a.taxa_entrada;
    fprintf(stderr, "[audio] o core mudou para %.0f Hz a %.4f q/s: entrada %.2f Hz\n", taxa_core, fps,
            a.taxa_entrada);
}

void audio_amostra(int16_t esq, int16_t dir)
{
    a.quadros_core++;
    a.teve_som = true;
    if (!a.ativo)
        return;
    a.lote[a.lote_n++] = esq;
    a.lote[a.lote_n++] = dir;
    if (a.lote_n < LOTE_AMOSTRAS)
        return;
    despejar(a.lote, a.lote_n / 2);
    a.lote_n = 0;
}

size_t audio_lote(const int16_t *dados, size_t quadros)
{
    a.quadros_core += quadros;
    if (quadros)
        a.teve_som = true;
    if (!a.ativo)
        return quadros;
    for (size_t feito = 0; feito < quadros;) {
        size_t n = quadros - feito > a.lote_max ? a.lote_max : quadros - feito;
        despejar(dados + feito * 2, n);
        feito += n;
    }
    return quadros;
}

bool audio_ativo(void)
{
    return a.ativo;
}

bool audio_teve_som(void)
{
    bool r = a.teve_som;
    a.teve_som = false;
    return r;
}

long long audio_espera_us(void)
{
    long long r = a.espera_us;
    a.espera_us = 0;
    return r;
}

unsigned long long audio_quadros_core(void)
{
    return a.quadros_core;
}

static void relatar(medida_t *m, const char *rotulo)
{
    double seg = (agora_us() - m->t0) / 1e6;
    if (!m->despejos || seg <= 0)
        return;
    saida_consumo_t c;
    a.saida->consumo(&c);
    char consumo[256] = "";
    if (c.medido) {
        unsigned long n = c.amostras - m->c0.amostras;
        double soma = c.ocupacao_soma - m->c0.ocupacao_soma;
        // min/max do consumo sao do jogo todo (o driver nao zera por janela)
        snprintf(consumo, sizeof(consumo), "; no consumo media %.1f%% (min %.1f%%, max %.1f%%), subruns %lu",
                 n ? 100 * soma / n : 0, 100 * c.ocupacao_min, 100 * c.ocupacao_max, c.subruns - m->c0.subruns);
    }
    fprintf(stderr,
            "[audio]%s %.1f s: entrada %.1f Hz (alvo %.1f), saida %.1f Hz escritos e %.1f Hz tocados; DRC %+.3f%% "
            "(min %+.3f%%, max %+.3f%%); ocupacao na escrita media %.1f%% (min %.1f%%, max %.1f%%)%s; buffer vazio "
            "%lu, perdidos %llu bytes, realinhamentos %lu\n",
            rotulo, seg, m->entrada / seg, a.taxa_entrada, m->saida / seg, (c.quadros - m->c0.quadros) / seg,
            100 * (m->ajuste_soma / m->despejos - 1), 100 * (m->ajuste_min - 1), 100 * (m->ajuste_max - 1),
            100 * m->ocup_soma / m->despejos, 100 * m->ocup_min, 100 * m->ocup_max, consumo, m->vazio, m->perdidos,
            m->realinhados);
}

void audio_relatar(bool final)
{
    if (!a.ativo)
        return;
    if (final) {
        relatar(&a.geral, " final:");
        return;
    }
    relatar(&a.janela, "");
    medida_zerar(&a.janela);
}

void audio_encerrar(void)
{
    if (!a.ativo)
        return;
    a.saida->fechar(); // depois disso a callback nao grava mais
    saida_gravador = NULL;
    if (a.wav) {
        if (fseek(a.wav, 0, SEEK_SET) == 0)
            wav_cabecalho(a.wav, a.taxa_saida, a.wav_bytes);
        fclose(a.wav);
        fprintf(stderr, "[audio] WAV: %.2f s gravados\n", a.wav_bytes / 4.0 / a.taxa_saida);
    }
    a.re->liberar(a.re_estado);
    a.ativo = false;
}
