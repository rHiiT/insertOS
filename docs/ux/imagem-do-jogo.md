# Imagem do jogo

> Decidido em 2026-10-07. Princípio: pixels "crispy", como no console original.

## Pixel perfect

Escala inteira, sem filtro, na proporção do core. Na tela de 640×480:

| Sistema | Nativo | Escala | Área do jogo (x, y, l×a) |
|---|---|---|---|
| GB / GBC | 160×144 | 3× | 80, 24, 480×432 |
| GBA | 240×160 | **2×** | 80, 80, 480×320 |
| PICO-8 | 128×128 | 3× | 128, 48, 384×384 |

O GBA não cabe em 3× (720 px > 640). Em 2× a imagem tem cerca de 53×36 mm (a tela tem ~229 ppi), perto da tela do GBA original (61×41 mm); o GB em 3× fica com 53×48 mm, pouco maior que a do Game Boy (47×43 mm).

Configuração do RetroArch, reaplicada a cada jogo pelo `force_retroarch_cfg` do `runtime.sh`: `video_scale_integer = true`, `video_smooth = false`, `video_dingux_ipu_filter_type = 2` (vizinho mais próximo), `aspect_ratio_index = 22` (proporção do core). O override do gpSP tinha `aspect_ratio_index = 23` (viewport 640×480, GBA esticado) e passou a 22.

## Tela cheia

Ajustes › Imagem do jogo (ou a página do celular) alterna **Pixel perfect** (padrão, acima) e **Tela cheia**: a imagem cresce até encostar num dos lados da tela de 640×480, mantendo a proporção do core, sem escala inteira.

| Sistema | Área na tela cheia (l×a) |
|---|---|
| GB / GBC | 533×480 (faixas de 53 px nas laterais) |
| GBA | 640×427 (faixas de 26 px em cima e embaixo) |
| PICO-8 | 480×480 |

No RetroArch: `video_scale_integer = false` e `video_dingux_ipu_filter_type = 1` (bilinear: com escala fracionária o vizinho mais próximo deixa colunas de pixels de larguras diferentes). `aspect_ratio_index = 22` continua. O launcher grava o estado `imagem<TAB>pixel|cheia` e, ao inserir o cartucho, cria `/tmp/insert_cheia` quando a tela cheia está ligada; o `force_retroarch_cfg` do `runtime.sh` lê esse marcador. A troca vale ao reabrir o cartucho.

## Bordas: fundo do launcher

As faixas que sobram em volta do jogo (nos dois modos) recebem o fundo do tema do launcher (cor + grade de pontos), em vez de preto.

- O launcher gera o fundo **uma vez, ao inserir o cartucho** (`gerar_fundo_jogo`): a capa (a mesma do cartucho) é reduzida a 8×6 cores pela média de cada área, ampliada de forma suave para 640×480 e misturada 45% com preto. Sem capa, degradê da cor do label gerado até a cor do sistema.
- O resultado vai para `/tmp/insert_fundo.png` (PNG RGBA sem compressão, ~1,2 MB na memória) com um buraco transparente exatamente na área do jogo, e `/tmp/insert_fundo.cfg`, overlay do RetroArch. Custo zero durante o jogo.
- Sem jogo (ajustes do RetroArch): o launcher apaga os dois arquivos e o `runtime.sh` aplica `input_overlay = ""`. O buraco do overlay segue a área do modo escolhido (`area_do_jogo`).

## Fundo borrado (padrão das faixas)

Só no `insertMotor`, nos dois modos (pixel perfect e tela cheia): nas faixas em volta do jogo aparece o **próprio quadro**, ampliado até cobrir a tela, borrado e escurecido (~55%), como nos reprodutores de vídeo em 16:9. Não é uma opção: é o fundo padrão. O fundo do launcher continua sendo gerado (resumo, animação de ejetar e a tela enquanto o jogo carrega) e é o que fica se faltar memória MMA para o borrado.

