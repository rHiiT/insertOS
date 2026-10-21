# Sistema visual — Launcher do insertOS

> Status: **v2** (2026-10-07): paleta zinc (a mesma do shadcn/ui), temas **escuro (padrão) e claro**, trocados em Ajustes. Código: `src/insertLauncher/tokens.h`. Base: [`../ux/planejamento-launcher.md`](../ux/planejamento-launcher.md).
> Marca (boot, instalação, carregamento): [`marca.md`](marca.md).
> Referência visual: [`biblioteca-v2.png`](biblioteca-v2.png) (layout v2, inspirado no frontend Socket), gerada pelo antigo `tools/preview.py` (removido com os moldes 2D; hoje o cartucho é o 3D). O `biblioteca-v0.png` é a primeira proposta, com barras, neutros quentes e laranja.

## Personalidade

**Retrô, contida, tátil.** O cartucho é o protagonista e ocupa a tela; a interface em volta é leve, quieta e pixelada: nada de barras, só pílulas pequenas flutuando sobre uma grade de pontos. Lúdica nos objetos (cartuchos), séria na moldura (fundo, texto).

| Escolha | Decisão |
|---|---|
| Fonte | Departure Mono (pixel, monoespaçada, SIL OFL) |
| Cor | Neutros zinc (shadcn/ui), temas escuro e claro, o escuro espelhando o claro |
| Canto | **Cortado** (2 px, `CANTO`): o arredondado mínimo do pixel art. Raio suave borraria |
| Sombra | **Dura, sem desfoque** (deslocamento sólido): estética pixel e custo zero de render |

## Tipografia

A fonte só é nítida em **múltiplos de 11 px**. Medido em 640×480 (tela de ~229 ppi, 1 px ≈ 0,11 mm):

| Token | Tamanho | Altura da maiúscula | Colunas em 640 px | Uso |
|---|---|---|---|---|
| `type-body` | 22 px | 16 px (~1,8 mm) | 45 | todo texto: pílulas, nome do jogo, Ajustes |
| `type-display` | 66 px | 48 px | 15 | letra do salto (L2/R2) |

- **11 px está fora**: a maiúscula fica com 8 px (~0,9 mm), ilegível no aparelho.
- Nome do jogo com mais de 30 caracteres: quebra em 2 linhas; passou disso, reticências.
- Um peso só (a fonte só tem Regular). A hierarquia vem de **tamanho e cor**.

## Cor

Duas camadas: **primitivos** (a escala) e **semânticos** (a função). O código só usa os semânticos; trocar de paleta é mudar para onde eles apontam.

### Primitivos

Escala zinc do shadcn/ui e cores de status do Tailwind (ambos MIT): `BRANCO`, `ZINC_50` `#FAFAFA`, `ZINC_100` `#F4F4F5`, `ZINC_200` `#E4E4E7`, `ZINC_300` `#D4D4D8`, `ZINC_400` `#A1A1AA`, `ZINC_500` `#71717A`, `ZINC_700` `#3F3F46`, `ZINC_800` `#27272A`, `ZINC_900` `#18181B`, `ZINC_925` `#0F0F11`, `ZINC_950` `#09090B`; status `VERDE/AMBAR/VERMELHO_400` e `_600`.

### Semânticos por tema

O código usa só os semânticos (`COR_FUNDO`...), que resolvem para o tema ativo (`tema_t` em `tokens.h`). Trocar de tema não toca nas telas.

| Token | shadcn | Escuro (padrão) | Claro | Uso |
|---|---|---|---|---|
| `COR_FUNDO` | `background` | `ZINC_950` | `BRANCO` | fundo da tela |
| `COR_SUPERFICIE` | `card` | `ZINC_925` | `BRANCO` | miolo das pílulas de contorno |
| `COR_BORDA` | `border` | `ZINC_800` | `ZINC_200` | contorno de 2 px das pílulas; pontos da grade do fundo |
| `COR_DESTAQUE` | `accent` | `ZINC_800` | `ZINC_100` | miolo da faixa do item selecionado em lista (Ajustes, Opções, confirmações) |
| `COR_FOCO` | `ring` | `ZINC_400` | `ZINC_500` | contorno de 2 px da faixa do item selecionado (`faixa_foco`) |
| `COR_TEXTO` | `foreground` | `ZINC_50` | `ZINC_950` | texto das pílulas de contorno, Ajustes |
| `COR_TEXTO_SECUNDARIO` | `muted-foreground` | `ZINC_400` | `ZINC_500` | ícones, valor não selecionado |
| `COR_TEXTO_DESABILITADO` | `input` | `ZINC_700` | `ZINC_300` | dicas L1/R1 (decorativo) |
| `COR_ACAO` | `primary` | `ZINC_50` | `ZINC_900` | botão da ação principal |
| `COR_ACAO_TEXTO` | `primary-foreground` | `ZINC_900` | `ZINC_50` | letra sobre a ação |
| `COR_SOMBRA` | — | preto | `ZINC_300` | sombra dura do cartucho em foco |
| `COR_SUCESSO` / `COR_AVISO` / `COR_PERIGO` | `success` / `warning` / `danger` | tons 400 | tons 600 | status (ainda sem uso); sempre com ícone ou texto |

