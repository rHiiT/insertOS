// Rasterizador do cartucho 3D (ver cartucho3d.h).
//
// Por quadro: gira os vertices, projeta, descarta as faces de costas e
// preenche cada triangulo testando os pixels da caixa dele (funcoes de aresta).
// u/z, v/z e 1/z variam linearmente na tela; dividir por 1/z em cada pixel
// corrige a perspectiva (o PS1 nao fazia isso e a textura entortava).
// Com ~24 triangulos e um cartucho de ~230 px, sao ~50 mil pixels por quadro.

#include "cartucho3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL/SDL_image.h>

#include "cartucho3d_modelo.h"

// Distancia da camera em alturas de cartucho: menor = perspectiva mais forte.
#define C3D_CAMERA 4.0f
// Luz por face: ambiente + difusa, vinda de cima, da esquerda e da frente.
#define C3D_AMBIENTE 0.6f // de frente, luz cheia: igual ao cartucho parado
#define C3D_DIFUSA 0.55f

static SDL_Surface *textura; // ARGB 8888, C3D_TEXTURA_LADO x C3D_TEXTURA_LADO
static float *zbuf;          // 1/z por pixel do destino (maior = mais perto)
static int zbuf_tam;

bool c3d_carregar(const char *res)
{
    char caminho[512];
    snprintf(caminho, sizeof(caminho), "%s/cartucho-3d.png", res);
    SDL_Surface *bruta = IMG_Load(caminho);
    if (!bruta)
        return false;
    // Superficie de software com layout conhecido: a amostra le o pixel direto.
    SDL_Surface *modelo = SDL_CreateRGBSurface(SDL_SWSURFACE, 1, 1, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
    textura = SDL_ConvertSurface(bruta, modelo->format, SDL_SWSURFACE);
    SDL_FreeSurface(modelo);
    SDL_FreeSurface(bruta);
    if (textura && (textura->w != C3D_TEXTURA_LADO || textura->h != C3D_TEXTURA_LADO)) {
        SDL_FreeSurface(textura);
        textura = NULL;
    }
    return textura != NULL;
}

bool c3d_disponivel(void) { return textura != NULL; }

// Plastico: o pixel logo a esquerda do label, na altura do meio dele.
#define C3D_SEM_LABEL_SOMBRA 85 // % da cor do plastico: o rebaixo fica na sombra

Uint32 c3d_cor_sem_label(void)
{
    if (!textura)
        return 0x636160;
    Uint32 p = ((Uint32 *)((Uint8 *)textura->pixels + (C3D_LABEL_Y + C3D_LABEL_H / 2) * textura->pitch))[C3D_LABEL_X - 4];
    Uint32 r = ((p >> 16) & 0xFF) * C3D_SEM_LABEL_SOMBRA / 100, g = ((p >> 8) & 0xFF) * C3D_SEM_LABEL_SOMBRA / 100,
           b = (p & 0xFF) * C3D_SEM_LABEL_SOMBRA / 100;
    return r << 16 | g << 8 | b;
}

int c3d_largura(int altura) { return (int)(altura * C3D_LARGURA + 0.5f); }

// Le um pixel de superficie de 32 bits como 0xRRGGBB, qualquer que seja a ordem.
static inline Uint32 rgb_de(const SDL_PixelFormat *f, Uint32 p)
{
    return ((p & f->Rmask) >> f->Rshift) << 16 | ((p & f->Gmask) >> f->Gshift) << 8 | ((p & f->Bmask) >> f->Bshift);
}

typedef struct {
    float x, y, iz, uz, vz; // tela, 1/z e u/z, v/z
} proj_t;

void c3d_desenhar(SDL_Surface *dst, int cx, int cy, int altura, pose3d_t pose, SDL_Surface *label, Uint32 solido,
                  SDL_Rect *label_rect)
{
    if (label_rect)
        *label_rect = (SDL_Rect){0, 0, 0, 0};
    if (!textura || !dst || dst->format->BytesPerPixel != 4)
        return;
    if (dst->w * dst->h > zbuf_tam) {
        free(zbuf);
        zbuf_tam = dst->w * dst->h;
        zbuf = malloc(sizeof(float) * zbuf_tam);
        if (!zbuf) {
            zbuf_tam = 0;
            return;
        }
    }

    // Rotacao: rolagem * inclinacao * giro (o giro acontece primeiro).
    const float rad = (float)M_PI / 180.0f;
    float cg = cosf(pose.giro * rad), sg = sinf(pose.giro * rad);
    float ci = cosf(pose.inclinacao * rad), si = sinf(pose.inclinacao * rad);
    float cr = cosf(pose.rolagem * rad), sr = sinf(pose.rolagem * rad);
    const float ry[3][3] = {{cg, 0, sg}, {0, 1, 0}, {-sg, 0, cg}};
    const float rx[3][3] = {{1, 0, 0}, {0, ci, -si}, {0, si, ci}};
    const float rz[3][3] = {{cr, -sr, 0}, {sr, cr, 0}, {0, 0, 1}};
    float xy[3][3], m[3][3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            xy[i][j] = rx[i][0] * ry[0][j] + rx[i][1] * ry[1][j] + rx[i][2] * ry[2][j];
        }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            m[i][j] = rz[i][0] * xy[0][j] + rz[i][1] * xy[1][j] + rz[i][2] * xy[2][j];
    const float foco = altura * C3D_CAMERA; // o plano z = 0 sai com `altura` px

    static float giradas[C3D_NUM_TRI][3][3];
    static proj_t proj[C3D_NUM_TRI][3];
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (int t = 0; t < C3D_NUM_TRI; t++)
        for (int k = 0; k < 3; k++) {
            const float *v = C3D_TRI[t][k];
            float *g = giradas[t][k];
            for (int i = 0; i < 3; i++)
                g[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
            float iz = 1.0f / (C3D_CAMERA - g[2]);
            proj_t *p = &proj[t][k];
            p->x = cx + g[0] * foco * iz;
            p->y = cy - g[1] * foco * iz;
            p->iz = iz;
            p->uz = v[3] * iz;
            p->vz = v[4] * iz;
            minx = fminf(minx, p->x), maxx = fmaxf(maxx, p->x);
            miny = fminf(miny, p->y), maxy = fmaxf(maxy, p->y);
        }

    // Z-buffer limpo so na caixa do cartucho
    int x0 = (int)floorf(minx) < 0 ? 0 : (int)floorf(minx);
    int y0 = (int)floorf(miny) < 0 ? 0 : (int)floorf(miny);
    int x1 = (int)ceilf(maxx) >= dst->w ? dst->w - 1 : (int)ceilf(maxx);
    int y1 = (int)ceilf(maxy) >= dst->h ? dst->h - 1 : (int)ceilf(maxy);
    if (x0 > x1 || y0 > y1)
        return;
    for (int y = y0; y <= y1; y++)
        memset(zbuf + y * dst->w + x0, 0, sizeof(float) * (x1 - x0 + 1));

    const SDL_PixelFormat *fd = dst->format;
    Uint32 alfa = fd->Amask; // opaco onde desenha (superficie com alfa)
    int lx0 = 1 << 30, ly0 = 1 << 30, lx1 = -1, ly1 = -1;
    const float lnx = -0.35f, lny = 0.5f, lnz = 0.79f; // luz, ja normalizada

    SDL_LockSurface(dst);
    if (label)
        SDL_LockSurface(label);
    for (int t = 0; t < C3D_NUM_TRI; t++) {
        // os tres cantos ja girados (ponteiros simples: o clang-format 18 do CI e o 21
        // formatam `float (*g)[3]` de jeitos diferentes)
        const float *g0 = giradas[t][0], *g1 = giradas[t][1], *g2 = giradas[t][2];
        // Normal (para fora, pela ordem dos vertices) e face de costas para a camera
        float ax = g1[0] - g0[0], ay = g1[1] - g0[1], az = g1[2] - g0[2];
        float bx = g2[0] - g0[0], by = g2[1] - g0[1], bz = g2[2] - g0[2];
        float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
        if (nx * -g0[0] + ny * -g0[1] + nz * (C3D_CAMERA - g0[2]) <= 0)
            continue;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        float difusa = (nx * lnx + ny * lny + nz * lnz) / nl;
        float luz = C3D_AMBIENTE + C3D_DIFUSA * (difusa > 0 ? difusa : 0);
        int luz256 = luz >= 1 ? 256 : (int)(luz * 256);

        proj_t *p = proj[t];
        float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
        if (fabsf(area) < 1e-6f)
            continue;
        float inv = 1.0f / area;
        int tx0 = (int)floorf(fminf(p[0].x, fminf(p[1].x, p[2].x)));
        int tx1 = (int)ceilf(fmaxf(p[0].x, fmaxf(p[1].x, p[2].x)));
        int ty0 = (int)floorf(fminf(p[0].y, fminf(p[1].y, p[2].y)));
        int ty1 = (int)ceilf(fmaxf(p[0].y, fmaxf(p[1].y, p[2].y)));
        if (tx0 < x0)
            tx0 = x0;
        if (ty0 < y0)
            ty0 = y0;
        if (tx1 > x1)
            tx1 = x1;
        if (ty1 > y1)
            ty1 = y1;

        // Pesos baricentricos (ja divididos pela area) e quanto variam por pixel
        float d0x = (p[1].y - p[2].y) * inv, d0y = (p[2].x - p[1].x) * inv;
        float d1x = (p[2].y - p[0].y) * inv, d1y = (p[0].x - p[2].x) * inv;
        float px = tx0 + 0.5f, py = ty0 + 0.5f;
        float l0_lin = ((p[2].x - p[1].x) * (py - p[1].y) - (p[2].y - p[1].y) * (px - p[1].x)) * inv;
        float l1_lin = ((p[0].x - p[2].x) * (py - p[2].y) - (p[0].y - p[2].y) * (px - p[2].x)) * inv;
        const float eps = -1e-4f;

        for (int y = ty0; y <= ty1; y++, l0_lin += d0y, l1_lin += d1y) {
            Uint32 *linha = (Uint32 *)((Uint8 *)dst->pixels + y * dst->pitch);
            float *zl = zbuf + y * dst->w;
            float l0 = l0_lin, l1 = l1_lin;
            for (int x = tx0; x <= tx1; x++, l0 += d0x, l1 += d1x) {
                float l2 = 1.0f - l0 - l1;
                if (l0 < eps || l1 < eps || l2 < eps)
                    continue;
                float iz = l0 * p[0].iz + l1 * p[1].iz + l2 * p[2].iz;
                if (iz <= zl[x])
                    continue;
                zl[x] = iz;
                Uint32 cor;
                if (solido)
                    cor = solido & 0xFFFFFF;
                else {
                    float z = 1.0f / iz;
                    float u = (l0 * p[0].uz + l1 * p[1].uz + l2 * p[2].uz) * z;
                    float v = (l0 * p[0].vz + l1 * p[1].vz + l2 * p[2].vz) * z;
                    int tu = (int)u, tv = (int)v;
                    tu = tu < 0 ? 0 : tu >= C3D_TEXTURA_LADO ? C3D_TEXTURA_LADO - 1
                                                             : tu;
                    tv = tv < 0 ? 0 : tv >= C3D_TEXTURA_LADO ? C3D_TEXTURA_LADO - 1
                                                             : tv;
                    bool no_label = tu >= C3D_LABEL_X && tu < C3D_LABEL_X + C3D_LABEL_W && tv >= C3D_LABEL_Y &&
                                    tv < C3D_LABEL_Y + C3D_LABEL_H;
                    if (no_label && label) {
                        int lu = (int)((u - C3D_LABEL_X) * label->w / C3D_LABEL_W);
                        int lv = (int)((v - C3D_LABEL_Y) * label->h / C3D_LABEL_H);
                        lu = lu < 0 ? 0 : lu >= label->w ? label->w - 1
                                                         : lu;
                        lv = lv < 0 ? 0 : lv >= label->h ? label->h - 1
                                                         : lv;
                        cor = rgb_de(label->format, ((Uint32 *)((Uint8 *)label->pixels + lv * label->pitch))[lu]);
                    }
                    else
                        cor = ((Uint32 *)((Uint8 *)textura->pixels + tv * textura->pitch))[tu] & 0xFFFFFF;
                    if (no_label) {
                        if (x < lx0)
                            lx0 = x;
                        if (x > lx1)
                            lx1 = x;
                        if (y < ly0)
                            ly0 = y;
                        if (y > ly1)
                            ly1 = y;
                    }
                    cor = ((((cor >> 16) & 0xFF) * luz256 >> 8) << 16) | ((((cor >> 8) & 0xFF) * luz256 >> 8) << 8) |
                          ((cor & 0xFF) * luz256 >> 8);
                }
                linha[x] = alfa | ((cor >> 16) & 0xFF) << fd->Rshift | ((cor >> 8) & 0xFF) << fd->Gshift |
                           (cor & 0xFF) << fd->Bshift;
            }
        }
    }
    if (label)
        SDL_UnlockSurface(label);
    SDL_UnlockSurface(dst);
    if (label_rect && lx1 >= 0)
        *label_rect = (SDL_Rect){lx0, ly0, lx1 - lx0 + 1, ly1 - ly0 + 1};
}
