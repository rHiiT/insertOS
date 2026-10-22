// Sons da interface (som.h). A mistura e a escrita no dispositivo ficam numa thread: o laco
// da interface so empilha o pedido.

// O libpadsp (audioserver) troca o open, mas nao o open64: sem isso o OSS nao passa pelo servidor
// (o motor tem o mesmo cuidado em saida_oss.c)
#ifdef _FILE_OFFSET_BITS
#undef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 32
#endif

#include "som.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL/SDL.h>

#include "registro_launcher.h"

#ifdef PLATFORM_MIYOOMINI
#include <fcntl.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <time.h>
#include <unistd.h>
#endif

#define TAXA 48000
#define VOZES 4
#define BLOCO 256                 // quadros por escrita (~5 ms)
#define SILENCIO_BLOCOS 4         // zeros depois do ultimo som: o driver nao repete o resto do buffer
#define OCIOSO_MS 5000            // sem som por este tempo, o dispositivo e fechado
#define TENTAR_DE_NOVO_MS 2000    // depois de falhar ao abrir, espera isto
#define INTERVALO_MOVER_MS 55     // o direcional segurado repete mais rapido que isso: nao vira metralhadora
#define ESPERA_ESCRITA_MAX_MS 400 // dispositivo sem consumir por isso: desiste da abertura

typedef struct {
    int16_t *quadros; // estereo intercalado
    size_t n;         // numero de quadros
} amostra_t;

static const char *ARQUIVOS[SOM_NUM] = {"mover", "sistema", "confirmar", "voltar", "abrir", "ligar", "desligar", "aviso", "apagar",
                                        "sucesso", "erro", "inserir", "ejetar", "limite", "boot", "adeus", "suspender", "acordar"};
static amostra_t amostras[SOM_NUM];
static bool ligado = true;
static bool carregado;

// Le um WAV PCM 16 bits estereo de 48 kHz (o que o gerador escreve). Qualquer outro formato e recusado.
static bool ler_wav(const char *caminho, amostra_t *a)
{
    FILE *f = fopen(caminho, "rb");
    if (!f)
        return false;
    uint8_t cab[12];
    bool ok = fread(cab, 1, 12, f) == 12 && memcmp(cab, "RIFF", 4) == 0 && memcmp(cab + 8, "WAVE", 4) == 0;
    bool fmt_ok = false;
    while (ok) {
        uint8_t ck[8];
        if (fread(ck, 1, 8, f) != 8) {
            ok = false;
            break;
        }
        uint32_t tam = (uint32_t)ck[4] | (uint32_t)ck[5] << 8 | (uint32_t)ck[6] << 16 | (uint32_t)ck[7] << 24;
        if (memcmp(ck, "fmt ", 4) == 0 && tam >= 16) {
            uint8_t fmt[16];
            if (fread(fmt, 1, 16, f) != 16) {
                ok = false;
                break;
            }
            uint16_t tipo = (uint16_t)(fmt[0] | fmt[1] << 8), canais = (uint16_t)(fmt[2] | fmt[3] << 8);
            uint32_t taxa = (uint32_t)fmt[4] | (uint32_t)fmt[5] << 8 | (uint32_t)fmt[6] << 16 | (uint32_t)fmt[7] << 24;
            uint16_t bits = (uint16_t)(fmt[14] | fmt[15] << 8);
            fmt_ok = tipo == 1 && canais == 2 && taxa == TAXA && bits == 16;
            if (tam > 16)
                fseek(f, (long)(tam - 16), SEEK_CUR);
        }
        else if (memcmp(ck, "data", 4) == 0) {
            if (!fmt_ok || tam == 0 || tam > 4u * 1024 * 1024) {
                ok = false;
                break;
            }
            a->quadros = malloc(tam);
            if (!a->quadros || fread(a->quadros, 1, tam, f) != tam) {
                free(a->quadros);
                a->quadros = NULL;
                ok = false;
                break;
            }
            a->n = tam / 4;
            fclose(f);
            return true;
        }
        else
            fseek(f, (long)tam + (long)(tam & 1), SEEK_CUR);
    }
    fclose(f);
    return false;
}

