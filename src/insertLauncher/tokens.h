// Tokens do sistema visual (docs/ui/tokens.md). Nenhum valor visual solto no codigo.
#ifndef INSERT_TOKENS_H__
#define INSERT_TOKENS_H__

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
    unsigned int destaque;           // accent: faixa do item selecionado em lista
    unsigned int foco;               // ring: contorno da faixa, >= 3:1 contra o fundo (WCAG 1.4.11)
    unsigned int texto;              // foreground
    unsigned int texto_secundario;   // muted-foreground: abas inativas, contagem
    unsigned int texto_desabilitado; // input: dicas L1/R1
    unsigned int acao;               // primary: botao da acao principal
    unsigned int acao_texto;         // primary-foreground
    unsigned int sombra;             // sombra dura do cartucho em foco
    unsigned int sucesso, aviso, perigo;
} tema_t;

// O escuro espelha o claro: mesmo peso visual, valores invertidos (a sombra e
// zinc-700 no escuro como e zinc-300 no claro; preta, ela sumia no fundo).
static const tema_t TEMA_ESCURO = {
    .chave = "escuro",
    .rotulo = "Escuro",
    .fundo = ZINC_950,
    .superficie = ZINC_925,
    .borda = ZINC_800,
    .destaque = ZINC_800,
    .foco = ZINC_400, // 7,8:1 sobre o fundo (a faixa zinc-800 sozinha da 1,3:1)
    .texto = ZINC_50,
    .texto_secundario = ZINC_400,
    .texto_desabilitado = ZINC_700,
    .acao = ZINC_50,
    .acao_texto = ZINC_900,
    .sombra = ZINC_700,
    .sucesso = VERDE_400,
    .aviso = AMBAR_400,
    .perigo = VERMELHO_400,
};

static const tema_t TEMA_CLARO = {
    .chave = "claro",
    .rotulo = "Claro",
    .fundo = BRANCO,
    .superficie = BRANCO,
    .borda = ZINC_200,
    .destaque = ZINC_100,
    .foco = ZINC_500, // 4,8:1 sobre o fundo (a faixa zinc-100 sozinha da 1,1:1)
    .texto = ZINC_950,
    .texto_secundario = ZINC_500,
    .texto_desabilitado = ZINC_300,
    .acao = ZINC_900,
    .acao_texto = ZINC_50,
    .sombra = ZINC_300,
    .sucesso = VERDE_600,
    .aviso = AMBAR_600,
    .perigo = VERMELHO_600,
};

extern const tema_t *tema; // definido em insertLauncher.c (escuro e o padrao)

// cor: semanticos. O codigo usa so estes; resolvem para o tema ativo.
#define COR_FUNDO (tema->fundo)
#define COR_SUPERFICIE (tema->superficie)
#define COR_BORDA (tema->borda)
#define COR_DESTAQUE (tema->destaque)
#define COR_FOCO (tema->foco)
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
#define TIPO_DISPLAY 66

// espaco: base 4 px
#define ESPACO_1 4
#define ESPACO_2 8
#define ESPACO_4 16
#define ESPACO_8 32

// borda: 2 px, um pixel da fonte em 22 px
#define BORDA 2

// grade da tela 640x480 (visual v2: pilulas flutuantes, sem barras)
#define MARGEM 12              // das pilulas ate a borda da tela
#define TOPO_CY 26             // centro das pilulas do topo (relogio, sistema, bateria)
#define BASE_CY 452            // centro das pilulas de acao
#define CARTUCHO_CY 196        // centro do cartucho em foco (4x)
#define NOME_CY 356            // centro da pilula com o nome do jogo
#define CARROSSEL_PASSO 248    // distancia entre cartuchos (vizinhos em x = 72 e 568)
#define AJUSTES_TOPO 64        // primeira linha da lista de Ajustes
#define AJUSTES_LINHA 44       // altura de uma linha de lista (Opcoes, Wi-Fi, confirmacoes)
#define AJUSTES_ITEM 32        // item do menu de Ajustes: 9 itens, separados por ESPACO_1, + ajuda cabem acima das acoes
#define AJUDA_LINHA 26         // linha de ajuda sob o item selecionado nos Ajustes
#define OPCOES_LINHA 36        // linha da lista de Opcoes do jogo (8 itens + horas jogadas cabem acima das acoes)
#define OPCOES_GRUPO_ESPACO 8  // respiro entre grupos de intencao (jogar | capa | registro | remover)
#define OPCOES_CARTUCHO_CX 166 // Opcoes do jogo: cartucho a esquerda...
#define OPCOES_LISTA_X 330     // ...e lista a direita
#define GRADE_PASSO 16         // grade de pontos do fundo
#define GRADE_PONTO 2

