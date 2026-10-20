# Marca do insertOS nas telas do sistema

> 2026-10-07. Troca a apresentação do Onion no boot, no desligar, no carregamento e na instalação pela identidade do launcher ([tokens.md](tokens.md)). Antes e depois: [`telas/marca-antes-depois.png`](telas/marca-antes-depois.png).

## A marca

**O cartucho de Game Boy do launcher**, o gesto de "inserir o cartucho" que dá nome ao sistema, e a palavra `insertOS` em Departure Mono ("insert" em `COR_TEXTO`, "OS" em `COR_TEXTO_SECUNDARIO`). A marca usa só a paleta zinc dos [tokens](tokens.md): label do cartucho em zinc-900 (`#18181B`) com "OS" em zinc-50 (`#FAFAFA`), as cores das ações do tema escuro invertidas. Não há cor de marca fora da paleta.

> 2026-10-08: o projeto se chamava OrangeOS, com o label do cartucho laranja (`#F97316`); com o nome novo, o laranja saiu.

O fundo é o do launcher (tema escuro, grade de pontos de 2 px a cada 16 px). Texto em 22 px (`TIPO_BODY`), palavra da marca em 44 px, label em 66 px; ícones Lucide de 24 px ampliados 2× por vizinho, como no launcher.

## Gerador

Tudo sai de `tools/marca/gerar_marca.py` (Pillow, sem rede):

```sh
make with-dev CMD="python3 -I tools/marca/gerar_marca.py"
```

Cada arquivo sai no tamanho e no modo de cor do original que substitui (640×480, RGB ou RGBA, conforme a tabela `SAIDAS` do script). Ícones novos: incluir em `tools/marca/gerar_icones_marca.py` e rodar no PC (precisa de rede e `rsvg-convert`); as máscaras ficam versionadas em `tools/marca/icones/`.

| Arquivo | Quem mostra | O que mudou |
|---|---|---|
| `src/bootScreen/res/bootScreen_fundo.png` | `bootScreen Boot` (ligando) | a marca sem o cartucho: o bootScreen desenha por cima o cartucho 3D girando (ver abaixo); versão em Departure Mono 22 px |
| `src/bootScreen/res/bootScreen.png` | `bootScreen Boot` sem a textura do cartucho 3D | marca parada, com o cartucho de GB; versão e mensagens de rede em Departure Mono 22 px (`theme/render/bootScreen.h`) |
| `src/bootScreen/res/Screen_Off.png` | `bootScreen End` | "Desligando…"; a bateria por cima é a pílula do topo do launcher, desenhada em `theme/render/bootScreen.h` com os ícones de `res/icones` |
| `src/bootScreen/res/Screen_Off_Save.png` | `bootScreen End_Save` (POWER segurado no jogo) | "Salvando o jogo e desligando…" |
| `src/bootScreen/res/Screen_Loading.png` | `bootScreen Loading` (jogo aberto fora da biblioteca: volta depois de desligar, troca rápida) | "Abrindo o jogo…" no lugar do painel CARREGANDO do Onion ("Carregando" já é a bateria na tomada) |
| `src/bootScreen/res/Screen_Saving.png` | `bootScreen Saving` (MENU no jogo com salvamento automático) | "Salvando o jogo…" no lugar do painel SALVANDO do Onion |
| `src/bootScreen/res/lowBat.png` | `bootScreen lowBat` | "Bateria fraca / Conecte o carregador." |
| `src/chargingState/res/chargingState0..23.png` e `chargingState_claro0..23.png` | carregando com o console desligado (escuro e claro, pelo `tema` do estado do launcher) | bateria em pixel enchendo um gomo a cada 4 quadros, 125 ms por quadro (`chargingState.json`) |
| `src/installUI/res/waitingBG.png` | fundo do instalador | marca; versão, mensagem e barra em Departure Mono e zinc (`installUI.c`) |
| `src/installUI/res/installSlide0..3.png` | dicas durante a instalação (←/→ ou a cada 10 s) | 4 dicas do insertOS no lugar das 9 novidades do Onion |
| `src/installUI/res/progress_stripes.png` | barra do instalador | listras zinc |
| `static/dist/miyoo/app/.tmp_update/res/firmware.png` | `install.sh`, firmware antigo | aviso em pt-BR |
| `static/build/miyoo/app/skin/miyoo-topbar.png` e `static/tema-padrao/skin/miyoo-topbar.png` | logo do cabeçalho do tema (prompt/infoPanel sem título, MainUI de reserva) | palavra `insertOS`; o segundo é copiado sobre o tema Silky por `.github/get_themes.sh` |
| `static/build/.tmp_update/res/sdcard.ico` | ícone do cartão no Windows (`autorun.inf`) | o cartucho da marca, 16 a 256 px |

## Cartucho girando no boot

Ao ligar, o cartucho da marca é o **cartucho 3D sem capa** (rebaixo cinza), girando sobre "insertOS" como no centro da biblioteca: 136 px de altura, em (320, 176), 90°/s com o mesmo balanço do launcher, ~30 quadros/s. O rasterizador é o do launcher (`src/common/cartucho3d`).

- O runtime chama `bootScreen "Boot" &` (em segundo plano): o boot segue enquanto ele gira. Por quadro, só a área do cartucho vai para as páginas do framebuffer.
- O bootScreen grava o próprio pid em `/tmp/boot_animado.pid`. **O launcher o encerra (SIGUSR1) logo antes do 1º quadro** e espera até 300 ms; assim o giro cobre também a abertura do launcher. Os outros caminhos (jogo retomado ao ligar, MainUI de reserva, desligar) chamam `parar_boot_animado` no `runtime.sh`. Os dois conferem em `/proc/<pid>/comm` que o pid ainda é o bootScreen.
- Sem ninguém pedir, ele para de frente e sai depois de 30 s. Sem a textura ou sem `bootScreen_fundo.png`, fica a imagem parada de antes.
- **Não medido no aparelho**: quanto o giro atrasa o boot (CPU dividida com rede, keymon e a abertura do launcher) e se o `SDL_SetVideoMode` do launcher apaga a tela antes do 1º quadro.

## Logo de boot do firmware

A primeira imagem ao ligar **não é do Onion nem do insertOS**: é o logo da Miyoo, gravado pelo fabricante numa partição da memória flash do console (fora do cartão). O Onion não grava esse logo (o `boot_mod.sh` está desativado no `install.sh` e não existe no repositório), e o insertOS também não.

Para trocar, seria preciso:

1. Uma ferramenta que escreva a partição de logo, como o [Easy Logotweak](https://github.com/schmurtzm/Miyoo-Mini-easy-logotweak) (Schmurtz), que monta a imagem a partir de um JPG 640×480 e grava na flash.
2. Gerar o JPG com a marca (o `bootScreen.png` serve de base) no formato que a ferramenta pede, conferindo no repositório dela a orientação e o tamanho máximo para o Mini Plus.
3. Testar num aparelho de teste: gravar a flash tem risco (baixo) de deixar o console sem ligar, e o logo continua lá mesmo trocando de cartão.

Por isso o insertOS **não grava nada na flash**. Se um dia entrar, deve ser opcional, com confirmação e aviso de risco, nunca na instalação padrão.