void som_iniciar(const char *res, bool liga)
{
    ligado = liga;
    if (carregado)
        return;
    carregado = true;
    int faltou = 0;
    for (int i = 0; i < SOM_NUM; i++) {
        char caminho[512];
        snprintf(caminho, sizeof(caminho), "%s/sons/%s.wav", res, ARQUIVOS[i]);
        if (!ler_wav(caminho, &amostras[i]))
            faltou++;
    }
    if (faltou)
        registro_evento(REG_LAUNCHER, "som_arquivos", "faltando=%d", faltou);
}

bool som_ligado(void)
{
    return ligado;
}

// ---------------------------------------------------------------- mixer (comum)

typedef struct {
    const amostra_t *a;
    size_t pos;
} voz_t;

static voz_t vozes[VOZES];

// Soma `n` quadros (no maximo BLOCO) de cada voz ativa em `saida` e avanca; devolve se havia algo.
// Quem chama segura a trava das vozes.
static bool misturar(int16_t *saida, size_t n)
{
    int32_t acc[BLOCO * 2];
    memset(acc, 0, sizeof(acc));
    bool algo = false;
    for (int i = 0; i < VOZES; i++) {
        voz_t *v = &vozes[i];
        if (!v->a)
            continue;
        algo = true;
        size_t resta = v->a->n - v->pos, q = resta < n ? resta : n;
        const int16_t *src = v->a->quadros + v->pos * 2;
        for (size_t k = 0; k < q * 2; k++)
            acc[k] += src[k];
        v->pos += q;
        if (v->pos >= v->a->n)
            v->a = NULL;
    }
    for (size_t k = 0; k < n * 2; k++)
        saida[k] = (int16_t)(acc[k] > 32767 ? 32767 : acc[k] < -32768 ? -32768
                                                                      : acc[k]);
    return algo;
}

// Lugar de uma voz nova: a livre, ou a que ja vai mais adiantada
static voz_t *voz_para_nova(void)
{
    int mais_velha = 0;
    for (int i = 0; i < VOZES; i++) {
        if (!vozes[i].a)
            return &vozes[i];
        if (vozes[i].pos > vozes[mais_velha].pos)
            mais_velha = i;
    }
    return &vozes[mais_velha];
}

bool som_nome(const char *nome, som_t *som)
{
    for (int i = 0; i < SOM_NUM; i++)
        if (strcmp(nome, ARQUIVOS[i]) == 0) {
            *som = (som_t)i;
            return true;
        }
    return false;
}

unsigned som_duracao_ms(som_t som)
{
    return som < SOM_NUM ? (unsigned)(amostras[som].n * 1000 / TAXA) : 0;
}

// Qual amostra toca para `som` (o mover respeita o intervalo do direcional segurado); -1: nenhuma
static int escolher_amostra(som_t som)
{
    if (!ligado || som >= SOM_NUM)
        return -1;
    if (som == SOM_MOVER) {
        static Uint32 ultimo;
        Uint32 agora = SDL_GetTicks();
        if (ultimo && agora - ultimo < INTERVALO_MOVER_MS)
            return -1;
        ultimo = agora;
    }
    return amostras[som].quadros ? (int)som : -1;
}

// Pedido do quadro (som_marcar): um so, o de maior prioridade
static som_t pedido_som;
static som_prio_t pedido_prio;

void som_marcar(som_t som, som_prio_t prio)
{
    if (prio >= pedido_prio) {
        pedido_som = som;
        pedido_prio = prio;
    }
}

void som_resolver(void)
{
    if (!pedido_prio)
        return;
    som_t som = pedido_som;
    pedido_prio = 0;
    som_tocar(som);
}

#ifndef PLATFORM_MIYOOMINI

// ------------------------------------------------------------------ PC (simulador)
//
// O mesmo mixer, tocado pelo audio do SDL (callback). Abre no primeiro som; se o PC nao tiver
// audio, fica mudo.

static bool pc_tentou, pc_aberto;

static void pc_callback(void *dados, Uint8 *fluxo, int bytes)
{
    (void)dados;
    int16_t *saida = (int16_t *)fluxo;
    size_t quadros = (size_t)bytes / 4;
    while (quadros > 0) {
        size_t n = quadros < BLOCO ? quadros : BLOCO;
        misturar(saida, n); // sem voz sai silencio
        saida += n * 2;
        quadros -= n;
    }
}

