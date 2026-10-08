# Atalhos do OrangeOS

> Decidido em 2026-10-07. Princípio: **jogar como no console original**. Os botões de jogo (A, B, L, R, Start, Select, direcional) são 100% do jogo; atalhos só existem em botões de sistema (POWER, VOL, MENU).

## Sistema (qualquer tela)

| Atalho | Ação | Onde está |
|---|---|---|
| POWER (toque) | Suspende; POWER de novo acorda | `keymon.c`, `HW_BTN_POWER` |
| POWER (segurar) | Salva e desliga | `keymon.c`, `deepsleep()` |
| VOL+ / VOL− | Volume | `keymon.c`, `HW_BTN_VOLUME_*` |
| MENU + ↑ / ↓ | Brilho + / − | `keymon.c`, `HW_BTN_UP` / `HW_BTN_DOWN` |
| MENU + R1 | Screenshot | `keymon.c`, `HW_BTN_R1` |

No jogo, o `keymon` segura a entrada enquanto o MENU está apertado (`keyinput_disable`, em `menuButtonAction.h`): o botão do atalho não chega ao jogo.

## No jogo

| Atalho | Ação |
|---|---|
| MENU (toque) | Salva e volta à biblioteca. Reinserir o cartucho retoma de onde parou (`savestate_auto_save`/`_load` do RetroArch) |

Valores em `config/keymap.json`: `ingame_single_press = 2`, `ingame_long_press = 0`, `ingame_double_press = 0`. Sem duplo toque, o MENU responde sem esperar 300 ms. Um `keymap.json` antigo do Onion com `1` (GameSwitcher) também volta à biblioteca.

As hotkeys do RetroArch ficam em `"nul"` no `retroarch.cfg` e são reaplicadas a cada jogo pelo `force_retroarch_cfg` do `runtime.sh`.

## Na biblioteca

| Atalho | Ação |
|---|---|
| ← / → | Cartucho anterior / próximo |
| L1 / R1 | Sistema anterior / próximo |
| L2 / R2 | Salta para a letra anterior / próxima |
| A | Insere o cartucho (joga) |
| B | Cancela a inserção |
| X | Ajustes do OrangeOS |
| Y | Opções do jogo em foco (capa, buscar capa, apagar) |
| MENU + A | Ajustes do RetroArch (RetroArch sem jogo) |
| MENU (toque) | Sem função |

Com a biblioteca vazia, **A** abre Conectar celular e **X** os Ajustes.

Com o MENU apertado, o launcher ignora os outros botões: MENU + R1 tira screenshot sem trocar de sistema.

## Nos Ajustes (X)

| Atalho | Ação |
|---|---|
| ↑ / ↓ | Item anterior / próximo |
| ← / → ou A | Altera o valor do item (ex.: Tema Escuro ↔ Claro, aplicado na hora) |
| A ou → em Wi-Fi, Conectar celular, Buscar capas, Controles ou Sobre | Abre a tela do item |
| B ou X | Volta à biblioteca |

Itens hoje: **Tema** (escuro, padrão, ou claro), **Bordas do jogo** (desfoque, padrão, ou pretas; ver [imagem-do-jogo.md](imagem-do-jogo.md)), ambos guardados no arquivo de estado do launcher, **Wi-Fi** (a linha mostra a rede conectada, "Ligado" ou "Desligado"; ver [wifi.md](wifi.md)), **Conectar celular**, **Buscar capas** (SteamGridDB para os jogos sem capa; precisa do Wi-Fi; ver [imagem-do-jogo.md](imagem-do-jogo.md)), **Controles** e **Sobre**. Sob o item selecionado, uma linha de ajuda diz o que ele faz (ex.: Bordas do jogo: "Pinta as laterais com as cores da capa."). A ajuda cabe numa linha (até 40 caracteres).

### Controles

Tabela de atalhos em duas colunas: **Na biblioteca** (L1/R1 sistema, L2/R2 letra, A jogar, X Ajustes, Y Opções, MENU + A RetroArch), **Sistema** (MENU + ↑/↓ brilho, MENU + R1 screenshot, VOL± volume, POWER toque suspende, segurar desliga) e **No jogo** (MENU salva e volta). As teclas são desenhadas como no console: A/B/X/Y em círculo, as de nome (L1, MENU, POWER) em retângulo. Fonte: este documento; ao mudar um atalho aqui, mude `ATALHOS_BIBLIOTECA`/`ATALHOS_SISTEMA` no launcher. **B** volta aos Ajustes.

### Sobre

