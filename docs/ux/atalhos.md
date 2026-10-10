# Atalhos do insertOS

> Decidido em 2026-10-07. Princípio: **jogar como no console original**. Os botões de jogo (A, B, L, R, Start, Select, direcional) são 100% do jogo; atalhos só existem em botões de sistema (POWER, VOL, MENU).

## Sistema (qualquer tela)

| Atalho | Ação | Onde está |
|---|---|---|
| POWER (toque) | Suspende; POWER de novo acorda | `keymon.c`, `HW_BTN_POWER` |
| POWER (segurar) | Salva e desliga | `keymon.c`, `deepsleep()` |
| VOL+ / VOL− | Volume | `keymon.c`, `HW_BTN_VOLUME_*` |
| MENU + ↑ / ↓ | Brilho + / − | `keymon.c`, `HW_BTN_UP` / `HW_BTN_DOWN` |
| MENU + R1 | Screenshot | `keymon.c`, `HW_BTN_R1` |
| MENU + A | Menu rápido: brilho, volume, Wi-Fi e bateria (abaixo) | biblioteca: `insertLauncher/menu_rapido.c`; jogo: `keymon/menu_rapido_jogo.h` |
| MENU (segurar, sozinho) | Mostra a tela de atalhos; soltar fecha | biblioteca: `insertLauncher/atalhos.c`; jogo: `keymon/atalhos_jogo.h` |

No jogo, o `keymon` segura a entrada enquanto o MENU está apertado (`keyinput_disable`, em `menuButtonAction.h`): o botão do atalho não chega ao jogo.

### MENU segurado: tela de atalhos

Como o botão Steam segurado no Steam Deck: segurar o **MENU sozinho** por 0,6 s (`ATALHOS_SEGURAR` em `tokens.h`; `ATALHOS_SEGURAR_MS` no `keymon`) mostra uma tela com todos os atalhos; **soltar fecha**. Regra do combo:

- outro botão apertado com o MENU **antes** dos 0,6 s é combo (MENU + ↑/↓, MENU + R1, MENU + A) e a tela não aparece;
- outro botão apertado **com a tela aberta** fecha a tela e o combo funciona normalmente (o screenshot sai do jogo, não da tela de atalhos; MENU + A troca a tela de atalhos pelo menu rápido);
- com o menu rápido aberto, segurar o MENU não abre a tela de atalhos (MENU + A fecha o menu);
- o toque curto do MENU continua igual (no jogo salva e volta; na biblioteca, nada).

Na biblioteca (e em qualquer tela do launcher) a tela é a mesma tabela dos Controles, com o relógio e a bateria no topo. No jogo ela mostra só o que vale no jogo, numa coluna, sem relógio: é uma imagem que o launcher grava ao inserir o cartucho, no tema atual, em `config/insertLauncher.state.atalhos.png` (regravada só quando o desenho muda), e o `keymon` desenha no `/dev/fb0` com o jogo pausado (PAUSE do RetroArch + SIGSTOP, som mudo). Ao soltar, a tela do jogo volta exatamente como estava e o jogo continua. Sem essa imagem (nenhum cartucho inserido pelo launcher ainda), segurar o MENU no jogo não faz nada.

| Biblioteca | Jogo |
|---|---|
| ![Atalhos na biblioteca](../ui/telas/atalhos-biblioteca.png) | ![Atalhos no jogo](../ui/telas/atalhos-jogo.png) |

## No jogo

| Atalho | Ação |
|---|---|
| MENU (toque) | Salva e volta à biblioteca. Reinserir o cartucho retoma de onde parou (`savestate_auto_save`/`_load` do RetroArch) |
| MENU (segurar) | Tela de atalhos com o jogo pausado; soltar volta ao jogo (ver acima) |
| MENU + A | Menu rápido por cima do jogo pausado (ver abaixo) |