// Nota do jogo (jogo_info.c): nome do jogo, texto e barra de rolagem
#define NOTA_TITULO_CY 66 // nome do jogo, em cor secundaria
#define NOTA_TOPO 88      // primeira linha do texto
#define NOTA_LINHA 28     // 22 px + respiro
#define NOTA_LINHAS 11    // linhas na tela, acima das acoes
#define NOTA_BARRA 4      // largura da barra de rolagem

// pilulas e botoes
#define PILULA_ALTURA 34
#define PILULA_PADDING 12 // entre a borda da pilula e o primeiro/ultimo item
#define PILULA_ESPACO 8   // entre itens dentro da pilula
#define CANTO 2           // canto cortado: 1 pixel da fonte em 22 px
#define BOTAO_TAM 22      // circulo ABXY e retangulo L/R

// capas
#define PICO8_LABEL 128 // label nativo do PICO-8; a janela do cartucho tem o mesmo tamanho

// profundidade
#define SOMBRA_DESLOC 8
// vizinhos desbotam para o fundo rumo a borda da tela (degrade horizontal)
#define VIZINHO_MISTURA_MIN 0.25 // lado do foco
#define VIZINHO_MISTURA_MAX 0.90 // lado da borda

// movimento (ms)
#define MOVIMENTO_FAST 120
#define MOVIMENTO_BASE 200
#define MOVIMENTO_INSERT 300
#define LETRA_DURACAO 500
#define LETRA_FUNDO 96 // quadrado atras da letra do salto (66 px + folga)

// cartucho 3D (estilo "3D" em Ajustes > Cartuchos): so o do centro gira
#define CARTUCHO_3D_ALTURA 248 // px do cartucho de frente em foco (o vizinho, metade)
#define GIRO_VELOCIDADE 90     // graus por segundo: uma volta a cada 4 s
#define GIRO_ACELERACAO 600    // ms para sair de frente e chegar na velocidade
#define GIRO_TEMPO 20000       // ms sem botao ate terminar a volta e parar de frente
#define GIRO_INCLINACAO 10     // graus de balanco para frente e para tras durante a volta
#define GIRO_ROLAGEM 6         // graus de balanco para os lados
#define GIRO_QUADRO 33         // ms por quadro so com o giro na tela (~30 qps, poupa bateria)
#define GIRO_ALINHAR_MIN 250   // ms: ao inserir, o giro fecha a volta em 250 ms + 1,5 ms por grau
#define GIRO_ALINHAR_GRAU 1.5

// Conectar celular: QR de ate 200 px por coluna (metade da tela cada)
#define CONECTAR_LEITURA 250     // ms entre leituras dos arquivos de status
#define CONECTAR_TITULO_CY 76    // "1. Entre na rede" / "2. Abra a pagina"
#define CONECTAR_QR_Y 96         // topo dos codigos
#define CONECTAR_QR_LADO 200     // lado maximo de cada codigo, com a margem
#define CONECTAR_LINHA1_CY 320   // rede / endereco, abaixo do codigo
#define CONECTAR_LINHA2_CY 348   // senha / PIN
#define CONECTAR_EVENTO_CY 396   // o que o celular fez por ultimo
#define CONECTAR_EVENTO_ALTO 388 // com o resumo do que mudou, o evento sobe...
#define CONECTAR_RESUMO_CY 416   // ...e o resumo fica embaixo
#define QR_MARGEM 2              // modulos claros em volta do codigo (o fundo branco completa)

// Telas de aviso no centro (biblioteca vazia, espera e erros): icone e ate 3 linhas
#define AVISO_ICONE_CY 170
#define AVISO_LINHA1_CY 230
#define AVISO_LINHA2_CY 270
#define AVISO_LINHA3_CY 300