- **Conta** (`src/insertMotor/borrado.c`, C puro, com `teste_borrado.c`): o quadro vira uma miniatura de 80×60 (média de 3×3 amostras por ponto, escala "cobrir"), duas passadas de média 3×3 e escurecimento; a ampliação até 640×480 é linear e só nos pixels fora do jogo. No PC, o pior caso (pixel perfect do GBA) leva ~0,4 ms.
- **Frequência**: refeito a cada 6 quadros (10 Hz); o fundo não precisa dos 60 q/s.
- **No aparelho** (`tela.c`): o fundo vai para uma superfície MMA de 640×480 (duas, alternadas, porque a CPU escreve numa enquanto o MI_GFX pode ler a outra) e é copiado inteiro para a página do framebuffer a cada quadro, antes do jogo. Cada uma das 3 páginas pode ter uma versão diferente do fundo; copiar a tela toda a cada quadro evita a cintilação entre versões.
- **Medido no aparelho** (GBA, tela cheia): 59,7 q/s estáveis, CPU de ~7,4 para ~9,1 ms por quadro, `flip` de 0,2 para 1,7 ms, pior quadro igual (~28 ms).

## Não verificado no aparelho

- Se o `sdl_dingux` do Onion centraliza a escala inteira exatamente nas áreas da tabela (o overlay "Frame" de GB do Onion tem o buraco em 480×432 centrado, o que indica que sim).
- Se `video_dingux_ipu_filter_type = 2` é o vizinho mais próximo também no patch do Onion (no RetroArch upstream é).

## Capas do SteamGridDB pelo console

> Decidido em 2026-10-07. Conectar celular passou a ser sempre a rede do console (sem internet), então a busca saiu da página do celular e foi para o console, que usa o Wi-Fi de casa ligado em Ajustes. A chave da API continua sendo cadastrada pelo celular (Conectar celular, aba Ajustes) e fica em `.tmp_update/config/steamgriddb.key`.

### Um jogo: Opções (Y) › Buscar capa

O rótulo é "Buscar capa" (e não "Buscar no SteamGridDB"): a coluna das Opções tem 19 caracteres; o título da tela que abre diz "SteamGridDB".

1. **Buscando “<nome>”**, com reticências andando e **B Cancelar**. O nome vai como a página fazia: sem as tags do arquivo e com o artigo na frente ("Legend of Zelda, The - Link's Awakening" vira "The Legend of Zelda: Link's Awakening").
2. Se só um jogo volta, ou um deles tem o mesmo nome (comparação sem acento, pontuação e caixa: "Pokémon Crystal Version" = "Pokemon: Crystal Version"), vai direto às capas. Senão, **"Qual destes é “Tetris”?"**: até 5 jogos com o ano; ↑/↓ escolhe, **A Ver capas**, **B Voltar**. O SteamGridDB devolve "Tetris Ultimate" antes de qualquer Tetris de Game Boy, por isso a lista.
3. **Capas sobre o cartucho**, no layout das Opções: o cartucho com a capa à esquerda, "< 2 de 10 >" na pílula embaixo, à direita o jogo encontrado, o ano e o autor da capa. ←/→ troca; **A Usar capa**; **B Outro jogo** (volta à lista quando ela existe) ou **Voltar**. Enquanto a imagem não chega, o label fica liso e a coluna diz "Baixando a prévia..."; A nesse meio tempo aplica assim que ela chegar ("Baixando a capa...", B cancela).
4. Aplicada, a tela fecha e as Opções já mostram o cartucho novo, com a capa em **Do cartão**.

**X Digitar nome** (na lista de jogos e nas capas; nos avisos "Nada encontrado" e "Nenhuma capa quadrada" é o **A Digitar o nome**): abre o teclado na tela, o mesmo do Wi-Fi, com o nome da busca já escrito **e selecionado** (a primeira tecla substitui tudo, B apaga tudo; A digita, Y espaço, L/R trocam o tipo de tecla, **START Buscar**). Fluxo completo, estados e teclas: [busca-de-capas.md](busca-de-capas.md). Buscar refaz tudo com o texto digitado: se vier um jogo só, ou um com o mesmo nome, vai direto às capas; senão, à lista. B cancela e volta à tela de onde saiu. Só caracteres ASCII, como o teclado do Wi-Fi: o SteamGridDB acha "Pokemon" sem acento.

