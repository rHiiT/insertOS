// Tokens do sistema visual (docs/ui/tokens.md). Nenhum valor visual solto no codigo.
#ifndef ORANGE_TOKENS_H__
#define ORANGE_TOKENS_H__

// cor: primitivos (0xRRGGBB)
#define COR_NEUTRAL_950 0x161210
#define COR_NEUTRAL_900 0x241D19
#define COR_NEUTRAL_600 0x5E5249
#define COR_NEUTRAL_400 0xA89A8C
#define COR_NEUTRAL_100 0xF3E9DD
#define COR_ORANGE_500 0xFF8A1F
#define COR_SYS_GB 0x9BBC0F
#define COR_SYS_GBC 0x1FB5AC
#define COR_SYS_GBA 0x7B6CF0
#define COR_SYS_PICO8 0xFF77A8
#define COR_SOMBRA 0x0B0908

// tipo: Departure Mono so e nitida em multiplos de 11 px
#define TIPO_BODY 22
#define TIPO_TITLE 33
#define TIPO_DISPLAY 66

// espaco: base 4 px
#define ESPACO_1 4
#define ESPACO_2 8
#define ESPACO_4 16

// grade da tela 640x480
#define BARRA_TOPO 48
#define BARRA_BASE 44
#define CARTUCHO_CY 200
#define CARROSSEL_PASSO 224
#define TITULO_Y 332
#define TITULO_ENTRELINHA 36

// profundidade
#define SOMBRA_DESLOC 8
#define VIZINHO_BRILHO 0.45

// movimento (ms)
#define MOVIMENTO_FAST 120
#define MOVIMENTO_BASE 200
#define MOVIMENTO_INSERT 300
#define LETRA_DURACAO 500
#define LETRA_FUNDO 96 // quadrado atras da letra do salto (66 px + folga)

#endif // ORANGE_TOKENS_H__