static void pc_abrir(void)
{
    pc_tentou = true;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        registro_evento(REG_LAUNCHER, "som_falhou", "erro=%d motivo=%s", 1, SDL_GetError());
        return;
    }
    SDL_AudioSpec quero;
    memset(&quero, 0, sizeof(quero));
    quero.freq = TAXA;
    quero.format = AUDIO_S16SYS;
    quero.channels = 2;
    quero.samples = 1024; // ~21 ms
    quero.callback = pc_callback;
    if (SDL_OpenAudio(&quero, NULL) != 0) {
        registro_evento(REG_LAUNCHER, "som_falhou", "erro=%d motivo=%s", 1, SDL_GetError());
        return;
    }
    pc_aberto = true;
    SDL_PauseAudio(0);
}

bool som_abriu(void)
{
    return pc_aberto;
}

void som_tentar_logo(void)
{
}

void som_ligar(bool liga)
{
    ligado = liga;
}

void som_tocar(som_t som)
{
    int idx = escolher_amostra(som);
    if (idx < 0)
        return;
    if (!pc_tentou)
        pc_abrir();
    if (!pc_aberto)
        return;
    SDL_LockAudio();
    voz_t *v = voz_para_nova();
    v->a = &amostras[idx];
    v->pos = 0;
    SDL_UnlockAudio();
}

void som_fechar(void)
{
    if (pc_aberto)
        SDL_CloseAudio();
    pc_aberto = false;
}

#else

// ------------------------------------------------------------------ aparelho

static pthread_t thread;
static pthread_mutex_t trava = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t acorda = PTHREAD_COND_INITIALIZER;
static bool thread_viva, sair;
static int fd = -1;

static bool ha_voz(void)
{
    for (int i = 0; i < VOZES; i++)
        if (vozes[i].a)
            return true;
    return false;
}

// Resultado da abertura, passado da thread para o laco (o registro roda so no laco)
static volatile int abertura_ms = -1;  // >= 0: abriu (ms)
static volatile int abertura_erro;     // != 0: errno da falha
static volatile bool abertura_avisada; // ja gravou o evento de erro uma vez
static volatile bool abriu_uma_vez;    // o dispositivo ja abriu
static volatile Uint32 retentar_ms = TENTAR_DE_NOVO_MS;

static Uint32 agora_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (Uint32)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void fechar_dispositivo(void)
{
    if (fd >= 0)
        close(fd);
    fd = -1;
}

static bool abrir_dispositivo(void)
{
    Uint32 t0 = agora_ms();
    // open (nao __open): com o libpadsp no LD_PRELOAD ele passa pelo audioserver
    fd = open("/dev/dsp", O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        abertura_erro = errno ? errno : -1;
        return false;
    }
    int frag = (8 << 16) | 10; // 8 fragmentos de 1 KiB: ~43 ms de buffer
    ioctl(fd, SNDCTL_DSP_SETFRAGMENT, &frag);
    int canais = 2, formato = AFMT_S16_LE, taxa = TAXA;
    if (ioctl(fd, SNDCTL_DSP_CHANNELS, &canais) < 0 || ioctl(fd, SNDCTL_DSP_SETFMT, &formato) < 0 ||
        ioctl(fd, SNDCTL_DSP_SPEED, &taxa) < 0) {
        abertura_erro = errno ? errno : -1;
        fechar_dispositivo();
        return false;
    }
    abertura_ms = (int)(agora_ms() - t0);
    abertura_erro = 0;
    abriu_uma_vez = true;
    return true;
}

// Escreve o bloco inteiro; o dispositivo e nao bloqueante para a thread nunca travar se ele nao consumir.
static bool escrever(const int16_t *dados, size_t bytes)
{
    const char *p = (const char *)dados;
    size_t feito = 0;
    Uint32 t0 = agora_ms();
    while (feito < bytes) {
        ssize_t n = write(fd, p + feito, bytes - feito);
        if (n > 0) {
            feito += (size_t)n;
            t0 = agora_ms();
        }
        else if (n < 0 && errno != EAGAIN && errno != EINTR)
            return false;
        else {
            if (agora_ms() - t0 > ESPERA_ESCRITA_MAX_MS)
                return false;
            struct timespec t = {0, 2 * 1000 * 1000};
            nanosleep(&t, NULL);
        }
    }
    return true;
}

