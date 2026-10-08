// Desenho direto no framebuffer. Ver fb.h.
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fb.h"

#define FB_W 640
#define FB_H 480

static int fd = -1;
static uint32_t *mem = NULL;
static size_t tam;
static unsigned largura, altura, buffers, visivel; // visivel: buffer na tela ao abrir

bool fb_abrir(const char *dispositivo)
{
    fd = open(dispositivo, O_RDWR);
    if (fd < 0)
        return false;
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0 && ioctl(fd, FBIOGET_FSCREENINFO, &f) == 0) {
        // So o fb de sempre: 32 bits, sem folga no fim da linha (como o atalhos_jogo.h do keymon)
        if (v.bits_per_pixel != 32 || f.line_length != v.xres * 4 || v.xres != FB_W || v.yres != FB_H ||
            v.yres_virtual < v.yres) {
            fb_fechar();
            return false;
        }
        largura = v.xres;
        altura = v.yres;
        buffers = v.yres_virtual / v.yres;
        visivel = v.yoffset / v.yres < buffers ? v.yoffset / v.yres : 0;
        tam = (size_t)f.line_length * v.yres_virtual;
        if (tam > f.smem_len)
            tam = f.smem_len;
    }
    else { // arquivo comum (teste no PC)
        struct stat st;
        if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || (size_t)st.st_size < (size_t)FB_W * FB_H * 4) {
            fb_fechar();
            return false;
        }
        largura = FB_W;
        altura = FB_H;
        buffers = 1;
        visivel = 0;
        tam = (size_t)FB_W * FB_H * 4;
    }
    mem = mmap(NULL, tam, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        mem = NULL;
        fb_fechar();
        return false;
    }
    return true;
}

bool fb_ler(SDL_Surface *destino)
{
    if (!mem || destino->w != (int)largura || destino->h != (int)altura || destino->format->BytesPerPixel != 4)
        return false;
    const uint32_t *buf = mem + (size_t)visivel * largura * altura;
    SDL_LockSurface(destino);
    for (unsigned y = 0; y < altura; y++) {
        const uint32_t *orig = buf + (size_t)(altura - 1 - y) * largura;
        Uint32 *dest = (Uint32 *)((Uint8 *)destino->pixels + y * destino->pitch);
        for (unsigned x = 0; x < largura; x++)
            dest[x] = orig[largura - 1 - x] & 0x00FFFFFF; // 0xAARRGGBB -> XRGB da superficie
    }
    SDL_UnlockSurface(destino);
    return true;
}

void fb_escrever(SDL_Surface *origem)
{
    if (!mem || origem->w != (int)largura || origem->h != (int)altura || origem->format->BytesPerPixel != 4)
        return;
    SDL_LockSurface(origem);
    // Um buffer desvirado, copiado para os outros
    uint32_t *primeiro = mem;
    for (unsigned y = 0; y < altura; y++) {
        const Uint32 *orig = (const Uint32 *)((const Uint8 *)origem->pixels + y * origem->pitch);
        uint32_t *dest = primeiro + (size_t)(altura - 1 - y) * largura;
        for (unsigned x = 0; x < largura; x++)
            dest[largura - 1 - x] = orig[x] | 0xFF000000; // opaco
    }
    SDL_UnlockSurface(origem);
    for (unsigned b = 1; b < buffers; b++)
        memcpy(mem + (size_t)b * largura * altura, primeiro, (size_t)largura * altura * 4);
}

void fb_fechar(void)
{
    if (mem)
        munmap(mem, tam);
    mem = NULL;
    if (fd >= 0)
        close(fd);
    fd = -1;
}
