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

Ajustes › Imagem do jogo (ou MENU + A, ou a página do celular) alterna **Pixel perfect** (padrão, acima) e **Tela cheia**: a imagem cresce até encostar num dos lados da tela de 640×480, mantendo a proporção do core, sem escala inteira.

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

Desfoque ao vivo (fundo acompanhando a cena) exigiria mexer no driver de vídeo do RetroArch ou um frontend próprio; fica para o marco do motor próprio.

## Não verificado no aparelho

- Se o `sdl_dingux` do Onion centraliza a escala inteira exatamente nas áreas da tabela (o overlay "Frame" de GB do Onion tem o buraco em 480×432 centrado, o que indica que sim).
- Se `video_dingux_ipu_filter_type = 2` é o vizinho mais próximo também no patch do Onion (no RetroArch upstream é).

## Capas do SteamGridDB pelo console

> Decidido em 2026-10-07. Conectar celular passou a ser sempre a rede do console (sem internet), então a busca saiu da página do celular e foi para o console, que usa o Wi-Fi de casa ligado em Ajustes. A chave da API continua sendo cadastrada pelo celular (Conectar celular, aba Ajustes) e fica em `.tmp_update/config/steamgriddb.key`.

### Um jogo: Opções (Y) › Buscar capa

O rótulo é "Buscar capa" (e não "Buscar no SteamGridDB"): a coluna das Opções tem 19 caracteres; o título da tela que abre diz "SteamGridDB".

1. **Buscando “<nome>”**, com reticências andando e **B Cancelar**. O nome vai como a página fazia: sem as tags do arquivo e com o artigo na frente ("Legend of Zelda, The - Link's Awakening" vira "The Legend of Zelda: Link's Awakening").
2. Se só um jogo volta, ou um deles tem o mesmo nome (comparação sem acento, pontuação e caixa: "Pokémon Crystal Version" = "Pokemon: Crystal Version"), vai direto às capas. Senão, **"Qual destes é “Tetris”?"**: até 5 jogos com o ano; ↑/↓ escolhe, **A Ver capas**, **B Voltar**. O SteamGridDB devolve "Tetris Ultimate" antes de qualquer Tetris de Game Boy, por isso a lista.
3. **Capas sobre o cartucho**, no layout das Opções: o cartucho com a capa à esquerda, "< 2 de 10 >" na pílula embaixo, à direita o jogo encontrado, o ano e o autor da capa. ←/→ troca; **A Usar esta capa**; **B Outro jogo** (volta à lista quando ela existe) ou **Voltar**. Enquanto a imagem não chega, o label fica liso e a coluna diz "Baixando a prévia..."; A nesse meio tempo aplica assim que ela chegar ("Baixando a capa...", B cancela).
4. Aplicada, a tela fecha e as Opções já mostram o cartucho novo, com a capa em **Do cartão**.

Capas pedidas: as estáticas, sem conteúdo adulto, em PNG. Quadradas (512×512 e 1024×1024) no GB, GBC e PICO-8; largas (460×215 e 920×430, quase 2:1 como o label) no GBA. Até 20 por jogo.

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
| Nada encontrado | "Nada encontrado para “<nome>”." / "Envie uma imagem pelo celular," / "em Conectar celular." |
| Jogo sem capas no formato (404 ou lista vazia) | "Nenhuma capa neste formato." / "Este jogo não tem capas quadradas" (largas, no GBA) / "em PNG no SteamGridDB." |
| Outro erro do curl | "Não deu para falar com o SteamGridDB." / "Tente de novo daqui a pouco." |
| Biblioteca toda com capa | "Todos os jogos já têm capa." (e, com PICO-8, "Os de PICO-8 usam o label do próprio cartucho.") |

### Como funciona (`src/insertLauncher/sgdb.c`)

- **Rede sem travar a tela.** O curl do Onion (`$sysdir/bin/curl`; no PC, o do sistema) roda num processo filho com `--cacert $sysdir/etc/ssl/cacert.pem`, `--max-time 20` e `--max-filesize 8 MB`. A saída vem por um pipe sem bloqueio, lido a cada quadro; um timer de 100 ms acorda o laço enquanto o pedido corre. B mata o curl.
- **Chave fora do `ps`.** A chave vai pela entrada padrão (`-K -`, uma linha `header = "Authorization: Bearer …"`), nunca na linha de comando. Só passa chave com letras, números, `-` e `_`. Imagens só do CDN do SteamGridDB (`cdn2.steamgriddb.com`), sem chave.
- **JSON** pelo cJSON do repositório (`include/cjson`).
- **Só PNG.** O SDL_image do aparelho (`miyoo/lib`) não abre JPEG ("JPEG images are not supported"), e as miniaturas do CDN são quase sempre JPEG. Por isso a prévia é a própria imagem PNG (1024 px pesa ~1,3 MB) e aplicar não baixa de novo. Jogos que só têm capa em JPEG ficam sem capa.
- **Gravação.** A imagem é recortada pelo centro e reduzida (média de cada área) ao tamanho do label do cartucho em foco (168×160 no GB/GBC, 192×96 no GBA, 128×128 no PICO-8): é exatamente o que o launcher mostra. Partes transparentes ficam sobre preto. Vai para `<pasta da ROM>/Imgs/<nome do arquivo>.png` (a pasta é criada se faltar), por um `.tmp` e `rename`, seguido de `sync`. Depois o cache do carrossel é esvaziado.
- **Teste sem internet nem chave:** `tools/simulador/sgdb_falso.py` (ver `tools/simulador/README.md`), apontado por `INSERT_SGDB_BASE` e `INSERT_SGDB_CDN`.

### Só no aparelho

- Velocidade do Wi-Fi do Miyoo com prévias de ~1,3 MB e o tempo de decodificar um PNG de 1024 px no Cortex-A7.
- Se o curl do Onion e o `cacert.pem` do cartão validam o certificado atual de `www.steamgriddb.com` e `cdn2.steamgriddb.com`.