static void *saida(void *arg)
{
    (void)arg;
    int16_t bloco[BLOCO * 2];
    Uint32 ultima_falha = 0, ultimo_som = 0;
    bool falhou = false;
    pthread_mutex_lock(&trava);
    while (!sair) {
        if (!ha_voz()) {
            if (fd >= 0) { // idle: escreve o silencio final e, passado o prazo, fecha
                struct timespec limite;
                clock_gettime(CLOCK_REALTIME, &limite);
                limite.tv_sec += OCIOSO_MS / 1000;
                if (pthread_cond_timedwait(&acorda, &trava, &limite) != 0 && !ha_voz() && agora_ms() - ultimo_som >= OCIOSO_MS)
                    fechar_dispositivo();
            }
            else
                pthread_cond_wait(&acorda, &trava);
            continue;
        }
        if (fd < 0) {
            if (falhou && agora_ms() - ultima_falha < retentar_ms) {
                memset(vozes, 0, sizeof(vozes)); // em silencio ate poder tentar de novo
                continue;
            }
            pthread_mutex_unlock(&trava);
            bool abriu = abrir_dispositivo();
            pthread_mutex_lock(&trava);
            if (!abriu) {
                falhou = true;
                ultima_falha = agora_ms();
                memset(vozes, 0, sizeof(vozes));
                continue;
            }
            falhou = false;
        }
        bool algo = misturar(bloco, BLOCO);
        ultimo_som = agora_ms();
        pthread_mutex_unlock(&trava);
        bool ok = algo && escrever(bloco, sizeof(bloco));
        if (ok && !ha_voz()) { // acabou: zeros para o driver nao repetir o fim do buffer
            memset(bloco, 0, sizeof(bloco));
            for (int i = 0; i < SILENCIO_BLOCOS && ok; i++)
                ok = escrever(bloco, sizeof(bloco));
        }
        pthread_mutex_lock(&trava);
        if (!ok) { // o dispositivo parou de consumir: fecha e tenta de novo depois
            fechar_dispositivo();
            falhou = true;
            ultima_falha = agora_ms();
            abertura_erro = EIO;
            memset(vozes, 0, sizeof(vozes));
        }
    }
    fechar_dispositivo();
    pthread_mutex_unlock(&trava);
    return NULL;
}

static void iniciar_thread(void)
{
    if (thread_viva)
        return;
    sair = false;
    if (pthread_create(&thread, NULL, saida, NULL) == 0) {
        thread_viva = true;
        pthread_detach(thread); // nunca esperamos por ela: o dispositivo pode nao responder
    }
}

bool som_abriu(void)
{
    return abriu_uma_vez;
}

void som_tentar_logo(void)
{
    retentar_ms = 150;
}

void som_ligar(bool liga)
{
    ligado = liga;
    if (!liga && thread_viva) { // desligou: solta as vozes e deixa o dispositivo fechar
        pthread_mutex_lock(&trava);
        memset(vozes, 0, sizeof(vozes));
        pthread_cond_signal(&acorda);
        pthread_mutex_unlock(&trava);
    }
}

// O que a thread descobriu sobre o dispositivo vira evento aqui, no laco da interface
static void registrar_abertura(void)
{
    if (abertura_ms >= 0) {
        registro_evento(REG_LAUNCHER, "som_aberto", "ms=%d", abertura_ms);
        abertura_ms = -1;
        abertura_avisada = false;
    }
    else if (abertura_erro != 0 && !abertura_avisada) {
        abertura_avisada = true;
        registro_evento(REG_LAUNCHER, "som_falhou", "erro=%d motivo=%s", abertura_erro, strerror(abertura_erro));
    }
}

void som_tocar(som_t som)
{
    int idx = escolher_amostra(som);
    if (idx < 0)
        return;
    registrar_abertura();
    iniciar_thread();
    if (!thread_viva)
        return;
    pthread_mutex_lock(&trava);
    voz_t *v = voz_para_nova();
    v->a = &amostras[idx];
    v->pos = 0;
    pthread_cond_signal(&acorda);
    pthread_mutex_unlock(&trava);
}

void som_fechar(void)
{
    if (!thread_viva)
        return;
    pthread_mutex_lock(&trava);
    sair = true;
    pthread_cond_signal(&acorda);
    pthread_mutex_unlock(&trava);
}

#endif // PLATFORM_MIYOOMINI
