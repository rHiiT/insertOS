# Registro de uso

> Decidido em 2026-10-08.

O insertOS anota o que acontece no console — o que foi feito, como foi feito e o que resultou — para guiar melhorias: o que mais e menos se usa, onde estão os erros e quanto tempo as coisas levam.

## Privacidade

- **Fica só no cartão.** Nada sai do console sozinho: não há envio pela internet, nem automático, nem "anônimo".
- Sai apenas quando a pessoa toca em **Baixar diagnóstico** na página do celular (Conectar celular › Ajustes). O registro vai dentro do zip, junto dos outros registros, e a pessoa decide se manda para alguém. A página avisa: "Inclui o registro de uso do console (o que foi aberto e jogado). Nada é enviado sem você."
- **Inclui os nomes dos jogos** e das redes Wi-Fi, porque é local e ajuda a entender o uso.
- **Nunca** entram o PIN da página, a senha do Wi-Fi, a chave do SteamGridDB nem o conteúdo de arquivos.
- Para apagar: tirar `uso.jsonl` e `uso.1.jsonl` de `.tmp_update/logs/` no cartão.

## Onde fica e formato

`/mnt/SDCARD/.tmp_update/logs/uso.jsonl`. Passou de 1 MiB, o arquivo vira `uso.1.jsonl` (o `.1` anterior sai) e outro começa: no máximo 2 MiB no cartão, uns 10 mil eventos.

