# Sistema visual — Launcher do OrangeOS

> Status: **v1** (2026-10-07): paleta zinc (a mesma do shadcn/ui), tema escuro. Código: `src/orangeLauncher/tokens.h`. Base: [`../ux/planejamento-launcher.md`](../ux/planejamento-launcher.md).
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

### Primitivos (zinc)

| Token | Hex |
|---|---|
| `ZINC_950` | `#09090B` |
| `ZINC_925` | `#0F0F11` |
| `ZINC_900` | `#18181B` |
| `ZINC_800` | `#27272A` |
| `ZINC_700` | `#3F3F46` |
| `ZINC_400` | `#A1A1AA` |
| `ZINC_50` | `#FAFAFA` |

### Semânticos

| Token | Aponta para | Equivalente shadcn | Uso | Contraste sobre o fundo |
|---|---|---|---|---|
| `COR_FUNDO` | `ZINC_950` | `background` | fundo da tela | — |
| `COR_SUPERFICIE` | `ZINC_925` | `card` | barras de abas e de legenda | — |
| `COR_BORDA` | `ZINC_800` | `border` | linha de 2 px entre as barras e o fundo | — |
| `COR_TEXTO` | `ZINC_50` | `foreground` | nome do jogo, aba ativa, ações | 19,1:1 |
| `COR_TEXTO_SECUNDARIO` | `ZINC_400` | `muted-foreground` | abas inativas, contagem | 7,8:1 |
| `COR_TEXTO_DESABILITADO` | `ZINC_700` | `input` | dicas L1/R1 (decorativo) | — |
| `COR_ACAO` | `ZINC_50` | `primary` | botão da ação principal | — |
| `COR_ACAO_TEXTO` | `ZINC_900` | `primary-foreground` | letra sobre a ação | 17,0:1 (sobre a ação) |
| `COR_SOMBRA` | preto | — | sombra dura do cartucho em foco | — |

As barras precisam da borda: `card` e `background` quase não se distinguem, como no shadcn, onde os cards também têm borda.

### Cor dos sistemas

Identidade de cada console, só no sublinhado da aba ativa: GB `#9BBC0F` (verde da tela original), GBC `#1FB5AC`, GBA `#7B6CF0`, PICO-8 `#FF77A8`.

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

Vizinhos ficam **escurecidos a 45%** de brilho, em variante **pré-renderizada** no cache. Assim não há mistura de transparência em tempo real.

## Movimento

| Token | Duração | Easing | Uso |
|---|---|---|---|
| `motion-fast` | 120 ms | ease-out | trocar de cartucho (←/→) |
| `motion-base` | 200 ms | ease-in-out | trocar de sistema (L1/R1) |
| `motion-insert` | 300 ms | ease-in (sai da tela) | inserção |

- Só posição e troca de quadros pré-renderizados; nada de escalar em tempo real.
- Repetição ao segurar ←/→: a animação encurta até virar corte seco, para não acumular atraso.