Valores em `config/keymap.json`: `ingame_single_press = 2`, `ingame_long_press = 0` (o segurar fica com a tela de atalhos; outro valor devolve o segurar à ação antiga do Onion), `ingame_double_press = 0`. Sem duplo toque, o MENU responde sem esperar 300 ms. Um `keymap.json` antigo do Onion com `1` (GameSwitcher) também volta à biblioteca.

As hotkeys do RetroArch ficam em `"nul"` no `retroarch.cfg` e são reaplicadas a cada jogo pelo `force_retroarch_cfg` do `runtime.sh`.

### Mapa dos controles por sistema

Botão do Miyoo → botão do console original. É o que a tela antes do jogo mostra (abaixo) e o que Ajustes › Controles mostra em uma página por sistema. Fonte no código: `src/insertLauncher/controles_jogo.c`; ao mudar um remap ou core, mude lá.

| Miyoo | GB / GBC (Gambatte) | GBA (gpSP) | PICO-8 (fake-08) |
|---|---|---|---|
| Direcional | Direcional | Direcional | Direcional |
| A | A | A | X (❎) |
| B | B | B | O (🅾️) |
| START | Start | Start | Pausa (menu do PICO-8) |
| SELECT | Select | Select | — |
| L1 / R1 | — (o remap tira) | L / R | — |
| X / Y, L2 / R2 | — (o remap tira) | — (o remap tira) | — |
| L2 / R2 | Paleta anterior / próxima (só GB) | — / acelera enquanto segura | — |
| MENU | Salva e volta | Salva e volta | Salva e volta |

De onde vem cada linha:

