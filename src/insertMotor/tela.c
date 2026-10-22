// Ver tela.h.
//
// Parte do aparelho adaptada de third-party/RetroArch-patch/src/gfx/drivers/miyoomini/gfx.c
// (submodulo RetroArch-patch f9e959f, RetroArch 1.22.2; GPL-3.0, drivers do Onion):
// GFX_Init, GFX_FlipThread, GFX_FlipExec, GFX_CreateRGBSurface, freemma e
// GFX_Quit, sem overlay, sem callback e sem o modo de superficie unica.
#include "tela.h"

#include "borrado.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Uint32 fundo[TELA_L * TELA_A]; // 0x00RRGGBB
static bool tem_fundo;

// Fundo borrado: refeito a cada BORRADO_CADA quadros (o fundo nao precisa dos 60
// q/s e a conta e na CPU), ver borrado.c.
#define BORRADO_CADA 6
static bool borrado_ligado;
static unsigned borrado_conta;

static borrado_rect_t rect_do_jogo(const SDL_Rect *d)
{
    return (borrado_rect_t){d->x, d->y, d->w, d->h};
}

// Le o arquivo do launcher para `fundo`; sem ele, preto.
static void ler_fundo(const char *arquivo)
{
    tem_fundo = false;
    memset(fundo, 0, sizeof(fundo));
    FILE *f = arquivo ? fopen(arquivo, "rb") : NULL;
    if (!f)
        return;
    Uint8 *rgb = malloc(TELA_L * TELA_A * 3);
    if (rgb && fread(rgb, 3, TELA_L * TELA_A, f) == TELA_L * TELA_A) {
        for (int i = 0; i < TELA_L * TELA_A; i++)
            fundo[i] = (Uint32)rgb[i * 3] << 16 | (Uint32)rgb[i * 3 + 1] << 8 | rgb[i * 3 + 2];
        tem_fundo = true;
    }
    free(rgb);
    fclose(f);
}

#define MASCARAS 0x00FF0000, 0x0000FF00, 0x000000FF, 0

#ifdef MOTOR_MIYOO

#include <fcntl.h>
#include <linux/fb.h>
#include <mi_gfx.h>
#include <mi_sys.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define ALIGN4K(v) (((v) + 4095) & (~4095))

static int fd_fb;
static void *fb_addr;
static bool conservar_tela, fundo_adiado;
static uint32_t res_x, res_y;
static struct fb_fix_screeninfo finfo;
static struct fb_var_screeninfo vinfo;
static MI_GFX_Surface_t stSrc, stDst;
static MI_GFX_Rect_t stSrcRect, stDstRect;
static MI_GFX_Opt_t stOpt;
static volatile uint32_t now_flipping;
static pthread_t flip_pt;
static pthread_mutex_t flip_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t flip_req = PTHREAD_COND_INITIALIZER;
static pthread_cond_t flip_start = PTHREAD_COND_INITIALIZER;
static MI_U16 flipFence;

// Superficie atual do jogo em MMA
static SDL_Surface *quadro_atual;
static MI_PHY quadro_pa;
static void *quadro_va;
static uint32_t quadro_bytes;

// Fundo borrado em MMA, 640x480 sem giro (o MI_GFX gira ao copiar, como o jogo).
// Duas copias: a CPU escreve numa enquanto o acelerador ainda pode estar lendo a outra.
#define BORRADO_BYTES (TELA_L * TELA_A * 4)
static MI_PHY borrado_pa[2];
static void *borrado_va[2];
static int borrado_atual;

// Troca de pagina: o framebuffer tem tres paginas (yres_virtual = 3 * yres).
// A copia do MI_GFX vai para a proxima pagina; esta thread espera a copia
// acabar e so entao panoramiza o video para ela (sem rasgar a imagem).
static void *flip_thread(void *param)
{
    (void)param;
    uint32_t target_offset;
    MI_U16 fence;
    pthread_mutex_lock(&flip_mx);
    while (1) {
        while (!now_flipping)
            pthread_cond_wait(&flip_req, &flip_mx);
        fence = flipFence;
        do {
            target_offset = vinfo.yoffset + res_y;
            if (target_offset == res_y * 3)
                target_offset = 0;
            vinfo.yoffset = target_offset;
            pthread_cond_signal(&flip_start);
            pthread_mutex_unlock(&flip_mx);
            if (fence) {
                MI_GFX_WaitAllDone(FALSE, fence);
                fence = 0;
            }
            ioctl(fd_fb, FBIOPAN_DISPLAY, &vinfo);
            pthread_mutex_lock(&flip_mx);
        } while (--now_flipping);
    }
    return 0;
}