Versão do sistema (`.tmp_update/onionVersion/version.txt`; no simulador, `ORANGE_VERSAO`, ou "dev") e espaço livre no cartão ("7,7 GB de 8,2 GB", unidades decimais como na etiqueta do cartão, lido da pasta de ROMs ao abrir a tela). **B** volta aos Ajustes.

### Wi-Fi

| Atalho | Ação |
|---|---|
| ↑ / ↓ | Interruptor / redes (a lista rola) |
| ← / → ou A no interruptor | Liga / desliga o Wi-Fi |
| A numa rede | Conecta (aberta ou salva) ou abre o teclado para a senha |
| X | Procura as redes de novo |
| Y numa rede salva | Esquecer (pede confirmação: **A** esquece, **B** cancela) |
| B | Volta aos Ajustes (uma conexão em andamento continua sozinha) |

Ver [wifi.md](wifi.md).

### Teclado na tela (senha do Wi-Fi)

| Atalho | Ação |
|---|---|
| Direcional | Escolhe a tecla |
| A | Digita |
| B | Apaga; com o campo vazio, volta (segurar só apaga) |
| Y | Espaço |
| L1 / R1 | Camada: minúsculas, maiúsculas, símbolos |
| START | Confirma (Conectar) |

## Em Conectar celular

| Atalho | Ação |
|---|---|
| B | Fecha: desliga o Wi-Fi e volta (relê a biblioteca se o celular mudou algo) |
| B com um envio em andamento | Pede confirmação: **A** fecha mesmo (o arquivo se perde), **B** continua |

O resto acontece no celular. Ver [conectar-celular.md](conectar-celular.md).

## Nas Opções do jogo (Y)

| Atalho | Ação |
|---|---|
| ↑ / ↓ | Capa / Buscar capa / Apagar jogo |
| ← / → ou A | Na Capa: alterna Automática, Gerada, Do jogo (PICO-8), Do cartão (pasta `Imgs`). Vale na hora, como nos Ajustes: a prévia muda e a escolha é gravada |
| A ou → em Buscar capa | Abre a busca no SteamGridDB (abaixo) |
| A em Apagar jogo | Abre a confirmação |
| B ou Y | Volta à biblioteca (a capa escolhida já está valendo) |

O nome do jogo aparece em até 2 linhas sob o cartucho.

Confirmação de apagar: ← / → liga "Saves também"; **A apaga** (botão em `COR_PERIGO`), B cancela. Apaga a ROM, a imagem da `Imgs`, a entrada nos recentes e, se pedido, os arquivos `<nome>.*` em `Saves/CurrentProfile/{saves,states}/<core>/`.

### Buscar capa e Buscar capas (SteamGridDB)

| Tela | Atalho | Ação |
|---|---|---|
| Buscando (qualquer pedido) | B | Cancela e volta |
| Lista "Qual destes é…?" | ↑ / ↓ | Jogo encontrado anterior / próximo |
| | A ou → | Ver as capas do jogo |
| | B | Volta às Opções |
| Capas sobre o cartucho | ← / → | Capa anterior / próxima |
| | A | Usa a capa (antes de a prévia chegar: usa assim que chegar) |
| | B | Outro jogo (volta à lista) ou Voltar; enquanto espera para aplicar, cancela |
| Buscar capas (Ajustes) | B | Para; no resumo, volta aos Ajustes |
| Avisos e erros | B | Volta |

Fluxo e textos em [imagem-do-jogo.md](imagem-do-jogo.md#capas-do-steamgriddb-pelo-console).

## Removidos em relação ao Onion

| Atalho | O que fazia |
|---|---|
| MENU + VOL± | Brilho (agora MENU + ↑/↓) |
| MENU + POWER | Screenshot (agora MENU + R1) |
| VOL+ e VOL− juntos | Mudo |
| MENU 2 toques / segurar | Troca rápida / sair para o menu |
| GameSwitcher | Menu de jogos recentes (binário fora do build) |
| START + L2/R2 | Reforço de áudio |
| MENU + B segurado | Filtro de luz azul |
| MENU + A segurado | Gravador de tela |
| SELECT + START + L1/R1 | Overclock |
| SELECT + L2/R2 | Brilho (só no Mini) |
| Hotkeys do RetroArch | Menu do RA, FPS, voltar no tempo, acelerar, salvar/carregar estado, slot, tela cheia |

Os atalhos exclusivos do `MainUI` (Select, X, Y, código Konami) continuam no `keymon`, mas só valem no fallback `config/.useStockMainUI`.
