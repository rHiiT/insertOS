// Fundo borrado: o proprio quadro do jogo, ampliado ate cobrir a tela, borrado e
// escurecido, desenhado atras do jogo nas faixas que ele nao ocupa (a ideia dos
// reprodutores de video em 16:9). Em C puro, sem SDL nem MI_GFX: o aparelho e o PC
// usam a mesma conta (tela.c) e ela tem teste (teste_borrado.c).
//
// O custo cai com a resolucao: o quadro vira uma miniatura de 80x60, borrada na
// CPU (barato), e a ampliacao suave ate 640x480 e linear e so nas faixas.
#ifndef INSERT_MOTOR_BORRADO_H
#define INSERT_MOTOR_BORRADO_H

#include <stdint.h>

#define BORRADO_L 80
#define BORRADO_A 60

// Faixa (retangulo) onde o jogo aparece: fica sem pintar.
typedef struct {
    int x, y, w, h;
} borrado_rect_t;

// quadro: pixels 0x00RRGGBB, `pitch_px` pixels por linha. saida: 640x480 pixels
// 0x00RRGGBB, `saida_pitch_px` por linha; so os pixels fora de `jogo` sao escritos.
void borrado_gerar(const uint32_t *quadro, int largura, int altura, int pitch_px, uint32_t *saida, int saida_pitch_px,
                   borrado_rect_t jogo);

#endif // INSERT_MOTOR_BORRADO_H
