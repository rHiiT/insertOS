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

## Bordas: desfoque estático

As bordas que sobram em volta do jogo recebem um fundo desfocado com as cores da capa, em vez de preto (Ajustes › Bordas do jogo: Desfoque, padrão, ou Pretas).

- O launcher gera o fundo **uma vez, ao inserir o cartucho** (`gerar_fundo_jogo`): a capa (a mesma do cartucho) é reduzida a 8×6 cores pela média de cada área, ampliada de forma suave para 640×480 e misturada 45% com preto. Sem capa, degradê da cor do label gerado até a cor do sistema.
- O resultado vai para `/tmp/orange_fundo.png` (PNG RGBA sem compressão, ~1,2 MB na memória) com um buraco transparente exatamente na área do jogo, e `/tmp/orange_fundo.cfg`, overlay do RetroArch. Custo zero durante o jogo.
- Bordas pretas: o launcher apaga os dois arquivos e o `runtime.sh` aplica `input_overlay = ""`.

Desfoque ao vivo (fundo acompanhando a cena) exigiria mexer no driver de vídeo do RetroArch ou um frontend próprio; fica para o marco do motor próprio.

## Não verificado no aparelho

- Se o `sdl_dingux` do Onion centraliza a escala inteira exatamente nas áreas da tabela (o overlay "Frame" de GB do Onion tem o buraco em 480×432 centrado, o que indica que sim).
- Se `video_dingux_ipu_filter_type = 2` é o vizinho mais próximo também no patch do Onion (no RetroArch upstream é).