Capas pedidas: só as grades **Square** (1:1, 512×512 e 1024×1024), estáticas, sem conteúdo adulto, em PNG, até 20 por jogo, **em todos os sistemas**: o label do cartucho 3D é quase quadrado. Sem grade Square o aviso é "Nenhuma capa quadrada para este jogo." (com A para digitar outro nome); ícones, grades verticais e largas e heróis não são mais pedidos. No lote (Ajustes › Buscar capas) vale a primeira grade Square.

### Cartucho 3D

O **único cartucho**, igual em todos os sistemas: o modelo de Game Boy de [leafthief](https://leafthief.itch.io/gbcartridge) (crédito em `src/insertLauncher/res/cartucho-3d-CREDITO.txt`), desenhado em software por `cartucho3d.c` (o Miyoo não tem GPU 3D). `make res` no launcher converte `tools/cartucho-3d.obj` em `cartucho3d_modelo.h` e gera `res/cartucho-3d-frente.png` (a prévia da página do celular).

- **O molde é o cartucho de frente** (248 px de altura em foco, 124 como vizinho). De frente a face do label é um plano só, então o label é um retângulo exato e a capa se cola nele como antes: Opções, Posicionar arte, busca de capas e a página usam a mesma regra.
- **Sem capa**, o rebaixo do label fica no cinza do plástico (85% da cor do corpo), sem adesivo nem texto. Em Opções › Capa a escolha se chama **Sem capa** (no cartão a chave segue `gerada`).
- **Só o cartucho do centro gira** (90°/s, com balanço de inclinação e rolagem, ~30 quadros/s); os vizinhos ficam de frente. Trocar de jogo ou de sistema recomeça de frente. Depois de 20 s sem botão ele termina a volta, para de frente e o launcher volta a dormir; qualquer botão faz girar de novo. Valores em `tokens.h` (`GIRO_*`).
- **Ao jogar (A)**, o cartucho fecha a volta e para de frente (0,25 a 0,8 s) e só então desce. B nessa hora cancela e ele volta a girar.
- `INSERT_GIRO=<graus>` fixa o ângulo (capturas de teste) e desliga a animação.

### Posicionar arte

Opções (Y) › **Posicionar arte** abre quando a capa tem imagem sobrando além do label (4 px ou mais): capa 2:3 ou larga no label quase quadrado. Sem sobra (sem capa, imagem do tamanho do label), a linha continua na lista, apagada, e só B volta: sumir deixava a pessoa sem saber onde ela estava. As setas movem a arte no sentido do botão, de 5% em 5%, só no eixo em que sobra imagem (a ajuda mostra só as setas que funcionam); **X** centraliza, **A** salva, **B** cancela. A tela mostra "Horizontal 50%" e "Vertical 50%" (onde a arte está: 0% = encostada em cima ou à esquerda). A posição é por jogo e fica em `estado.txt.capas` (`<rom>\t<capa>\t<x>\t<y>`, 0 a 100, 50 = centro). Uma capa nova volta ao centro.

Para isso a capa do SteamGridDB passou a ser gravada **inteira** em `Imgs` (reduzida para ter ao menos 240 px por lado, nunca ampliada) em vez de já recortada no tamanho do label; o launcher corta ao compor o cartucho. Imagens antigas, já do tamanho do label, continuam valendo (não têm sobra).

### Todos: Ajustes › Buscar capas

Ação da biblioteca inteira, então mora nos Ajustes (nas Opções, que são de um jogo, confundiria). Ajuda do item: "Busca no SteamGridDB os jogos sem capa." Abre direto, sem confirmação: só preenche jogos sem capa, nada é sobrescrito.

- Alvos: jogos sem imagem na `Imgs` e com a capa em Automática. Pula PICO-8 (o cartucho tem o próprio label, e "celeste" traria o jogo de PC) e capas escolhidas à mão. Rodar de novo continua de onde parou.
- Para cada jogo: o melhor resultado da busca (o de mesmo nome ou, sem ele, o primeiro) e a primeira capa (a mais votada).
- Tela: à esquerda, o cartucho da última capa aplicada (antes da primeira, o do jogo da vez) com o nome; à direita "Buscando capas...", "3 de 27", barra, o jogo da vez, "2 capas aplicadas" e "1 sem capa". **B Parar** interrompe na hora (o jogo em andamento fica sem capa).
- Fim: "Pronto.", "Parado em 4 de 27." ou o erro; quantas capas foram aplicadas e até 3 jogos sem capa ("e mais 2"). Esses se resolvem um a um pelo Buscar capa das Opções. **B Voltar**.
- Sem internet, chave recusada ou outro erro de conexão param o lote: logo no primeiro jogo vira o aviso inteiro (abaixo); no meio, o resumo mostra o erro em vermelho.

### Avisos

Tela de aviso no centro (ícone, até 3 linhas, **B Voltar**), como a biblioteca vazia:

| Situação | Texto |
|---|---|
| Sem chave | "Falta a chave do SteamGridDB." / "Cadastre a chave pelo celular:" / "Conectar celular, aba Ajustes." |
| Sem internet (curl 6, 7 ou 28) | "Sem internet." / "Ligue o Wi-Fi em Ajustes." (ícone de Wi-Fi em vermelho) |
| Chave recusada (401/403) | "O SteamGridDB recusou a chave." / "Confira a chave pelo celular:" / "Conectar celular, aba Ajustes." |
| Nada encontrado | "Nada encontrado para “<nome>”." / "Tente digitar outro nome." / "Ou envie a imagem pelo celular." (**A Digitar o nome** abre o teclado) |
| Jogo sem capas no formato (404 ou lista vazia) | "Nenhuma capa neste formato." (GBA: "Nenhuma capa larga para este jogo.") / "Tente digitar outro nome." / "Ou envie a imagem pelo celular." (**A Digitar o nome**) |
| Outro erro do curl | "Não deu para falar com o SteamGridDB." / "Tente de novo daqui a pouco." |
| Biblioteca toda com capa | "Todos os jogos já têm capa." (e, com PICO-8, "Os de PICO-8 usam o label do próprio cartucho.") |

### Como funciona (`src/insertLauncher/sgdb.c`)

- **Rede sem travar a tela.** O curl do Onion (`$sysdir/bin/curl`; no PC, o do sistema) roda num processo filho com `--cacert $sysdir/etc/ssl/cacert.pem`, `--max-time 20` e `--max-filesize 8 MB`. A saída vem por um pipe sem bloqueio, lido a cada quadro; um timer de 100 ms acorda o laço enquanto o pedido corre. B mata o curl.
- **Chave fora do `ps`.** A chave vai pela entrada padrão (`-K -`, uma linha `header = "Authorization: Bearer …"`), nunca na linha de comando. Só passa chave com letras, números, `-` e `_`. Imagens só do CDN do SteamGridDB (`cdn2.steamgriddb.com`), sem chave.
- **JSON** pelo cJSON do repositório (`include/cjson`).
- **Só PNG.** O SDL_image do aparelho (`miyoo/lib`) não abre JPEG ("JPEG images are not supported"), e as miniaturas do CDN são quase sempre JPEG. Por isso a prévia é a própria imagem PNG (1024 px pesa ~1,3 MB) e aplicar não baixa de novo. Jogos que só têm capa em JPEG ficam sem capa.
- **Gravação.** A imagem inteira, reduzida (média de cada área) para ter ao menos 240 px por lado; o launcher corta no tamanho do label do cartucho em uso (168×160 no GB/GBC, 192×96 no GBA, 128×128 no PICO-8, 120×180 no insert), na posição de Posicionar arte. Partes transparentes ficam sobre preto. Vai para `<pasta da ROM>/Imgs/<nome do arquivo>.png` (a pasta é criada se faltar), por um `.tmp` e `rename`, seguido de `sync`. Depois o cache do carrossel é esvaziado.
- **Teste sem internet nem chave:** `tools/simulador/sgdb_falso.py` (ver `tools/simulador/README.md`), apontado por `INSERT_SGDB_BASE` e `INSERT_SGDB_CDN`.

### Só no aparelho

- Velocidade do Wi-Fi do Miyoo com prévias de ~1,3 MB e o tempo de decodificar um PNG de 1024 px no Cortex-A7.
- Se o curl do Onion e o `cacert.pem` do cartão validam o certificado atual de `www.steamgriddb.com` e `cdn2.steamgriddb.com`.