// Libera as MMA que um motor anterior, morto a forca, deixou alocadas (menos o
// framebuffer e o audio).
static void freemma(void)
{
    const char *nome = "/proc/mi_modules/mi_sys_mma/mma_heap_name0";
    char str[256];
    uint32_t offset, length, usedflag;
    uint32_t baseaddr = finfo.smem_start - 0x021000; // padrao, ate achar o fb_device
    FILE *fp = fopen(nome, "r");
    if (!fp)
        return;
    do {
        if (fscanf(fp, "%255s", str) == EOF) {
            fclose(fp);
            return;
        }
    } while (strcmp(str, "sys-logConfig"));
    while (fscanf(fp, "%x %x %x %255s", &offset, &length, &usedflag, str) != EOF) {
        if (!usedflag)
            continue;
        if (!strcmp(str, "fb_device")) {
            baseaddr = finfo.smem_start - offset;
            continue;
        }
        if (!strcmp(str, "ao-Dev0-tmp"))
            continue;
        if (strncmp(str, "daemon", 6))
            MI_SYS_MMA_Free(baseaddr + offset);
    }
    fclose(fp);
}

static void liberar_quadro(void)
{
    if (!quadro_atual)
        return;
    MI_GFX_WaitAllDone(TRUE, 0);
    SDL_FreeSurface(quadro_atual);
    MI_SYS_Munmap(quadro_va, ALIGN4K(quadro_bytes));
    MI_SYS_MMA_Free(quadro_pa);
    quadro_atual = NULL;
}

bool tela_iniciar(int escala_janela)
{
    (void)escala_janela;
    MI_SYS_Init();
    MI_GFX_Open();
    fd_fb = open("/dev/fb0", O_RDWR);
    if (fd_fb < 0)
        return false;
    ioctl(fd_fb, FBIOGET_VSCREENINFO, &vinfo);
    res_x = vinfo.xres;
    res_y = vinfo.yres;
    // O SDL do Miyoo cuida do teclado e do modo grafico do terminal
    SDL_SetVideoMode((int)res_x, (int)res_y, 32, SDL_SWSURFACE);
    ioctl(fd_fb, FBIOGET_VSCREENINFO, &vinfo);
    vinfo.yres_virtual = res_y * 3;
    vinfo.yoffset = 0;
    ioctl(fd_fb, FBIOPUT_VSCREENINFO, &vinfo);
    ioctl(fd_fb, FBIOGET_FSCREENINFO, &finfo);
    fb_addr = mmap(0, finfo.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd_fb, 0);
    if (!conservar_tela) // o cartucho do boot ainda gira nas paginas do framebuffer
        memset(fb_addr, 0, finfo.smem_len);
    freemma();

    stDst.phyAddr = finfo.smem_start;
    stDst.eColorFmt = E_MI_GFX_FMT_ARGB8888;
    stDst.u32Width = res_x;
    stDst.u32Height = res_y;
    stDst.u32Stride = res_x * 4;
    memset(&stOpt, 0, sizeof(stOpt));
    stOpt.eSrcDfbBldOp = E_MI_GFX_DFB_BLD_ONE;
    stOpt.eRotate = E_MI_GFX_ROTATE_180;
    now_flipping = flipFence = 0;
    pthread_create(&flip_pt, NULL, flip_thread, NULL);
    return true;
}

void tela_conservar_tela(bool conservar)
{
    conservar_tela = conservar;
}

static void pintar_fundo(void)
{
    // O framebuffer e o quadro girado 180 graus: o pixel (x, y) vai para
    // (largura-1-x, altura-1-y). Pinta as tres paginas de uma vez.
    for (uint32_t pag = 0; pag < 3; pag++) {
        Uint32 *dst = (Uint32 *)fb_addr + (size_t)res_x * res_y * pag;
        for (uint32_t i = 0; i < res_x * res_y; i++)
            dst[res_x * res_y - 1 - i] = fundo[i];
    }
}