**Contraste medido** (WCAG; AA pede 4,5:1 para texto):

| Par | Escuro | Claro |
|---|---|---|
| texto sobre fundo | 19,1:1 | 19,9:1 |
| secundário sobre fundo | 7,8:1 | 4,8:1 |
| texto sobre destaque | 14,3:1 | 18,1:1 |
| letra da ação sobre a ação | 17,0:1 | 17,0:1 |

**Indicador de foco** (WCAG 1.4.11, componentes não textuais pedem 3:1). A faixa do item selecionado sozinha não chegava lá: `ZINC_100` sobre branco dá **1,1:1** e `ZINC_800` sobre `ZINC_950`, **1,3:1** (no claro ela quase sumia). Por isso a faixa ganhou um contorno de 2 px em `COR_FOCO`, desenhado por `faixa_foco()` em toda lista:

| Par | Escuro | Claro |
|---|---|---|
| contorno (`COR_FOCO`) sobre fundo | 7,8:1 | 4,8:1 |
| contorno sobre o miolo da faixa | 5,8:1 | 4,4:1 |
| miolo da faixa sobre fundo (sem contorno, antes) | 1,3:1 | 1,1:1 |

O contorno usa o mesmo tom do texto secundário: já passa de 4,5:1 nos dois temas e não compete com o texto do item. Valores calculados com a fórmula de luminância relativa da WCAG 2.x.

`card` e `background` quase não se distinguem no escuro e são iguais no claro: as pílulas dependem do contorno, como os cards do shadcn.

**Escuro = espelho do claro:** mesmos elementos e mesmo peso visual, valores invertidos. A pílula da ação principal é preta no claro e branca no escuro; a sombra é `zinc-300` no claro e `zinc-700` no escuro (preta, ela sumia no fundo quase preto).

Os cartuchos vizinhos desbotam para o fundo (ver Profundidade): recuam para o preto no escuro e para o branco no claro. A sombra, os vizinhos e a grade do fundo guardam cor do tema, por isso `aplicar_tema` refaz a sombra dos moldes, esvazia o cache de cartuchos e redesenha o fundo.

### Cor dos sistemas

No layout v2 os sistemas aparecem pela sigla na pílula do topo, sem cor própria. Os tokens `COR_SYS_*` continuam em `tokens.h` para uso futuro.

## Capas

O label do cartucho vem da melhor fonte disponível (`CAPA_AUTO`): a do próprio jogo (PICO-8: `.p8.png` em (16, 24), ou a seção `__label__` do `.p8`), a imagem do cartão (`<pasta da ROM>/Imgs/<nome>.png`) e, sem nenhuma, o rebaixo vazio (cinza do plástico, sem texto; ver o cartucho 3D em [imagem-do-jogo.md](../ux/imagem-do-jogo.md)). A imagem é recortada pelo centro para preencher a janela e reduzida pela média dos pixels, uma vez por cartucho. A escolha manual (Opções do jogo) fica em `<estado>.capas`.

## Ícones

