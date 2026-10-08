#ifndef KEYMON_ATALHOS_JOGO_H__
#define KEYMON_ATALHOS_JOGO_H__

// Tela de atalhos no jogo (docs/ux/atalhos.md): MENU sozinho segurado por
// ATALHOS_SEGURAR_MS mostra a imagem que o launcher grava ao inserir o
// cartucho (src/insertLauncher/atalhos.c, mesmo desenho dos Controles);
// soltar fecha. Enquanto ela esta na tela:
//   - o RetroArch fica pausado (PAUSE pela rede: o som para) e parado
//     (SIGSTOP: ninguem troca o buffer de video por baixo da imagem);
//   - o som fica mudo, caso o PAUSE nao chegue;
//   - a tela do jogo (todos os buffers do /dev/fb0) fica guardada e volta
//     igual ao fechar, antes de o RetroArch continuar.
// Outro botao com a tela aberta fecha a tela e segue como combo (keymon.c).

#include <png/png.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "registro/registro.h"
#include "system/display.h"
#include "system/osd.h"
#include "system/settings.h"
#include "system/volume.h"
#include "utils/msleep.h"
#include "utils/process.h"
#include "utils/retroarch_cmd.h"

#ifndef ATALHOS_JOGO_PNG // o teste no PC aponta para outro arquivo
#define ATALHOS_JOGO_PNG "/mnt/SDCARD/.tmp_update/config/insertLauncher.state.atalhos.png"
#endif
#define ATALHOS_SEGURAR_MS 600 // mesmo tempo do launcher (ATALHOS_SEGURAR em tokens.h)
#define ATALHOS_PAUSA_MS 50    // o RetroArch atende o PAUSE no quadro seguinte

static bool atalhos_aberto = false;
static pid_t atalhos_pid = 0;
static uint8_t *atalhos_salvo = NULL; // todos os buffers do fb, como estavam
static size_t atalhos_tam = 0;
static long long atalhos_desde = 0; // registro de uso: quanto tempo ficou na tela

// PNG em 0xAARRGGBB (o formato do fb). NULL se faltar ou nao for RGB(A) de 8 bits.
static uint32_t *_atalhos_ler_png(const char *arquivo, int *w, int *h)
{
    FILE *f = fopen(arquivo, "rb");
    if (!f)
        return NULL;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    uint32_t *volatile pixels = NULL;
    png_bytep *volatile linhas = NULL;
    if (!info || setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, info ? &info : NULL, NULL);
        fclose(f);
        free(pixels);
        free(linhas);
        return NULL;
    }
    png_init_io(png, f);
    png_read_info(png, info);
    png_uint_32 pw = png_get_image_width(png, info), ph = png_get_image_height(png, info);
    int tipo = png_get_color_type(png, info);
    if (png_get_bit_depth(png, info) != 8 || (tipo != PNG_COLOR_TYPE_RGB && tipo != PNG_COLOR_TYPE_RGB_ALPHA) ||
        pw == 0 || ph == 0 || pw > 1024 || ph > 1024)
        png_error(png, "atalhos: formato inesperado");
    png_set_bgr(png); // B, G, R, A na memoria = 0xAARRGGBB no ARM
    if (tipo == PNG_COLOR_TYPE_RGB)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    png_read_update_info(png, info);
    pixels = malloc((size_t)pw * ph * 4);
    linhas = malloc(ph * sizeof(png_bytep));
    if (!pixels || !linhas)
        png_error(png, "atalhos: sem memoria");
    for (png_uint_32 y = 0; y < ph; y++)
        linhas[y] = (png_bytep)(pixels + (size_t)y * pw);
    png_read_image(png, linhas);
    png_read_end(png, NULL);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(f);
    free(linhas);
    *w = pw;
    *h = ph;
    return pixels;
}

bool atalhos_jogo_aberto(void) { return atalhos_aberto; }

// Mostra a tela por cima do jogo. false (e nada muda) sem RetroArch, sem a
// imagem ou com um fb que nao e o de sempre (32 bpp, sem folga por linha).
bool atalhos_jogo_abrir(void)
{
    if (atalhos_aberto)
        return true;
    pid_t pid = process_searchpid("retroarch");
    if (!pid)
        pid = process_searchpid("ra32");
    if (!pid || !g_display.fb_addr)
        return false;
    int w, h;
    uint32_t *imagem = _atalhos_ler_png(ATALHOS_JOGO_PNG, &w, &h);
    if (!imagem)
        return false;

    struct fb_var_screeninfo *v = &g_display.vinfo;
    ioctl(fb_fd, FBIOGET_VSCREENINFO, v);
    size_t tam = (size_t)g_display.finfo.line_length * v->yres_virtual;
    if (v->bits_per_pixel != 32 || g_display.finfo.line_length != v->xres * 4 || v->yres == 0 ||
        tam > (size_t)g_display.fb_size || (unsigned)w > v->xres || (unsigned)h > v->yres ||
        !(atalhos_salvo = malloc(tam))) {
        free(imagem);
        return false;
    }

    osd_hideBar(); // a barra de volume/brilho devolve o pedaco dela antes de guardarmos a tela
    retroarch_pause();
    msleep(ATALHOS_PAUSA_MS);
    kill(pid, SIGSTOP);
    setVolume(0);

    atalhos_pid = pid;
    atalhos_tam = tam;
    memcpy(atalhos_salvo, g_display.fb_addr, tam);
    // Em todos os buffers: o que estiver na tela mostra a imagem. A tela do
    // Miyoo e montada de cabeca para baixo (como no screenshot.h).
    rect_t r = {((int)v->xres - w) / 2, ((int)v->yres - h) / 2, w, h};
    for (unsigned b = 0; b < v->yres_virtual / v->yres; b++)
        display_writeBuffer(b, &g_display, imagem, r, true, false);
    free(imagem);
    atalhos_aberto = true;
    atalhos_desde = registro_inicio();
    print_debug("Atalhos: aberto");
    return true;
}

// Devolve a tela do jogo e o deixa seguir. Se o RetroArch ja saiu (ex.:
// bateria no fim), nao escreve no fb: o launcher pode estar desenhando.
void atalhos_jogo_fechar(void)
{
    if (!atalhos_aberto)
        return;
    atalhos_aberto = false;
    registro_resultado("keymon", "atalho", NULL, registro_fim(atalhos_desde), "atalho=tela_de_atalhos estado=jogo");
    if (kill(atalhos_pid, 0) == 0) {
        memcpy(g_display.fb_addr, atalhos_salvo, atalhos_tam);
        kill(atalhos_pid, SIGCONT);
        retroarch_unpause();
    }
    free(atalhos_salvo);
    atalhos_salvo = NULL;
    setVolume(settings.mute ? 0 : settings.volume);
    print_debug("Atalhos: fechado");
}

#endif // KEYMON_ATALHOS_JOGO_H__