- **Botão físico → botão libretro**: o RetroArch do Onion (`sdl_miyoomini_joypad.c` em [OnionUI/RetroArch-patch](https://github.com/OnionUI/RetroArch-patch)) entrega cada botão como o de mesmo nome do controle libretro, e o `retroarch.cfg` não troca nenhum (`input_player1_a_btn = "8"`, `b = 0`, `l = 10`, `l2 = 12`...: o índice é o do próprio botão; B0 Y1 SELECT2 START3 ↑4 ↓5 ←6 →7 A8 X9 L10 R11 L2 12 R2 13).
- **Gambatte**: `remaps/Gambatte/Gambatte.rmp` faz `btn_l`, `btn_r`, `btn_l2`, `btn_r2`, `btn_x` e `btn_y` = `-1`: só ficam os botões do Game Boy. O core usava X/Y para turbo e L/R para trocar a paleta interna.
- **gpSP**: `remaps/gpSP/gpSP.rmp` faz `btn_l2`, `btn_r2`, `btn_x` e `btn_y` = `-1`. O core usava X/Y para turbo e o R2 para acelerar enquanto segurado (`SET_FASTFORWARDING_OVERRIDE`, que independe das hotkeys).
- **fake-08**: sem remap. O core lê o B libretro como O e o A como X (`libretro.cpp`: `JOYPAD_B` "Button O", `JOYPAD_A` "Button X", `JOYPAD_START` "Button Pause"); os outros botões não fazem nada.
- **Decidido em 2026-10-08**: turbo, troca de paleta e acelerar, herdados do Onion e dos cores, saíram (pedido do usuário: experiência nativa, sem atalhos que encurtam a paciência e o controle). Cartões já instalados recebem a mudança pela migração `00023_remove_turbo_e_acelerar.sh`.
- Conferido também nas strings dos cores do build (`gpsp_libretro.so` e `gambatte_libretro.so` têm "Turbo A", "Fast Forward"; o Gambatte, "Prev./Next Internal Palette"; o fake-08, "Button O", "Button X", "Button Pause").

### Ao inserir o cartucho

Depois da animação de inserir, a tela mostra o mapa do sistema (acima) com o nome do console no topo. Ela some sozinha em 2 s (`CONTROLES_JOGO_TEMPO`; uma barra entre as ações enche, como um loading, até o jogo abrir).

| Atalho | Ação |
|---|---|
| A | Joga na hora |
| B | Volta à biblioteca (o jogo não abre) |
| Outro botão | Para a contagem, para ler com calma; depois, A joga |

O launcher só grava o comando do jogo e sai depois disso, e não desenha mais nada ao sair: o mapa fica na tela até o próximo programa desenhar. O mapa é a tela de carregamento (decidido em 2026-10-08): quando o jogo vem da biblioteca, o `runtime.sh` (`launch_insert_launcher`) marca `/tmp/mapa_controles_na_tela` e pula o `infoPanel --message "CARREGANDO"`; o RetroArch desenha por cima quando o jogo abre. O jogo retomado ao religar o console continua com o CARREGANDO. Se o SDL ou o `freemma` limparem a tela ao sair, é o que só o aparelho mostra.

Nas capturas de teste (`INSERT_CAPTURA`) não há contagem: a tela espera A ou B do `INSERT_ROTEIRO`, para não depender do relógio.

## Na biblioteca

| Atalho | Ação |
|---|---|
| ← / → | Cartucho anterior / próximo |
| L1 / R1 | Sistema anterior / próximo |
| L2 / R2 | Salta para a letra anterior / próxima |
| A | Insere o cartucho; depois do mapa dos controles, joga |
| B | Cancela a inserção |
| X | Ajustes do insertOS |
| Y | Opções do jogo em foco (capa, buscar capa, capturas, apagar) |
| MENU + A | Menu rápido (ver abaixo); o último item, **Ajustes do RetroArch**, abre o RetroArch sem jogo (era o MENU + A até 2026-10-08) |
| MENU (toque) | Sem função |
| MENU (segurar) | Tela de atalhos (ver acima) |

Com a biblioteca vazia, **A** abre Conectar celular e **X** os Ajustes.

Com o MENU apertado, o launcher ignora os outros botões: MENU + R1 tira screenshot sem trocar de sistema.

## No menu rápido (MENU + A)

Painel à direita, por cima da biblioteca (qualquer tela, menos Conectar celular) ou do jogo pausado. Ver [menu-rapido.md](menu-rapido.md).

| Atalho | Ação |
|---|---|
| ↑ / ↓ | Item anterior / próximo |
| ← / → | Ajusta o item: brilho, volume, imagem do jogo, Wi-Fi |
| A | Alterna o item (Desfoque/Pretas, Ligado/Desligado); em Ajustes do RetroArch (só na biblioteca), abre |
| VOL+ / VOL− | Volume (no jogo, a barra do painel acompanha) |
| B ou MENU + A | Fecha (no jogo, o jogo continua de onde estava) |
| POWER | No jogo, fecha o painel (o próximo toque suspende) |

## Nos Ajustes (X)

| Atalho | Ação |
|---|---|
| ↑ / ↓ | Item anterior / próximo |
| ← / → ou A | Altera o valor do item (ex.: Tema Escuro ↔ Claro, aplicado na hora) |
| A ou → em Wi-Fi, Conectar celular, Buscar capas, Controles ou Sobre | Abre a tela do item |
| B ou X | Volta à biblioteca |

Itens hoje: **Tema** (escuro, padrão, ou claro), **Imagem do jogo** (pixel perfect, padrão, ou tela cheia; ver [imagem-do-jogo.md](imagem-do-jogo.md)), ambos guardados no arquivo de estado do launcher, **Cartuchos** (o modelo de cartucho de cada sistema; abre uma lista: ↑/↓ escolhe o sistema, ←/→ troca o modelo, com prévia; padrão GB em todos; guardado no estado como `cartucho_<sistema><TAB><modelo>`), **Armazenamento** (espaço de cada jogo, saves e capturas; ver [armazenamento.md](armazenamento.md)), **Wi-Fi** (a linha mostra a rede conectada, "Ligado" ou "Desligado"; ver [wifi.md](wifi.md)), **Conectar celular**, **Buscar capas** (SteamGridDB para os jogos sem capa; precisa do Wi-Fi; ver [imagem-do-jogo.md](imagem-do-jogo.md)), **Controles** e **Sobre**. Sob o item selecionado, uma linha de ajuda diz o que ele faz (ex.: Imagem do jogo: "Escala inteira: pixels nítidos."). A ajuda cabe numa linha (até 40 caracteres).

### Controles

Páginas trocadas com **L1/R1** (ou ← / →): **Atalhos** e uma por sistema (GB, GBC, GBA, PICO-8), com o mesmo mapa da tela antes do jogo. A de Atalhos é uma tabela em duas colunas: **Na biblioteca** (L1/R1 sistema, L2/R2 letra, A jogar, X Ajustes, Y Opções), **Sistema** (MENU + A menu rápido, MENU + ↑/↓ brilho, MENU + R1 screenshot, VOL± volume, POWER toque suspende, segurar desliga, MENU segurar atalhos) e **No jogo** (MENU salva e volta). A tela do MENU segurado usa o mesmo desenho (`desenhar_tabela_atalhos`). As teclas são desenhadas como no console: A/B/X/Y em círculo, as de nome (L1, MENU, POWER) em retângulo. Fonte: este documento; ao mudar um atalho aqui, mude `ATALHOS_BIBLIOTECA`/`ATALHOS_SISTEMA`/`ATALHOS_JOGO` no launcher (a imagem do jogo se atualiza sozinha no próximo cartucho). **B** volta aos Ajustes.

### Sobre

Versão do sistema (`.tmp_update/onionVersion/version.txt`; no simulador, `INSERT_VERSAO`, ou "dev") e espaço livre no cartão ("7,7 GB de 8,2 GB", unidades decimais como na etiqueta do cartão, lido da pasta de ROMs ao abrir a tela). **B** volta aos Ajustes.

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
| ↑ / ↓ | Itens, em grupos: Jogar do início · Capa, Buscar capa, Posicionar arte · Capturas, Nota · Ocultar jogo, Apagar jogo |
| ← / → ou A | Na Capa: alterna Automática, Gerada, Do jogo (PICO-8), Do cartão (pasta `Imgs`). Vale na hora, como nos Ajustes: a prévia muda e a escolha é gravada |
| A ou → em Buscar capa | Abre a busca no SteamGridDB (abaixo) |
| A ou → em Capturas | Abre o visualizador (apagado e sem ação quando o jogo não tem capturas) |
| A em Apagar jogo | Abre a confirmação |
| B ou Y | Volta à biblioteca (a capa escolhida já está valendo) |

O nome do jogo aparece em até 2 linhas sob o cartucho.

Confirmação de apagar: ← / → liga "Saves também"; **A apaga** (botão em `COR_PERIGO`), B cancela. Apaga a ROM, a imagem da `Imgs`, a entrada nos recentes e, se pedido, os arquivos `<nome>.*` em `Saves/CurrentProfile/{saves,states}/<core>/`.

### Capturas

| Atalho | Ação |
|---|---|
| ← / → ou L1 / R1 | Captura anterior / próxima (para nas pontas) |
| A | Esconde / mostra o HUD |
| X | Apagar (confirmação: **A** apaga, **B** cancela) |
| B | Volta às Opções |

Fluxo e estados em [capturas.md](capturas.md).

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
| MENU 2 toques / segurar | Troca rápida / sair para o menu (segurar agora mostra os atalhos) |
| START + L2/R2 | Reforço de áudio |
| MENU + B segurado | Filtro de luz azul |
| MENU + A segurado | Gravador de tela |
| SELECT + START + L1/R1 | Overclock |
| SELECT + L2/R2 | Brilho (só no Mini) |
| Hotkeys do RetroArch | Menu do RA, FPS, voltar no tempo, acelerar, salvar/carregar estado, slot, tela cheia |

Os atalhos exclusivos do `MainUI` (Select, X, Y, código Konami) continuam no `keymon`, mas só valem no fallback `config/.useStockMainUI`.