Uma linha JSON por evento ([JSON Lines](https://jsonlines.org/)):

```json
{"t":"2026-10-08T12:34:56Z","mono":123456,"origem":"launcher","evento":"jogo_inserido","dados":{"sistema":"gba","nome":"Advance Wars"},"resultado":"ok","ms":1830}
```

| Campo | O quê |
|---|---|
| `t` | hora UTC do relógio do console (pode estar errada se o relógio não foi acertado) |
| `mono` | ms desde que o aparelho ligou (`CLOCK_BOOTTIME`, o mesmo do `/proc/uptime`); volta a zero a cada boot, e é ele que separa as sessões |
| `origem` | quem gravou: `launcher`, `keymon`, `servidor`, `runtime`, `wifi`, `conectar` |
| `evento` | o que aconteceu (lista abaixo) |
| `dados` | detalhes do evento (sempre um objeto; `"_cortado":true` se algo não coube) |
| `resultado` | opcional: `ok` ou o porquê da falha (`senha_errada`, `sem_internet`, `recusado`...) |
| `ms` | opcional: duração, em ms (o que ela mede está em cada evento) |

Textos são escapados e sempre UTF-8 válido (byte inválido vira U+FFFD); cada texto tem no máximo 256 bytes.

## Como é gravado

- **C** (`src/common/registro/registro.c`, compilado junto pelo launcher, keymon e servidor): `registro_evento(origem, evento, "chave=%s outra=%d", ...)` e `registro_resultado(origem, evento, resultado, ms, ...)`; `registro_inicio()`/`registro_fim()` medem. Cada evento é uma linha montada na pilha e gravada com um `write()` só, com `O_APPEND` (vários programas no mesmo arquivo sem misturar linhas), sem `fsync`; `registro_sincronizar()` só ao desligar. Se não der para gravar (cartão cheio, só leitura), nada acontece e o programa segue.
- **Shell** (`.tmp_update/script/registro.sh`): `registro <origem> <evento> [chave=valor ...]`, como função (`. registro.sh`) ou comando. Valor só com dígitos vira número; `resultado=` e `ms=` vão para o topo. `registro_ms` dá o `mono` para medir.
- `INSERT_REGISTRO` troca o arquivo (PC e simulador; vazio desliga) e `INSERT_REGISTRO_MAX` o limite da rotação.

**Custo.** Nada é gravado por quadro: só em eventos (botão, tela que muda, jogo que entra). A tela aberta é conferida a cada quadro desenhado, mas isso é comparar dois ponteiros. No PC, um evento em C leva cerca de 6 µs (abrir, gravar e fechar o arquivo); no shell, uns 3,5 ms (três processos curtos: `date`, `awk`, `wc`), por isso o shell só registra eventos raros (jogo, Wi-Fi, perfil que mudou de fato).

## Eventos

### motor
Origem `motor` (o `insertMotor`, quando o core é dele).

| Evento | Dados | Resultado e ms |
|---|---|---|
| `abertura` | `arquivo`, e os ms desde o início do motor até cada etapa: `sdl_ms`, `tela_ms`, `video_ms` (vídeo e fundo prontos), `core_ms`, `jogo_ms` (ROM lida e carregada), `primeiro_quadro_ms`; `desde_boot_ms` (o `mono` no primeiro quadro: valor baixo = jogo aberto logo depois de ligar); `cartucho_boot` (1 = o cartucho do boot girou até o primeiro quadro, como no resumo ao ligar) e `boot_parou_ms` (quanto o motor esperou o `bootScreen` sair; deve ser perto de 0) | |

Se o motor cair, o `motor.log` termina em `[motor] FALHA: sinal NN` e o runtime registra `jogo_falhou`.

### launcher

| Evento | Dados | Resultado e ms |
|---|---|---|
| `boot_animado_parado` | `saiu` (1 se o bootScreen do cartucho girando saiu antes do 1º quadro do launcher) | |
| `launcher_aberto` | `jogos`, `sistema`, `tema` | `ok`; ms do início do programa ao 1º quadro (o `mono` diz quanto depois do boot) |
| `launcher_fechado` | `motivo`: `retroarch` (ajustes do RetroArch) ou `saiu` (desligou, janela fechada) | ms aberto. Não aparece quando um jogo entra (vale o `jogo_inserido`) |
| `tela_aberta` | `tela`: `ajustes`, `wifi`, `conectar`, `buscar_capas`, `controles`, `sobre`, `opcoes`, `apagar`, `atalhos`, `vazio`, `biblioteca`; `anterior` | ms que a `anterior` ficou aberta |
| `sistema_trocado` | `de`, `para` (L1/R1) | |
| `navegacao` | `tipo` (`carrossel`, `sistema`, `alinhar`, `inserir`, `ejetar`), `quadros`, `resposta_ms` (da tecla ao 1º quadro), `render_medio_ms`, `render_pior_ms`, `intervalo_pior_ms` (maior espaço entre dois quadros seguidos: é o que aparece como travadinha), `cache_faltas`, `cache_ms`, `cache_pior_ms` (capas lidas do disco fora do cache durante a animação), `lentos` (quadros que chegaram mais de 50 ms depois do anterior) e o pior de cada fase do quadro: `eventos_pior_ms` (do topo do laço ao início do desenho: teclas, registro, o que roda antes de desenhar), `desenho_pior_ms`, `apresentar_pior_ms` (cópia para a tela e flip) e `texto_pior_ms` (dentro do desenho) | `ok`; ms da animação inteira (tecla segurada vira um evento só, não um por passo) |
| `quadro_lento` | `tipo`, `intervalo_ms` (do quadro anterior a este, só acima de 80 ms; até 3 por animação), `eventos_ms`, `render_anterior_ms`, `espera_ms` (o `SDL_Delay` do ritmo de 60 q/s), `desenho_ms`, `apresentar_ms`, `texto_ms`, `resto_ms` (o que nenhuma fase explica: intervalo − render anterior − espera − eventos; deve ficar perto de 0) | Mostra em qual fase o quadro lento gastou o tempo |
| `jogo_inserido` | `sistema`, `nome`, `arquivo`, `capa` (a que o cartucho mostra: `jogo`, `cartao`, `gerada`), `escolha` (`auto` ou a escolhida nas Opções), `na_biblioteca_ms` | `ok`; ms do A até o launcher sair (inclui o mapa dos controles) |
| `capturas_aberto` | `sistema`, `nome`, `total` (capturas do jogo, MENU+R1) | |
| `captura_apagada` | `sistema`, `nome`, `arquivo`, `restantes` | |
| `insercao_cancelada` | `sistema`, `nome`, `etapa`: `animacao` ou `controles` (B) | |
| `tema_trocado` | `tema`: `claro` ou `escuro` | |
| `sons_trocados` | `ligados` | Ajustes › Sons |
| `som_aberto` | `ms` | ms que o launcher levou para abrir o `/dev/dsp` no primeiro som (e de novo depois de 5 s sem som) |
| `som_falhou` | `erro`, `motivo` | O `/dev/dsp` não abriu ou parou de consumir; uma vez por falha, o launcher segue mudo e tenta de novo a cada 2 s |
| `som_arquivos` | `faltando` | Quantos dos 14 WAVs de `res/sons` não foram lidos |
| `bordas_trocadas` | `desfoque`: 0 ou 1 | |
| `cartucho_trocado` | `sistema`, `estilo` (chave do sistema cujo modelo passa a valer) | |
| `capa_trocada` | `sistema`, `nome`, `capa` (Opções do jogo) | |
| `jogo_apagado` | `sistema`, `nome`, `saves` (apagou os saves junto) | |
| `menu_rapido` | `no_jogo`, `brilho`, `volume`, `imagem_cheia` (como ficou ao fechar) | ms aberto |
| `menu_rapido_abrindo` (keymon) | `motor`, `pausar_ms` (da tecla ao jogo parado e a tela guardada) | Grava logo antes do `fork` do painel |
| `menu_rapido_pronto` | `no_jogo` | ms do início do processo do painel até o primeiro quadro na tela. A espera de quem apertou = `mono` deste evento menos o `mono` de `menu_rapido_abrindo`, mais o `pausar_ms` |
| `tela_pronta` | `tela`, `anterior` | ms da tecla (ou do início do laço, se a tela mudou sem tecla) até o primeiro quadro da tela nova na tela: a resposta de abrir ou fechar cada tela. Diferente de `tela_aberta`, que mede quanto a anterior ficou aberta |
| `volta_fases` (runtime) | `economia_ms`, `atividade_ms`, `historico_ms`, `resto_ms` | Depois que o jogo fecha, onde vão os ms entre `jogo_fechado` e `launcher_lancado` (resolução de 10 ms) |
| `capa_aplicada` | `sistema`, `nome`, `fonte`: `steamgriddb` | |
| `capa_busca` | `pedido` (`busca`, `grades`, `previa`, `imagem`, `lote`, `aplicar`), `curl`, `http`, `termo` ou `nome` | só falhas: `sem_chave`, `sem_internet`, `chave_recusada`, `sem_curl`, `falha`, `resposta`, `nada_encontrado`, `sem_formato`, `gravar` |
| `capa_achados` | `modo` (`busca` ou `lote`), `termo`, `achados` (jogos que o SteamGridDB devolveu), `nome_exato` (0/1: o escolhido tem o nome do jogo; 0 = foi o primeiro da lista), `escolhido` | |
| `capa_grades` | `modo`, `fonte` (sempre `quadrada`: só existe a grade Square; o campo fica para comparar com logs antigos), `recebidas` (imagens que vieram), `aceitas` (as que passaram do filtro de PNG e tamanho) | |
| `capas_lote` | `jogos`, `feitos`, `aplicadas`, `sem_capa` (Ajustes › Buscar capas) | `ok`, `erro` ou `parado`; ms do lote |
| `erro_imagem` | `arquivo`, `motivo` (do SDL_image) — uma vez por arquivo seguido | `falha` |
| `superficies` | ao abrir, 0 ou 1 para cada superfície em memória de vídeo: `video_hw`, `tela_hw`, `promove` (o SDL ainda troca software com alfa por hardware), `molde_hw` e `icone_hw` (devem ser 0: em hardware, o acelerador gira a imagem) | |

### keymon

| Evento | Dados | Resultado e ms |
|---|---|---|
| `atalho` | `atalho`: `screenshot`, `brilho` e `volume` (com `nivel` final), `tela_de_atalhos` (MENU segurado no jogo), `menu_voltar` (MENU no jogo: salva e volta); `estado` (`jogo`, `biblioteca`...) | `tela_de_atalhos`: ms na tela |
| `suspenso` | `motivo`: `botao` ou `inatividade`; `acordou`: `botao`, `screenshot` ou `forcado`; `estado`; `apagou_ms` | ms suspenso |
| `desligar` | `motivo`: `botao`, `inatividade` ou `forcado` (10 s no POWER, ou o desligar normal não terminou); `estado` | grava no cartão na hora (`fsync`) |
| `bateria` | `momento`: `suspender`, `acordar` ou `desligar`; `nivel` (%), `tensao_mv`, `carregando` (0/1), `estado`; -1 = o `axp_test` não respondeu | Com o `bateria` do runtime, dá %/hora jogando, parado e suspenso |
| `bateria_baixa` | `nivel`, `limite`, `estado` (o jogo é salvo e fecha) | |

O menu rápido no jogo é registrado pelo launcher (`menu_rapido` com `no_jogo` 1).

### servidor (Conectar celular)

Cada pedido da página que muda algo, ou baixa algo do console, vira um evento ao terminar. Todos têm, quando houver, `nota` (o que o console mostrou, ex. "Apagado: Tetris"), `motivo` (o texto de erro que a página mostrou) e `status` (HTTP, se não for 200); `ms` é a duração do pedido. Resultado: `ok`, `falha`, `sem_sessao` (cookie de uma sessão que acabou) ou o do evento.

| Evento | Dados próprios | Resultado |
|---|---|---|
| `servidor_aberto` | `porta` | |
| `servidor_fechado` | `jogos`, `capas`, `saves`, `apagados` (o que a sessão fez) | ms no ar |
| `sessao_aberta` | `celulares` | `ok` ou `pin_errado` (o PIN nunca é gravado) |
| `jogos_enviados`, `imagem_enviada`, `save_enviado` | `arquivos`, `recebidos`, `bytes`, `falhas`, `motivo` (da primeira recusa), `jogo` (imagem e save) | `ok`, `parcial`, `recusado` ou `vazio` |
| `jogo_apagado`, `imagem_removida`, `save_restaurado`, `capa_escolhida` | | |
| `relogio` | `diferenca_s`, `hora`, `fuso` (o que foi acertado; 0 e 0 = nada a acertar), `celular_min` e `console_min` (fuso em minutos a leste de UTC; iguais quando nao ha o que acertar), `fuso_manual` (1: o fuso manual do Tweaks impede o acerto), `iana` (fuso do celular) | |
| `rede_salva`, `rede_esquecida` | (o nome da rede vem na `nota`; a senha nunca) | |
| `chave_sgdb_salva`, `foto_apagada`, `diagnostico_baixado`, `save_baixado` | | |
| `pedido` | `rota`: outro POST de `/api/` (rotas novas aparecem sem mexer no registro) | |

### runtime

| Evento | Dados | Resultado e ms |
|---|---|---|
| `sistema_ligado` | `modelo`, `versao` | ms do kernel até o laço do runtime (o boot) |
| `jogo_aberto` | `sistema` (pasta do Emu), `core`, `arquivo` | |
| `jogo_fechado` | `sistema`, `core`, `arquivo`, `codigo` (saída do RetroArch) | `ok`, `fechou_sozinho` ou `nao_encontrado`; ms da partida (inclui o tempo suspenso) |
| `economia_aplicada` | `anterior_khz`, `governor`, `max_khz` — só quando o teto muda de fato | |
| `sistema_desligado` | `tela` | ms desde o boot |
| `bateria` | `momento`: `ligado`, `jogo_aberto`, `jogo_fechado` ou `periodico` (a cada 5 min, a cada 1 min abaixo de 20%, em qualquer estado, até suspenso se o runtime seguir rodando); `nivel`, `tensao_mv`, `carregando` (como no keymon); nos eventos do runtime também `batmon_ticks` (CPU do batmon e dos filhos, em ticks de 1/100 s, acumulada), `cpu_total` e `cpu_ocioso` (sistema todo, acumulados): o custo é a diferença entre dois eventos | |
| `jogo_falhou` | `sistema`, `core`, `arquivo`, `codigo`, `sinal` (11 = SEGV, 7 = BUS, 6 = ABRT), `log` (arquivo `falha_<mono>.txt` em `.tmp_update/logs` com a cauda do `motor.log`; guarda os 5 últimos) | Só quando o jogo caiu sozinho (`fechou_sozinho` no `jogo_fechado`) |

### wifi e conectar (scripts de rede)

| Origem / evento | Dados | Resultado e ms |
|---|---|---|
| `wifi/ligar` | `etapa` (onde parou: `conectado`, `desconectado`...) | `ok` ou `erro`; ms |
| `wifi/desligar` | | ms |
| `wifi/desligado_sem_uso` | `parado_s` (segundos sem uso quando o vigia desligou; 300 por padrão) | ms do desligar. O vigia (`insert_wifi_vigia.sh`) desligou o Wi-Fi de casa, inclusive o interruptor |
| `wifi/conectar` | `rede`, `nova` (rede nova ou senha nova) | `ok`, `senha_errada`, `sem_resposta` ou `erro`; ms |
| `wifi/esquecer` | `rede` | |
| `conectar/hotspot_no_ar` | `wifi_de_casa` (estava ligado), `motivo` | `ok` ou `erro`; ms desde que a tela abriu |
| `conectar/celular_na_rede` | `origem`: `dhcp` (o dnsmasq entregou o IP) ou `arp` (o celular falou com o console) | ms desde que a tela abriu até o primeiro celular aparecer na rede (a tela passa ao QR da página) |
| `conectar/conectar_fechado` | | ms com a tela aberta |
| `conectar/servidor_caiu` | | `falha` |
| `conectar/fechado_sem_uso` | `parado_s` (segundos sem pedido do celular), `celulares` (conectados na hora) | Gravado pelo launcher quando a tela Conectar fecha sozinha; em seguida vem o `conectar_fechado` do script |

## Resumir no PC

```sh
python3 -I tools/registro/resumir.py insertOS-diagnostico-2026-10-08-1234.zip
python3 -I tools/registro/resumir.py --md uso.1.jsonl uso.jsonl > resumo.md
```

Lê o zip do diagnóstico direto (ou os `uso*.jsonl`, o `.1` antes) e mostra: período, sessões (cada boot), eventos mais e menos frequentes, telas mais e menos abertas (e o tempo nelas), jogos e sistemas mais jogados (tempo de partida), erros agrupados por evento e resultado com exemplos, e tempos (boot, 1º quadro do launcher, inserir, abrir jogo, partida, conectar Wi-Fi, hotspot, suspensão) com média, mediana e p90. "Abrir jogo" é do `jogo_inserido` (launcher saindo) ao `jogo_aberto` (o runtime chamando o RetroArch). Só biblioteca padrão do Python 3.

## Testes

- Biblioteca em C, com ASan e UBSan (escape, formato, rotação, falhas de escrita, vários processos, custo), e cada linha conferida pelo `json` do Python: `make -C src/common/registro teste`.
- `registro.sh` no busybox: `docker run --rm -v "$PWD":/w:ro -v /tmp/reg-sh:/o alpine sh /w/tools/registro/teste_registro_sh.sh /o`, depois `python3 -I src/common/registro/valida_jsonl.py /tmp/reg-sh`.
