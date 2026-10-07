# Sistema visual — Launcher do OrangeOS

> Status: **v2** (2026-10-07): paleta zinc (a mesma do shadcn/ui), temas **escuro (padrão) e claro**, trocados em Ajustes. Código: `src/orangeLauncher/tokens.h`. Base: [`../ux/planejamento-launcher.md`](../ux/planejamento-launcher.md).
> Referência visual: [`biblioteca-v1.png`](biblioteca-v1.png), gerada por `src/orangeLauncher/tools/preview.py`. O `biblioteca-v0.png` é a proposta anterior, com neutros quentes e laranja.

## Personalidade

**Retrô, contida, tátil.** O cartucho é o protagonista; a interface em volta é escura, quieta e pixelada, como a etiqueta de um console. Lúdica nos objetos (cartuchos, cor do sistema), séria na moldura (fundo, texto).

| Escolha | Decisão |
|---|---|
| Fonte | Departure Mono (pixel, monoespaçada, SIL OFL) |
| Cor | Neutros zinc, ação primária branca, uma cor por sistema |
| Raio | **0**: canto reto é coerente com o pixel; os cartuchos trazem a própria forma na arte |
| Sombra | **Dura, sem desfoque** (deslocamento sólido): estética pixel e custo zero de render. Sobre o fundo zinc quase preto, ela pesa pouco; a separação vem do contraste do cartucho |

## Tipografia

A fonte só é nítida em **múltiplos de 11 px**. Medido em 640×480 (tela de ~229 ppi, 1 px ≈ 0,11 mm):

| Token | Tamanho | Altura da maiúscula | Colunas em 640 px | Uso |
|---|---|---|---|---|
| `type-body` | 22 px | 16 px (~1,8 mm) | 45 | abas, legenda de botões, posição, ajustes |
| `type-title` | 33 px | 24 px (~2,7 mm) | 30 | nome do jogo em destaque |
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
| `COR_SUPERFICIE` | `card` | `ZINC_925` | `BRANCO` | barras de abas e de legenda |
| `COR_BORDA` | `border` | `ZINC_800` | `ZINC_200` | linha de 2 px entre barras e fundo |
| `COR_DESTAQUE` | `accent` | `ZINC_800` | `ZINC_100` | item selecionado em lista (Ajustes) |
| `COR_TEXTO` | `foreground` | `ZINC_50` | `ZINC_950` | nome do jogo, aba ativa, ações |
| `COR_TEXTO_SECUNDARIO` | `muted-foreground` | `ZINC_400` | `ZINC_500` | abas inativas, contagem, tecla secundária |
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

`card` e `background` quase não se distinguem no escuro e são iguais no claro: as barras dependem da borda, como os cards do shadcn.

Os cartuchos vizinhos se **misturam 55% com o fundo** (`VIZINHO_MISTURA`): recuam para o preto no escuro e para o branco no claro. A sombra e os vizinhos guardam cor do tema, por isso `aplicar_tema` refaz a sombra dos moldes e esvazia o cache de cartuchos.

### Cor dos sistemas

Identidade de cada console, só no sublinhado da aba ativa, igual nos dois temas. No claro o sublinhado tem contraste baixo (GBC 2,5:1), mas não é o único sinal: a aba ativa também troca a cor do texto. Cores: GB `#9BBC0F` (verde da tela original), GBC `#1FB5AC`, GBA `#7B6CF0`, PICO-8 `#FF77A8`.

## Ícones

[Lucide](https://lucide.dev) (licença ISC, `src/orangeLauncher/res/icones/LUCIDE-LICENSE.txt`), versão fixa em `tools/gerar_icones.py`.

- **Estilo:** o SVG é rasterizado em 24 px e o alfa passa por um limiar, sem meio-tom, para casar com a Departure Mono. Ícone grande (48 px) é o de 24 ampliado 2× por vizinho mais próximo.
- **Cor:** cada PNG é uma máscara branca; o launcher pinta com o token na hora (`desenhar_icone`) e guarda a versão pintada até a cor mudar. Um arquivo serve aos dois temas.
- **Só os usados** entram no repositório. Para adicionar: incluir o nome em `ICONES` no gerador e rodar `python3 -I tools/gerar_icones.py res/icones` (requer `rsvg-convert`).

| Ícone | Onde | Cor |
|---|---|---|
| `moon` / `sun` | Ajustes › Tema (escuro / claro) | `COR_TEXTO` |
| `battery-full` / `-medium` / `-low` | barra superior, ≥70% / ≥30% / abaixo | `COR_TEXTO_SECUNDARIO` |
| `battery-warning` | barra superior, abaixo de 10% (`BATERIA_ALERTA`) | `COR_PERIGO`, com o número ao lado |
| `folder-open` (48 px) | biblioteca vazia | `COR_TEXTO_SECUNDARIO` |

Os botões da legenda (A, B, X) continuam como letras: são os nomes dos botões físicos.

## Espaço

Base de **4 px**: `space-1` 4 · `space-2` 8 · `space-3` 12 · `space-4` 16 · `space-6` 24 · `space-8` 32 · `space-12` 48.

Grade da tela:
- barra superior: 48 px (`space-12`); barra inferior: 44 px;
- margem lateral: 16 px (`space-4`);
- abas de sistema centralizadas na barra, 32 px (`space-8`) entre elas;
- cartucho em foco centralizado na área livre; vizinhos a 32 px dele.

## Profundidade

| Token | Valor | Uso |
|---|---|---|
| `elevation-0` | sem sombra | vizinhos, barras |
| `elevation-1` | sombra sólida `#0B0908`, deslocada 8 px para baixo e para a direita | cartucho em foco |

Vizinhos ficam **misturados 55% com o fundo** (`VIZINHO_MISTURA`), em variante **pré-renderizada** no cache. Assim não há mistura de transparência em tempo real.

## Movimento

| Token | Duração | Easing | Uso |
|---|---|---|---|
| `motion-fast` | 120 ms | ease-out | trocar de cartucho (←/→) |
| `motion-base` | 200 ms | ease-in-out | trocar de sistema (L1/R1) |
| `motion-insert` | 300 ms | ease-in (sai da tela) | inserção |

- Só posição e troca de quadros pré-renderizados; nada de escalar em tempo real.
- Repetição ao segurar ←/→: a animação encurta até virar corte seco, para não acumular atraso.
