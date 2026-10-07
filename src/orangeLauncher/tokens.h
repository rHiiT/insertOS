// Tokens do sistema visual (docs/ui/tokens.md). Nenhum valor visual solto no codigo.
#ifndef ORANGE_TOKENS_H__
#define ORANGE_TOKENS_H__

// cor: primitivos, escala zinc e status (shadcn/ui e Tailwind, MIT), 0xRRGGBB
#define BRANCO 0xFFFFFF
#define ZINC_50 0xFAFAFA
#define ZINC_100 0xF4F4F5
#define ZINC_200 0xE4E4E7
#define ZINC_300 0xD4D4D8
#define ZINC_400 0xA1A1AA
#define ZINC_500 0x71717A
#define ZINC_700 0x3F3F46
#define ZINC_800 0x27272A
#define ZINC_900 0x18181B
#define ZINC_925 0x0F0F11
#define ZINC_950 0x09090B
#define PRETO 0x000000
#define VERDE_400 0x4ADE80
#define VERDE_600 0x16A34A
#define AMBAR_400 0xFBBF24
#define AMBAR_600 0xD97706
#define VERMELHO_400 0xF87171
#define VERMELHO_600 0xDC2626

// cor: identidade de cada sistema (sublinhado da aba ativa), igual nos dois temas
#define COR_SYS_GB 0x9BBC0F
#define COR_SYS_GBC 0x1FB5AC
#define COR_SYS_GBA 0x7B6CF0
#define COR_SYS_PICO8 0xFF77A8

// cor: temas. Mesmos papeis, valores diferentes, como os blocos light/dark do shadcn.
typedef struct {
    const char *chave, *rotulo;
    unsigned int fundo;              // background
    unsigned int superficie;         // card: barras de abas e de legenda
    unsigned int borda;              // border: separa as barras do fundo
    unsigned int destaque;           // accent: item selecionado em lista
    unsigned int texto;              // foreground
    unsigned int texto_secundario;   // muted-foreground: abas inativas, contagem
    unsigned int texto_desabilitado; // input: dicas L1/R1
    unsigned int acao;               // primary: botao da acao principal
    unsigned int acao_texto;         // primary-foreground
    unsigned int sombra;             // sombra dura do cartucho em foco
    unsigned int sucesso, aviso, perigo;
} tema_t;

static const tema_t TEMA_ESCURO = {
    "escuro",
    "Escuro",
    ZINC_950,
    ZINC_925,
    ZINC_800,
    ZINC_800,
    ZINC_50,
    ZINC_400,
    ZINC_700,
    ZINC_50,
    ZINC_900,
    PRETO,
    VERDE_400,
    AMBAR_400,
    VERMELHO_400,
};

static const tema_t TEMA_CLARO = {
    "claro",
    "Claro",
    BRANCO,
    BRANCO,
    ZINC_200,
    ZINC_100,
    ZINC_950,
    ZINC_500,
    ZINC_300,
    ZINC_900,
    ZINC_50,
    ZINC_300,
    VERDE_600,
    AMBAR_600,
    VERMELHO_600,
};

static const tema_t *tema = &TEMA_ESCURO; // escuro e o padrao

// cor: semanticos. O codigo usa so estes; resolvem para o tema ativo.
#define COR_FUNDO (tema->fundo)
#define COR_SUPERFICIE (tema->superficie)
#define COR_BORDA (tema->borda)
#define COR_DESTAQUE (tema->destaque)
#define COR_TEXTO (tema->texto)
#define COR_TEXTO_SECUNDARIO (tema->texto_secundario)
#define COR_TEXTO_DESABILITADO (tema->texto_desabilitado)
#define COR_ACAO (tema->acao)
#define COR_ACAO_TEXTO (tema->acao_texto)
#define COR_SOMBRA (tema->sombra)
#define COR_SUCESSO (tema->sucesso)
#define COR_AVISO (tema->aviso)
#define COR_PERIGO (tema->perigo)

// O label gerado tem cor propria (do nome do jogo), entao o texto dele nao muda com o tema
#define COR_LABEL_TEXTO_ESCURO ZINC_950
#define COR_LABEL_TEXTO_CLARO ZINC_50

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
#define AJUSTES_LINHA 48 // altura de cada item da lista de Ajustes
#define CARTUCHO_CY 200
#define CARROSSEL_PASSO 224
#define TITULO_Y 332
#define TITULO_ENTRELINHA 36

// profundidade
#define SOMBRA_DESLOC 8
// vizinhos se misturam 55% com o fundo: recuam nos dois temas
#define VIZINHO_MISTURA 0.55

// movimento (ms)
#define MOVIMENTO_FAST 120
#define MOVIMENTO_BASE 200
#define MOVIMENTO_INSERT 300
#define LETRA_DURACAO 500
#define LETRA_FUNDO 96 // quadrado atras da letra do salto (66 px + folga)

// bateria (barra superior)
#define BATERIA_ALERTA 10      // abaixo disso: icone de alerta e cor de perigo
#define BATERIA_RELEITURA 5000 // ms entre leituras de /tmp/percBat

#endif // ORANGE_TOKENS_H__
