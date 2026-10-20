// Cartucho em 3D desenhado em software (o Miyoo Mini Plus nao tem GPU 3D).
// Rasterizador pequeno: projecao em perspectiva, textura com correcao de
// perspectiva e amostra do pixel mais proximo (pixel art nitido), luz por face
// e z-buffer. A malha vem de cartucho3d_modelo.h; a area do label da textura
// e trocada pela capa do jogo, amostrada na resolucao da propria capa.
#ifndef INSERT_CARTUCHO3D_H
#define INSERT_CARTUCHO3D_H

#include <stdbool.h>

#include <SDL/SDL.h>

// Rotacao em graus: giro (eixo vertical), inclinacao (eixo horizontal) e rolagem
// (eixo da camera). Tudo zero: cartucho de frente.
typedef struct {
    float giro, inclinacao, rolagem;
} pose3d_t;

// Textura do modelo (res/cartucho-3d.png). Falso se faltar: o estilo 3D some.
bool c3d_carregar(const char *res);
bool c3d_disponivel(void);

// Cor do rebaixo do label sem capa: o plastico do cartucho, um pouco mais
// escuro (0xRRGGBB). O cartucho parece sem adesivo.
Uint32 c3d_cor_sem_label(void);

// Largura do cartucho de frente para uma `altura` em pixels.
int c3d_largura(int altura);

// Desenha em `dst` (32 bits) centrado em (cx, cy), com `altura` px de cartucho
// de frente. `label`: imagem do label (capa ou label gerado), esticada na area
// do label; NULL deixa o label da textura. `solido` != 0 pinta tudo numa cor
// (0xRRGGBB | 0x1000000), para a sombra. Em superficie com alfa, o pixel
// desenhado sai opaco e o resto fica como estava. `label_rect`, se dado,
// recebe a caixa dos pixels do label desenhados (vazia se nenhum).
void c3d_desenhar(SDL_Surface *dst, int cx, int cy, int altura, pose3d_t pose, SDL_Surface *label, Uint32 solido,
                  SDL_Rect *label_rect);

#define C3D_SOLIDO(rgb) (0x1000000u | (rgb))

#endif
