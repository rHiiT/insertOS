// Tokens do sistema visual (docs/ui/tokens.md). Nenhum valor visual solto no codigo.
#ifndef ORANGE_TOKENS_H__
#define ORANGE_TOKENS_H__

// cor: primitivos, escala zinc (mesma do shadcn/ui), 0xRRGGBB
#define ZINC_950 0x09090B
#define ZINC_925 0x0F0F11
#define ZINC_900 0x18181B
#define ZINC_800 0x27272A
#define ZINC_700 0x3F3F46
#define ZINC_400 0xA1A1AA
#define ZINC_50 0xFAFAFA
#define PRETO 0x000000

// cor: identidade de cada sistema (sublinhado da aba ativa)
#define COR_SYS_GB 0x9BBC0F
#define COR_SYS_GBC 0x1FB5AC
#define COR_SYS_GBA 0x7B6CF0
#define COR_SYS_PICO8 0xFF77A8

// cor: semanticos. O codigo usa so estes; trocar de paleta e mudar o lado direito.
#define COR_FUNDO ZINC_950              // background
#define COR_SUPERFICIE ZINC_925         // card: barras de abas e de legenda
#define COR_BORDA ZINC_800              // border: separa as barras do fundo
#define COR_TEXTO ZINC_50               // foreground
#define COR_TEXTO_SECUNDARIO ZINC_400   // muted-foreground: abas inativas, contagem
#define COR_TEXTO_DESABILITADO ZINC_700 // input: dicas L1/R1
#define COR_ACAO ZINC_50                // primary: botao da acao principal
#define COR_ACAO_TEXTO ZINC_900         // primary-foreground
#define COR_LABEL_TEXTO_ESCURO ZINC_950 // texto do label gerado sobre cor clara
#define COR_LABEL_TEXTO_CLARO ZINC_50   // texto do label gerado sobre cor escura
#define COR_SOMBRA PRETO                // sombra dura do cartucho em foco

// tipo: Departure Mono so e nitida em multiplos de 11 px
#define TIPO_BODY 22
#define TIPO_TITLE 33
#define TIPO_DISPLAY 66

// espaco: base 4 px
#define ESPACO_1 4
#define ESPACO_2 8
#define ESPACO_4 16
#define ESPACO_8 32

// borda: 2 px, um pixel da fonte em 22 px
#define BORDA 2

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
