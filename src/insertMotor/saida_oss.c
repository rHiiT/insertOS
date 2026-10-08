// Saida de audio no aparelho: o OSS do Onion, o mesmo caminho do RetroArch
// do insertOS (audio_driver = "oss" com libpadsp.so no LD_PRELOAD, ver
// static/build/.tmp_update/runtime.sh). So compila com MOTOR_MIYOO.
//
// Copiado de third-party/RetroArch-patch/src/audio/drivers/oss_miyoomini.c
// (submodulo RetroArch-patch f9e959f, RetroArch 1.22.2 69a4f0e): oss_init
// (linha 56), oss_write (133), oss_write_avail (194) e oss_buffer_size (208).
// Mudou: a struct do driver, o log, e `esperar` (novo, ver abaixo).
//
//  RetroArch - A frontend for libretro.
//  Copyright (C) 2010-2014 - Hans-Kristian Arntzen
//  Copyright (C) 2011-2017 - Daniel De Matteis
//
//  RetroArch is free software: you can redistribute it and/or modify it under the terms
//  of the GNU General Public License as published by the Free Software Found-
//  ation, either version 3 of the License, or (at your option) any later version.
//
//  RetroArch is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
//  without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
//  PURPOSE.  See the GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License along with RetroArch.
//  If not, see <http://www.gnu.org/licenses/>.
#ifdef MOTOR_MIYOO

// Para o audioserver funcionar, precisa de open e nao open64 (oss_miyoomini.c)
#ifdef _FILE_OFFSET_BITS
#undef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 32
#endif

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <time.h>
#include <unistd.h>

#include <mi_ao.h>

#include "saida.h"

#define DISPOSITIVO "/dev/dsp"
#define ESPERA_MAX_US 250000 // sem consumo por mais que isso: o dispositivo travou

static struct {
    int fd;
    bool audioserver;
    unsigned taxa;
    unsigned long long escritos; // quadros escritos (o consumo e estimado daqui)
} s = {-1, false, 0, 0};

// O libpadsp do audioserver troca o open, mas nao o __open: se o __open
// falha (o audioserver segura o /dev/dsp), o open passa pelo audioserver.
extern int __open(const char *arquivo, int flags);

static bool abrir(unsigned taxa, unsigned latencia_ms, unsigned *taxa_real)
{
    int frags, frag, canais, formato, nova;

    if ((s.fd = __open(DISPOSITIVO, O_WRONLY)) < 0) {
        if ((s.fd = open(DISPOSITIVO, O_WRONLY)) < 0) {
            fprintf(stderr, "[audio] OSS: nao abriu %s: %s\n", DISPOSITIVO, strerror(errno));
            return false;
        }
        s.audioserver = true;
        nova = (int)taxa;
        fprintf(stderr, "[audio] OSS pelo audioserver\n");
    }
    else {
        // o OSS de fabrica so aceita 48, 32, 16 e 8 kHz
        if (taxa > 32000)
            nova = 48000;
        else if (taxa > 16000)
            nova = 32000;
        else if (taxa > 8000)
            nova = 16000;
        else
            nova = 8000;
        fprintf(stderr, "[audio] OSS direto (sem audioserver)\n");
    }

    // fragmentos de 1 KiB: 64 ms a 48 kHz = 12 fragmentos
    frags = (int)((latencia_ms * (unsigned)nova * 4) / (1000 * (1 << 10)));
    frag = (frags << 16) | 10;
    if (ioctl(s.fd, SNDCTL_DSP_SETFRAGMENT, &frag) < 0)
        fprintf(stderr, "[audio] OSS: nao ajustou os fragmentos; a latencia pode mudar\n");

    canais = 2;
    formato = AFMT_S16_LE;
    if (ioctl(s.fd, SNDCTL_DSP_CHANNELS, &canais) < 0 || ioctl(s.fd, SNDCTL_DSP_SETFMT, &formato) < 0 ||
        ioctl(s.fd, SNDCTL_DSP_SPEED, &nova) < 0) {
        fprintf(stderr, "[audio] OSS: ioctl: %s\n", strerror(errno));
        close(s.fd);
        s.fd = -1;
        return false;
    }

    if (!s.audioserver) {
        // o OSS de fabrica precisa do MI_AO iniciado
        MI_AUDIO_Attr_t attr;
        memset(&attr, 0, sizeof(attr));
        attr.eSamplerate = (MI_AUDIO_SampleRate_e)nova;
        attr.eSoundmode = E_MI_AUDIO_SOUND_MODE_STEREO;
        attr.u32ChnCnt = 2;
        attr.u32PtNumPerFrm = 256;
        MI_AO_SetPubAttr(0, &attr);
    }

    s.taxa = (unsigned)nova;
    s.escritos = 0;
    *taxa_real = s.taxa;
    audio_buf_info info;
    if (ioctl(s.fd, SNDCTL_DSP_GETOSPACE, &info) == 0)
        fprintf(stderr, "[audio] OSS: %d Hz, %d fragmentos de %d bytes\n", nova, info.fragstotal, info.fragsize);
    return true;
}