[Lucide](https://lucide.dev) (licença ISC, `src/insertLauncher/res/icones/LUCIDE-LICENSE.txt`), versão fixa em `tools/gerar_icones.py`.

- **Estilo:** o SVG é rasterizado em 24 px e o alfa passa por um limiar, sem meio-tom, para casar com a Departure Mono. Ícone grande (48 px) é o de 24 ampliado 2× por vizinho mais próximo.
- **Cor:** cada PNG é uma máscara branca; o launcher pinta com o token na hora (`desenhar_icone`) e guarda a versão pintada até a cor mudar. Um arquivo serve aos dois temas.
- **Só os usados** entram no repositório. Para adicionar: incluir o nome em `ICONES` no gerador e rodar `python3 -I tools/gerar_icones.py res/icones` (requer `rsvg-convert`).

| Ícone | Onde | Cor |
|---|---|---|
| `moon` / `sun` | Ajustes › Tema (escuro / claro) | `COR_TEXTO` |
| `battery-full` / `-medium` / `-low` | pílula da bateria, ≥70% / ≥30% / abaixo | `COR_TEXTO_SECUNDARIO` |
| `battery-warning` | pílula da bateria, abaixo de 10% (`BATERIA_ALERTA`) | `COR_PERIGO`, com o número ao lado |
| `folder-open` (48 px) | biblioteca vazia | `COR_TEXTO_SECUNDARIO` |
| `gamepad-2` | Ajustes › Controles | `COR_TEXTO` |
| `info` | Ajustes › Sobre | `COR_TEXTO` |
| `wifi` / `wifi-off` | Ajustes › Wi-Fi e o interruptor da tela Wi-Fi (ligado / desligado) | `COR_TEXTO` |
| `wifi-zero` / `-low` / `-high` / `wifi` | sinal de cada rede na lista do Wi-Fi (nível 0 a 3) | `COR_TEXTO` |
| `lock` | rede com senha, na lista do Wi-Fi | `COR_TEXTO_SECUNDARIO` |
| `gauge` | menu rápido › Desempenho | `COR_TEXTO` |
| `volume-2` | menu rápido › Volume (o Brilho usa o `sun`) | `COR_TEXTO` |
| `battery-charging` | menu rápido, bateria na tomada | `COR_TEXTO` |

Os botões da legenda (A, B, X) continuam como letras: são os nomes dos botões físicos.

## Espaço

Base de **4 px**: `space-1` 4 · `space-2` 8 · `space-3` 12 · `space-4` 16 · `space-6` 24 · `space-8` 32 · `space-12` 48.

Grade da tela (layout v2):
- margem das pílulas até a borda: 12 px (`MARGEM`);
- topo, centro em y 26 (`TOPO_CY`): relógio à esquerda, `[L] SIGLA [R]` no centro, bateria à direita;
- cartucho em foco (4×) centrado em y 196 (`CARTUCHO_CY`); vizinhos (2×) em x 72 e 568 (`CARROSSEL_PASSO` 248);
- nome do jogo em pílula em y 356 (`NOME_CY`);
- ações em y 452 (`BASE_CY`): `(X) Ajustes` à esquerda; nos Ajustes, `(A) Alterar` e `(B) Voltar`;
- fundo: grade de pontos de 2 px a cada 16 px (`GRADE_PASSO`), na cor da borda.

Menu rápido (MENU + A, [docs/ux/menu-rapido.md](../ux/menu-rapido.md)): painel de 360 px (`MR_LARGURA`, 25 caracteres) colado à direita, em `COR_SUPERFICIE` com borda de 2 px `COR_BORDA` do lado de dentro; o que fica atrás escurece pela metade. Bateria em y 26 (`TOPO_CY`); itens de duas linhas (rótulo e valor ou barra) com 56 px (`MR_ITEM`) a partir de y 64 (`MR_TOPO`), 4 px entre eles; ações em y 452. Brilho e volume em barras de segmentos de 12 px de altura (`MR_BARRA_ALTURA`): cheios em `COR_ACAO`, vazios em `COR_TEXTO_DESABILITADO`, um por passo (10 do brilho, 20 do volume).

## Pílulas e botões

| Componente | Forma | Uso |
|---|---|---|
| Pílula de **contorno** | borda 2 px `COR_BORDA`, miolo `COR_SUPERFICIE`, canto cortado | informação e ações secundárias (relógio, sistema, bateria, Ajustes, Voltar) |
| Pílula **preenchida** | fundo `COR_ACAO`, texto `COR_ACAO_TEXTO` | a ação principal da tela (nome do jogo com A; Alterar) |
| Pílula **destrutiva** | fundo `COR_PERIGO`, texto `COR_ACAO_TEXTO` | ação que apaga algo (Apagar jogo); sempre numa tela de confirmação própria |
| Botão **A/B/X/Y** | círculo de pixel, 22 px (`BOTAO_TAM`) | botões de ação do console |
| Gatilho **L/R** | retângulo de canto cortado, 22 px | botões de ombro |

Altura da pílula: 34 px (`PILULA_ALTURA`); 12 px de respiro nas pontas (`PILULA_PADDING`) e 8 px entre itens (`PILULA_ESPACO`). Dentro da pílula preenchida, os botões invertem (círculo na cor do texto, letra na cor da pílula). Tudo é montado por `chip()` em `insertLauncher.c`, a partir de uma lista de itens.

## Profundidade

| Token | Valor | Uso |
|---|---|---|
| `elevation-0` | sem sombra | vizinhos, pílulas |
| `elevation-1` | sombra sólida `COR_SOMBRA`, deslocada 8 px para baixo e para a direita | cartucho em foco |

Vizinhos **desbotam para o fundo em degradê**, de 25% no lado do foco a 90% na borda da tela (`VIZINHO_MISTURA_MIN/MAX`), em variantes **pré-renderizadas** (uma por lado) no cache. Assim não há mistura de transparência em tempo real.

## Movimento

| Token | Duração | Easing | Uso |
|---|---|---|---|
| `motion-fast` | 120 ms | ease-out | trocar de cartucho (←/→) |
| `motion-base` | 200 ms | ease-in-out | trocar de sistema (L1/R1) |
| `motion-insert` | 300 ms | ease-in (sai da tela) | inserção |

- Só posição e troca de quadros pré-renderizados; nada de escalar em tempo real.
- Repetição ao segurar ←/→: a animação encurta até virar corte seco, para não acumular atraso.
