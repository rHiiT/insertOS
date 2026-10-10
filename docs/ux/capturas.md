# Capturas do jogo

> Decidido em 2026-10-10. As capturas de tela (MENU + R1, dentro do jogo) ficavam no cartão sem como vê-las no aparelho; só o Armazenamento as contava e apagava em bloco. Agora as Opções do jogo (Y) têm **Capturas**, que abre um visualizador em tela cheia, uma imagem por vez.

## Onde ficam e como se associam ao jogo

`/mnt/SDCARD/Screenshots/<arquivo da ROM sem extensão>_NNN.png`, 640x480 RGBA (`src/common/system/screenshot.h`). Para o PC e o simulador, a variável `INSERT_CAPTURAS` troca a pasta (a mesma que o Armazenamento já usa).

A associação é por nome exato: prefixo = arquivo da ROM sem extensão, depois `_`, só dígitos e `.png`. Assim, "Tetris" não pega `Tetris_2_001.png` (capturas do jogo "Tetris_2"). A ordem é pelo número, crescente; o visualizador abre na **mais recente** (a de maior número). Pasta ausente = 0 capturas. Código: `src/insertLauncher/capturas.c`.

## Opções do jogo (Y), reorganizadas

Com o item novo, a lista passou de 7 para 8 linhas. Para tudo caber sem rolar, a linha baixou de 44 para **36 px** (`OPCOES_LINHA`) e os itens ficaram **agrupados por intenção**, com um respiro de 8 px entre grupos (`OPCOES_GRUPO_ESPACO`), sem linhas decorativas:

| Grupo | Itens |
|---|---|
| Jogar | Jogar do início |
| Capa | Capa, Buscar capa, Posicionar arte |
| Registro | Capturas, Nota (só com nota) |
| Remover | Ocultar jogo, Apagar jogo |

A lista termina acima das horas jogadas (que podem ocupar duas linhas) e as horas, acima da barra de ações (`BASE_CY`).

O item **Capa** continua com esse rótulo: "Tipo de capa" não cabe com o valor alternável ("Tipo de capa < Automática >" passa dos 21 caracteres da coluna), e "Buscar capa" logo abaixo já separa as duas ideias (escolher a origem vs. baixar uma). A ordem antiga foi mantida; só a Capturas entrou antes da Nota.

### Estados do item Capturas

| Capturas | Aparência | Ação (barra de baixo) |
|---|---|---|
| 0 | apagado (`COR_TEXTO_DESABILITADO`), valor "nenhuma" | só **B Voltar**, como Posicionar arte sem sobra |
| 1 ou mais | texto normal, valor "5 >" | **A Ver**, **B Voltar** |

O item aparece sempre: sumir deixaria quem acabou de tirar uma captura sem saber onde procurar. A contagem é lida ao abrir as Opções.

## Visualizador

A imagem ocupa a tela inteira. Por cima, um HUD discreto, com as mesmas pílulas do resto do launcher:

- topo: pílula "< 2 de 5 >" (o "<" some na primeira, o ">" na última; o espaço fica reservado para a pílula não mudar de largura);
- base: **X Apagar**, **A Esconder** (no centro) e **B Voltar**.

| Tecla | Ação |
|---|---|
| ← / → ou L1 / R1 | Captura anterior / próxima. Para nas pontas (não é circular) |
| A | Esconde o HUD para ver a imagem limpa; A de novo mostra |
| X | Apagar (abre a confirmação) |
| B | Volta às Opções |

Com o HUD escondido não sobra dica na tela (ela taparia a imagem); A recupera, e B e as setas continuam valendo.

### Apagar

Confirmação sozinha na tela, igual à de Apagar jogo: "Apagar a captura 2 de 5?", o nome do jogo, "O jogo e os saves ficam." e, em `COR_PERIGO`, "Não dá para desfazer.". **A Apagar** (botão em `COR_PERIGO`) e **B Cancelar**; B é a saída segura, nada vem selecionado para apagar por engano. Depois de apagar, o visualizador vai para a vizinha (a seguinte; se era a última, a anterior). Apagada a última captura, volta às Opções, onde o item já mostra "nenhuma". Se o arquivo não puder ser apagado (cartão só leitura), a tela diz "Não deu para apagar.".

### Estados

| Estado | O que a tela mostra |
|---|---|
| Carregando | "Abrindo..." (um quadro antes de decodificar o PNG, para não parecer travado) |
| PNG ilegível | "Não deu para abrir a imagem." em `COR_PERIGO`, a pílula "< 2 de 5 >" e as ações X Apagar / B Voltar; as setas seguem funcionando, e dá para apagar o arquivo estragado |
| Imagem com outro tamanho | escalada para preencher a tela (o normal é 640x480) |

Uma imagem por vez na memória (1,2 MB), carregada com o `IMG_Load` do SDL_image, o mesmo das capas.

## Registro de uso

- `capturas_aberto`: `sistema`, `nome`, `total`.
- `captura_apagada`: `sistema`, `nome`, `arquivo`, `restantes`.

Falhas de PNG vão para o `imagem_falhou` já existente. (`docs/registro.md` ainda precisa das duas linhas na tabela de eventos.)

## O que só o aparelho responde

- Quanto tempo leva decodificar um PNG 640x480 no Cortex-A7 ao trocar de captura. Se passar de ~300 ms, vale pré-carregar a vizinha ou descartar o "Abrindo...".
- Se o PNG gravado pelo `screenshot.h` (RGBA, com compressão do libpng) lê em tempo aceitável e com as cores certas.
