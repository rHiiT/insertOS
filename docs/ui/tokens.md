# Sistema visual — Launcher do OrangeOS

> Status: **proposta v0** (2026-10-07), aguardando confirmação. Base: [`../ux/planejamento-launcher.md`](../ux/planejamento-launcher.md).
> Mockup: [`biblioteca-v0.png`](biblioteca-v0.png), gerado por [`mockup-biblioteca.py`](mockup-biblioteca.py).

## Personalidade

**Retrô, contida, tátil.** O cartucho é o protagonista; a interface em volta é escura, quieta e pixelada, como a etiqueta de um console. Lúdica nos objetos (cartuchos, cor do sistema), séria na moldura (fundo, texto).

| Escolha | Decisão |
|---|---|
| Fonte | Departure Mono (pixel, monoespaçada, SIL OFL) |
| Cor | Neutros quentes (puxados para laranja), laranja de marca, uma cor por sistema |
| Raio | **0**: canto reto é coerente com o pixel; os cartuchos trazem a própria forma na arte |
| Sombra | **Dura, sem desfoque** (deslocamento sólido): estética pixel e custo zero de render |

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

### Primitivos

| Token | Hex | Contraste sobre `bg` |
|---|---|---|
| `neutral-950` | `#161210` | — |
| `neutral-900` | `#241D19` | — |
| `neutral-600` | `#5E5249` | 2,46 (só decorativo/desabilitado) |
| `neutral-400` | `#A89A8C` | 6,80 |
| `neutral-100` | `#F3E9DD` | 15,52 |
| `orange-500` | `#FF8A1F` | 7,90 |
| `sys-gb` | `#9BBC0F` | 8,50 (verde da tela do Game Boy original) |
| `sys-gbc` | `#1FB5AC` | 7,33 (azul-petróleo, cor de carcaça do GBC) |
| `sys-gba` | `#7B6CF0` | 4,65 (índigo do GBA de lançamento) |
| `sys-pico8` | `#FF77A8` | 7,50 (rosa da paleta oficial do PICO-8) |

### Semânticos

| Token | Aponta para | Uso |
|---|---|---|
| `color-bg` | `neutral-950` | fundo da tela (~60%) |
| `color-surface` | `neutral-900` | barras superior e inferior |
| `color-text` | `neutral-100` | nome do jogo, aba ativa, ações |
| `color-text-secondary` | `neutral-400` | abas inativas, posição, bateria |
| `color-text-disabled` | `neutral-600` | dicas L1/R1, decorativo |
| `color-action` | `orange-500` | botão da ação primária (A) — **só ela** |
| `color-on-action` | `neutral-950` | texto sobre o laranja (7,90:1) |
| `color-system` | `sys-*` do sistema atual | sublinhado da aba ativa, detalhes da pilha |

Todas as combinações de texto passam **WCAG AA**. `sys-gba` sobre `color-surface` dá 4,15: serve para texto grande e para o sublinhado, não para texto de 22 px.

## Espaço

Base de **4 px**: `space-1` 4 · `space-2` 8 · `space-3` 12 · `space-4` 16 · `space-6` 24 · `space-8` 32 · `space-12` 48.

Grade da tela:
- barra superior: 48 px (`space-12`); barra inferior: 44 px;
- margem lateral: 16 px (`space-4`);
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