void tela_fundo(const char *arquivo)
{
    ler_fundo(arquivo);
    if (conservar_tela)
        fundo_adiado = true;
    else
        pintar_fundo();
}

void tela_pintar_fundo(void)
{
    if (!fundo_adiado)
        return;
    fundo_adiado = false;
    pintar_fundo();
}

void tela_fundo_borrado(bool ligado)
{
    if (!ligado || borrado_ligado)
        return;
    for (int i = 0; i < 2; i++) {
        if (MI_SYS_MMA_Alloc(NULL, ALIGN4K(BORRADO_BYTES), &borrado_pa[i]))
            return; // sem memoria: fica o fundo do launcher
        MI_SYS_Mmap(borrado_pa[i], ALIGN4K(BORRADO_BYTES), &borrado_va[i], TRUE);
        memset(borrado_va[i], 0, BORRADO_BYTES);
    }
    borrado_ligado = true;
    borrado_conta = 0;
}

SDL_Surface *tela_quadro(int largura, int altura)
{
    liberar_quadro();
    quadro_bytes = (uint32_t)(largura * altura * 4);
    if (MI_SYS_MMA_Alloc(NULL, ALIGN4K(quadro_bytes), &quadro_pa))
        return NULL;
    MI_SYS_Mmap(quadro_pa, ALIGN4K(quadro_bytes), &quadro_va, TRUE); // com cache: precisa de Flush antes do MI_GFX ler
    quadro_atual = SDL_CreateRGBSurfaceFrom(quadro_va, largura, altura, 32, largura * 4, MASCARAS);
    if (quadro_atual)
        memset(quadro_va, 0, quadro_bytes);
    return quadro_atual;
}

void tela_apresentar(SDL_Surface *quadro, const SDL_Rect *d)
{
    if (!quadro || quadro != quadro_atual)
        return;
    stSrc.phyAddr = quadro_pa;
    stSrc.eColorFmt = E_MI_GFX_FMT_ARGB8888;
    stSrc.u32Width = (uint32_t)quadro->w;
    stSrc.u32Height = (uint32_t)quadro->h;
    stSrc.u32Stride = (uint32_t)quadro->pitch;
    stSrcRect.s32Xpos = stSrcRect.s32Ypos = 0;
    stSrcRect.u32Width = stSrc.u32Width;
    stSrcRect.u32Height = stSrc.u32Height;
    // Com giro de 180 graus o retangulo de destino tambem e espelhado
    stDstRect.s32Xpos = (MI_S32)(res_x - (d->x + d->w));
    stDstRect.s32Ypos = (MI_S32)(res_y - (d->y + d->h));
    stDstRect.u32Width = (uint32_t)d->w;
    stDstRect.u32Height = (uint32_t)d->h;

    MI_SYS_FlushInvCache(quadro_va, ALIGN4K(quadro_bytes));
    if (borrado_ligado && borrado_conta++ % BORRADO_CADA == 0) {
        borrado_atual ^= 1;
        borrado_gerar(quadro->pixels, quadro->w, quadro->h, quadro->pitch / 4, borrado_va[borrado_atual], TELA_L,
                      rect_do_jogo(d));
        MI_SYS_FlushInvCache(borrado_va[borrado_atual], ALIGN4K(BORRADO_BYTES));
    }
    pthread_mutex_lock(&flip_mx);
    uint32_t target_offset = vinfo.yoffset + res_y;
    if (target_offset == res_y * 3)
        target_offset = 0;
    stDst.phyAddr = finfo.smem_start + (res_x * target_offset * 4);
    if (borrado_ligado) {
        // Cada pagina do framebuffer pode estar com uma versao diferente do
        // fundo: copia a tela toda a cada quadro, antes do jogo
        MI_GFX_Surface_t fonte = {.phyAddr = borrado_pa[borrado_atual],
                                  .eColorFmt = E_MI_GFX_FMT_ARGB8888,
                                  .u32Width = TELA_L,
                                  .u32Height = TELA_A,
                                  .u32Stride = TELA_L * 4};
        MI_GFX_Rect_t tudo = {0, 0, TELA_L, TELA_A};
        MI_U16 fundo_fence;
        MI_GFX_BitBlit(&fonte, &tudo, &stDst, &tudo, &stOpt, &fundo_fence);
    }
    MI_GFX_BitBlit(&stSrc, &stSrcRect, &stDst, &stDstRect, &stOpt, &flipFence);
    if (!now_flipping) {
        now_flipping = 1;
        pthread_cond_signal(&flip_req);
        pthread_cond_wait(&flip_start, &flip_mx);
    }
    else
        now_flipping = 2;
    pthread_mutex_unlock(&flip_mx);
}