// SteamGridDB (sgdb.c): busca de capas pelo console
#define SGDB_LEITURA 100     // ms entre leituras do curl enquanto um pedido corre
#define SGDB_LISTA_TOPO 100  // primeira linha da lista de jogos encontrados (abaixo da pergunta)
#define SGDB_LISTA_MAX 5     // jogos na lista: cabem com folga acima das acoes
#define SGDB_COLUNA_LINHA 30 // entre linhas de texto na coluna da direita (22 px + respiro)

// Controles: tabela de atalhos em duas colunas (a da direita tem os rotulos longos)
#define CONTROLES_TOPO 64
#define CONTROLES_LINHA 36
#define CONTROLES_COL1_X 20
#define CONTROLES_COL2_X 276
#define TECLA_FOLGA 4 // entre o nome e a borda da tecla com nome (L1, MENU, POWER)

// Tela de atalhos do MENU segurado (atalhos.c)
#define ATALHOS_SEGURAR 600 // ms com o MENU sozinho ate abrir; o keymon usa o mesmo no jogo

// Menu rapido (menu_rapido.c, MENU + A): painel a direita por cima da tela,
// como o do Steam Deck. 25 caracteres de 14 px por linha.
#define MR_LARGURA 360
#define MR_TOPO 64              // primeiro item, abaixo da bateria (TOPO_CY)
#define MR_ITEM 56              // item de duas linhas: rotulo em cima, valor ou barra embaixo
#define MR_LINHA1 16            // centro do rotulo, a partir do topo do item
#define MR_LINHA2 40            // centro do valor
#define MR_BARRA_ALTURA 12      // segmentos de brilho e volume
#define MR_BARRA_ESPACO 2       // entre os segmentos
#define MR_CARGA_RELEITURA 5000 // ms entre consultas de "carregando" (abre um processo no aparelho)

// Mapa dos controles ao inserir o cartucho (controles_jogo.c): mesma tabela,
// some sozinho depois da contagem ou com A
#define CONTROLES_JOGO_TEMPO 2000 // ms ate o jogo abrir sozinho
#define CONTROLES_JOGO_BARRA 160  // largura da barra da contagem, entre as acoes
#define CONTROLES_JOGO_COL2_X 320 // a coluna da esquerda tem "SELECT → Select", mais larga que a dos atalhos

// Wi-Fi: interruptor na linha de Ajustes (AJUSTES_TOPO), estado, e a lista de redes
#define WIFI_LEITURA 250    // ms entre leituras do status do script
#define WIFI_ESTADO 5000    // ms entre releituras do estado real com a tela parada
#define WIFI_STATUS_CY 136  // "Conectado a Casa", "Senha errada"...
#define WIFI_SECAO_CY 176   // "Redes ao alcance" e o X Atualizar
#define WIFI_LISTA_TOPO 200 // primeira rede
#define WIFI_LINHA 40       // altura de cada rede (5 cabem acima das acoes)
#define WIFI_LINHAS_VISIVEIS 5
#define WIFI_PAINEL_Y 140 // confirmacao de esquecer: painel como o de apagar jogo
#define WIFI_PAINEL_H 200

// Teclado na tela: 10 colunas, 4 fileiras de caracteres e 1 de teclas especiais
#define TECLADO_ROTULO_CY 72 // "Senha de Casa" (ou o aviso, em COR_PERIGO)
#define TECLADO_CAMPO_Y 88   // campo com o texto digitado
#define TECLADO_CAMPO_ALTURA 48
#define TECLADO_CAMADAS_CY 160 // [L] abc ABC #+= [R]
#define TECLADO_TOPO 188       // primeira fileira de teclas
#define TECLA_LARGURA 56       // 10 x 56 + 9 x 4 = 596 px, centrado
#define TECLA_ALTURA 44
#define TECLA_ESPACO 4
#define TECLADO_REPETICAO 350 // ms: B mais perto que isso do anterior e repeticao (segurado), nao volta

// bateria (barra superior)
#define BATERIA_ALERTA 10      // abaixo disso: icone de alerta e cor de perigo
#define BATERIA_RELEITURA 5000 // ms entre leituras de /tmp/percBat

#endif // INSERT_TOKENS_H__