static size_t escrever(const void *dados, size_t bytes)
{
    const char *p = dados;
    size_t feito = 0;
    while (feito < bytes) {
        ssize_t n = write(s.fd, p + feito, bytes - feito);
        if (n < 0) {
            if (errno == EINTR) // SIGSTOP/SIGCONT no meio da escrita
                continue;
            break;
        }
        feito += (size_t)n;
    }
    s.escritos += feito / 4;
    return feito;
}

static size_t livre(void)
{
    audio_buf_info info;
    if (ioctl(s.fd, SNDCTL_DSP_GETOSPACE, &info) < 0)
        return 0;
    return info.bytes > 0 ? (size_t)info.bytes : 0;
}

static size_t tamanho(void)
{
    audio_buf_info info;
    if (ioctl(s.fd, SNDCTL_DSP_GETOSPACE, &info) < 0)
        return 1; // diferente de zero: o DRC divide por ele
    return (size_t)info.fragsize * (size_t)info.fragstotal;
}

static size_t bloco(void)
{
    audio_buf_info info;
    if (ioctl(s.fd, SNDCTL_DSP_GETOSPACE, &info) < 0 || info.fragsize <= 0)
        return 1024;
    return (size_t)info.fragsize;
}

// Novo (o RetroArch so tem a escrita bloqueante, que segura o laco com o
// buffer cheio): dorme o tempo que o dispositivo leva para consumir o
// excesso. No Miyoo o sono pode passar uns ms do pedido (o audioio_miyoomini.c
// fala em 10 ms de precisao); passar so baixa um pouco a ocupacao, e o DRC
// compensa. Se o GETOSPACE falhar, volta na hora e a escrita bloqueante segura.
static void esperar(size_t ocupacao_max)
{
    long long total = 0;
    for (;;) {
        audio_buf_info info;
        if (ioctl(s.fd, SNDCTL_DSP_GETOSPACE, &info) < 0)
            return;
        size_t cap = (size_t)info.fragsize * (size_t)info.fragstotal;
        size_t liv = info.bytes > 0 ? (size_t)info.bytes : 0;
        size_t ocupado = liv < cap ? cap - liv : 0;
        if (ocupado <= ocupacao_max || total >= ESPERA_MAX_US)
            return;
        long long us = (long long)(ocupado - ocupacao_max) * 1000000 / ((long long)s.taxa * 4);
        if (us < 200)
            us = 200;
        struct timespec t = {(time_t)(us / 1000000), (long)(us % 1000000) * 1000};
        while (nanosleep(&t, &t) == -1 && errno == EINTR)
            ;
        total += us;
    }
}

static void consumo(saida_consumo_t *c)
{
    memset(c, 0, sizeof(*c));
    // estimado: o que foi escrito menos o que ainda esta no buffer
    size_t cap = tamanho(), liv = livre();
    size_t ocupado = liv < cap ? cap - liv : 0;
    c->quadros = s.escritos > ocupado / 4 ? s.escritos - ocupado / 4 : 0;
}

static void fechar(void)
{
    if (s.fd >= 0)
        close(s.fd);
    s.fd = -1;
}

const saida_t saida_oss = {"oss", abrir, escrever, livre, tamanho, bloco, esperar, consumo, false, fechar};

#endif // MOTOR_MIYOO