bool tela_capturar(const char *arquivo)
{
    (void)arquivo;
    return false;
}

void tela_sair(void)
{
    if (!fd_fb)
        return;
    pthread_cancel(flip_pt);
    pthread_join(flip_pt, NULL);
    MI_GFX_WaitAllDone(TRUE, 0);
    liberar_quadro();
    for (int i = 0; i < 2; i++)
        if (borrado_va[i]) {
            MI_SYS_Munmap(borrado_va[i], ALIGN4K(BORRADO_BYTES));
            MI_SYS_MMA_Free(borrado_pa[i]);
            borrado_va[i] = NULL;
        }
    borrado_ligado = false;
    freemma();
    // A imagem que ficou na tela vira a pagina 0: o proximo programa (launcher,
    // painel) parte dela, sem piscar
    ioctl(fd_fb, FBIOGET_VSCREENINFO, &vinfo);
    if (vinfo.yoffset)
        MI_SYS_MemcpyPa(finfo.smem_start, finfo.smem_start + (res_x * vinfo.yoffset * 4), res_x * res_y * 4);
    vinfo.yoffset = 0;
    ioctl(fd_fb, FBIOPUT_VSCREENINFO, &vinfo);
    munmap(fb_addr, finfo.smem_len);
    close(fd_fb);
    fd_fb = 0;
    MI_GFX_Close();
    MI_SYS_Exit();
}

#else // PC: janela SDL

static SDL_Surface *janela, *composto, *quadro_atual;
static int escala_pc = 1;

static void mostrar(void)
{
    if (escala_pc > 1)
        SDL_SoftStretch(composto, NULL, janela, NULL);
    else
        SDL_BlitSurface(composto, NULL, janela, NULL);
    SDL_Flip(janela);
}

bool tela_iniciar(int escala_janela)
{
    escala_pc = escala_janela > 0 ? escala_janela : 1;
    janela = SDL_SetVideoMode(TELA_L * escala_pc, TELA_A * escala_pc, 32, SDL_SWSURFACE);
    if (!janela)
        return false;
    composto = SDL_CreateRGBSurface(SDL_SWSURFACE, TELA_L, TELA_A, 32, MASCARAS);
    return composto != NULL;
}

void tela_conservar_tela(bool conservar)
{
    (void)conservar; // no PC nao ha cartucho do boot
}

void tela_pintar_fundo(void)
{
}

void tela_fundo(const char *arquivo)
{
    ler_fundo(arquivo);
    memcpy(composto->pixels, fundo, sizeof(fundo));
    mostrar();
}

SDL_Surface *tela_quadro(int largura, int altura)
{
    if (quadro_atual)
        SDL_FreeSurface(quadro_atual);
    quadro_atual = SDL_CreateRGBSurface(SDL_SWSURFACE, largura, altura, 32, MASCARAS);
    return quadro_atual;
}

void tela_fundo_borrado(bool ligado)
{
    borrado_ligado = ligado;
    borrado_conta = 0;
}

void tela_apresentar(SDL_Surface *quadro, const SDL_Rect *d)
{
    if (borrado_ligado && borrado_conta++ % BORRADO_CADA == 0)
        borrado_gerar(quadro->pixels, quadro->w, quadro->h, quadro->pitch / 4, composto->pixels, composto->pitch / 4,
                      rect_do_jogo(d));
    SDL_Rect dst = *d;
    if (quadro->w == d->w && quadro->h == d->h)
        SDL_BlitSurface(quadro, NULL, composto, &dst);
    else
        SDL_SoftStretch(quadro, NULL, composto, &dst);
    mostrar();
}

bool tela_capturar(const char *arquivo)
{
    return SDL_SaveBMP(janela, arquivo) == 0;
}

void tela_sair(void)
{
    if (quadro_atual)
        SDL_FreeSurface(quadro_atual);
    quadro_atual = NULL;
    if (composto)
        SDL_FreeSurface(composto);
    composto = NULL;
}

#endif
