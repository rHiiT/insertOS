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
- **Frequência**: refeito a cada 4 quadros (15 Hz); o fundo não precisa dos 60 q/s.
- **No aparelho** (`tela.c`): o fundo vai para uma superfície MMA de 640×480 (duas, alternadas, porque a CPU escreve numa enquanto o MI_GFX pode ler a outra) e é copiado inteiro para a página do framebuffer a cada quadro, antes do jogo. Cada uma das 3 páginas pode ter uma versão diferente do fundo; copiar a tela toda a cada quadro evita a cintilação entre versões.
- **Medido no aparelho** (GBA, tela cheia): 59,7 q/s estáveis, CPU de ~7,4 para ~9,1 ms por quadro, `flip` de 0,2 para 1,7 ms, pior quadro igual (~28 ms).
