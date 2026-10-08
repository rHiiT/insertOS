// Reamostrador "nearest": repete ou pula quadros, sem interpolar.
//
// Copiado de libretro-common/audio/resampler/drivers/nearest_resampler.c,
// resampler_nearest_process (linha 34), do RetroArch 1.22.2 (submodulo
// third-party/RetroArch-patch f9e959f, RetroArch 69a4f0e). Mudou: trabalha
// direto em s16 em vez de float. O RetroArch converte s16 -> float (ganho 1),
// reamostra e volta para s16; como o nearest so copia quadros, o resultado e o
// mesmo, sem as duas conversoes. A conta da fracao continua em float, como no
// original, para pular/repetir os mesmos quadros.
//
// Licenca do arquivo original (MIT):
//
// Copyright  (C) 2010-2020 The RetroArch team
//
// ---------------------------------------------------------------------------------------
// The following license statement only applies to this file (nearest_resampler.c).
// ---------------------------------------------------------------------------------------
//
// Permission is hereby granted, free of charge,
// to any person obtaining a copy of this software and associated documentation files (the "Software"),
// to deal in the Software without restriction, including without limitation the rights to
// use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software,
// and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
// INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
// IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
// WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

#include <stdlib.h>
#include <string.h>

#include "reamostragem.h"

typedef struct {
    float fracao;
} nearest_t;

static void *nearest_criar(double razao)
{
    (void)razao;
    return calloc(1, sizeof(nearest_t)); // fracao = 0, como o original
}

static size_t nearest_processar(void *estado, const int16_t *entrada, size_t quadros, int16_t *saida, double razao)
{
    nearest_t *re = estado;
    const int16_t *ent = entrada, *fim = entrada + quadros * 2; // um quadro = L e R
    int16_t *sai = saida;
    float passo = 1.0 / razao;

    while (ent != fim) {
        while (re->fracao > 1) {
            memcpy(sai, ent, 2 * sizeof(int16_t));
            sai += 2;
            re->fracao -= passo;
        }
        re->fracao++;
        ent += 2;
    }
    return (size_t)(sai - saida) / 2;
}

static void nearest_liberar(void *estado)
{
    free(estado);
}

const reamostrador_t reamostrador_nearest = {"nearest", nearest_criar, nearest_processar, nearest_liberar};
