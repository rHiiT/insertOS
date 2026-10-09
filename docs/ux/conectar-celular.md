# Conectar celular

> Etapa 2 do plano de capas (local → conectar → SteamGridDB). Decidido em 2026-10-07.

O console não tem teclado bom para digitar chave de API nem para escolher arquivos. Quem faz isso é o celular: a tela "Conectar celular" cria a rede do próprio console, mostra dois QR codes e o celular abre uma página servida pelo console, de onde gerencia a biblioteca.

**Conectar celular é sempre a rede do console (hotspot); internet é outra coisa.** O Wi-Fi de casa (para o console buscar capas, por exemplo) fica em Ajustes › Wi-Fi, no próprio console. Decidido em 2026-10-07 depois do teste no aparelho: misturar as duas coisas confundia, e a rede própria funciona igual em qualquer lugar, sem depender do roteador.

## Onde fica

- **Ajustes (X) → Conectar celular**.
- **Biblioteca vazia → A**: a primeira coisa que alguém com o cartão vazio precisa é colocar jogos.

## Fluxo

| Situação | O console faz | A tela mostra |
|---|---|---|
| Abrir | Cria a própria rede (hotspot) `insertOS-XXXX`, com senha aleatória gerada no primeiro uso e guardada no cartão (o celular lembra da rede nas próximas vezes). Se o Wi-Fi de casa estava ligado, ele cai enquanto a tela está aberta: o chip faz uma coisa ou outra | "Criando a rede do console..." e **B Cancelar** |
| Rede pronta | Sobe o servidor da página | Dois QR codes: **1. Entre na rede** (QR de Wi-Fi, a câmera do celular conecta sozinha) e **2. Abra a página**, mais nome, senha, endereço e PIN em texto; embaixo, "Aponte a câmera do celular para o código." |
| O hotspot não sobe | Desfaz o que ligou e devolve o Wi-Fi como estava | "Não deu para criar a rede do console." e "Feche e tente de novo.", com **B Voltar** |
| Celular conectado | — | "Celular conectado" e, depois, o que ele fez por último ("Recebido: Tetris (World).gb") e, embaixo, o acumulado da sessão sem zeros ("2 jogos recebidos · 1 capa"; se não couber numa linha, a forma curta "2 jogos · 3 capas · 2 saves · 1 apagado") |
| B | Desliga o servidor e o hotspot e devolve o Wi-Fi ao estado anterior (desligado, ou reconectado ao Wi-Fi de casa se estava ligado); se o celular mudou algo, a biblioteca é relida | "Desligando o Wi-Fi..." e volta para onde estava |
| B com um envio em andamento | Nada, até confirmar: fechar derruba o servidor e o arquivo se perde | Confirmação sozinha na tela: "Um envio está em andamento: <nome>. Fechar mesmo?", **A Fechar** (cor de perigo) ou **B Continuar**. Se o envio terminar com ela aberta, ela some |

O nome `insertOS-XXXX` usa o fim do MAC: dois consoles na mesma sala não se confundem. A senha evita caracteres ambíguos (l, 1, 0, o) para quem precisar digitar.

## Acesso

- **PIN de 6 dígitos**, de uso único. O QR code já leva o PIN na URL (`/?pin=...`); a página entra sozinha e tira o PIN da barra de endereço.
- Depois de usado, ou após 5 erros, o PIN muda (a tela mostra o novo). Um segundo celular usa o PIN novo.
- Quem acerta recebe um cookie de sessão (`HttpOnly`, `SameSite=Strict`) que vale até a tela fechar.
- O servidor só roda com a tela aberta. Fechar a tela derruba tudo; nada fica escutando na rede.

## Página do celular

| Aba | O que faz |
|---|---|
| **Jogos** | Lista por sistema, com **Buscar jogo** no topo: a busca filtra pelo nome em todos os sistemas (ignora maiúsculas e acentos) e mostra o sistema de cada resultado; com a busca ativa, os botões de sistema somem. Tocar num jogo abre: capa (Automática, Gerada, Do jogo no PICO-8, Do cartão se houver imagem), **Enviar imagem** (a página reduz para até 384 px e converte para PNG antes de mandar), saves e estados com **Baixar**, **Enviar save** (GB, GBC e GBA), **Apagar jogo** (com "apagar também os saves, a nota e o manual") e **Fechar** no fim (devolve o foco ao nome do jogo). Cada jogo mostra também as horas jogadas ("12 h · jogado há 3 dias") e "oculto"; o painel tem nome no console, versões anteriores do save, manual e nota e **Ocultar no console**. Ver [Biblioteca e saves](#biblioteca-e-saves) |
| **Enviar** | Vários jogos de uma vez, um por pedido, numa fila. O quadro do topo mostra o total ("2 de 5 · 18 MB"), a barra do lote inteiro e **Cancelar**, que aborta o envio atual e os que faltam (o servidor apaga o `.parcial`); cada arquivo tem a própria barra e o resultado. Escolher mais jogos no meio entra na mesma fila. Cada arquivo vai para a pasta do sistema pela extensão (`Roms/GB`, `GBC`, `GBA`, `PICO`). Recusa o que não é jogo, arquivo vazio e jogo que já está no cartão |
| **Fotos** | Capturas de tela do console (MENU + R1), em grade de duas colunas, da mais nova para a mais antiga, com o nome (do jogo ou "Biblioteca") e a data. Tocar abre a foto grande, com **Baixar** e **Apagar** (pede confirmação) e **Fechar**. Sem fotos: "Nenhuma foto ainda. No console, segure MENU e aperte R1 para guardar o que está na tela." Ver [Fotos](#fotos) |
| **Ajustes** | **Saves** (**Baixar todos os saves** e **Restaurar backup**, ver [Backup dos saves](#backup-dos-saves)), **Redes Wi-Fi do console** (ver [Redes Wi-Fi](#redes-wi-fi-do-console)), chave do SteamGridDB e **Baixar diagnóstico** (ver [Diagnóstico](#diagnóstico)). Chave da API do SteamGridDB: **Salvar chave** (vira **Trocar chave** com uma salva) e **Remover** (pede confirmação); mostra só o final da chave salva. Um texto explica que as capas são buscadas pelo console quando o Wi-Fi dele está ligado (Ajustes › Wi-Fi, no console), em Ajustes › Buscar capas ou Opções do jogo › Buscar capa: pela rede do console não há internet |
| **Ajustes** | No topo, o estado do console (versão, bateria, espaço livre), **Aparência** (tema e imagem do jogo), **Desempenho**, **Atualizar o insertOS** e **BIOS do GBA** (ver [Sistema](#sistema-estado-ajustes-bios-e-atualização)). Depois, **Redes Wi-Fi do console** (ver [Redes Wi-Fi](#redes-wi-fi-do-console)), chave do SteamGridDB e **Baixar diagnóstico** (ver [Diagnóstico](#diagnóstico)). Chave da API do SteamGridDB: **Salvar chave** (vira **Trocar chave** com uma salva) e **Remover** (pede confirmação); mostra só o final da chave salva. Um texto explica que as capas são buscadas pelo console quando o Wi-Fi dele está ligado (Ajustes › Wi-Fi, no console), em Ajustes › Buscar capas ou Opções do jogo › Buscar capa: pela rede do console não há internet |

Avisos e estados da página:

- **Relógio acertado.** Ao entrar, a página manda a hora e o fuso do celular sem a pessoa fazer nada. Só se o console mudou alguma coisa aparece o aviso "Relógio do console acertado." Ver [Relógio pelo celular](#relógio-pelo-celular).
- **Mudanças só no fechar.** Depois da primeira mudança na biblioteca (jogo enviado, capa trocada, enviada ou removida, save enviado ou restaurado, jogo apagado), fica fixo abaixo das abas: "As mudanças aparecem no console ao fechar Conectar celular." O launcher só relê a biblioteca ao fechar a tela.
- **Aviso no pé da tela** (`aria-live`): sucesso some em 3 s, com contorno verde; erro fica até ser tocado (no "×" ou em qualquer ponto do aviso), em fundo vermelho e com `role="alert"`.
- **Sessão encerrada.** Se um pedido volta 401 ou não tem resposta depois de já ter entrado (a tela do console fechou), a página volta ao PIN explicando: "A conexão com o console terminou. Abra Conectar celular de novo e escaneie o código." Na primeira entrada a mensagem não aparece. Envios em andamento param.

Mesma linguagem visual do launcher: zinc, Departure Mono (servida pelo console), cantos cortados, escuro por padrão e claro conforme o celular.

### Regras que valem para console e celular

Apagar, trocar capa e registrar recentes usam o mesmo código (`src/insertLauncher/biblioteca.c`) no launcher e no servidor:

- Apagar remove a ROM, a imagem da `Imgs`, a entrada nos recentes, a escolha de capa e, se pedido, os saves e estados `<nome>.*` de todos os cores.
- **Enviar save** grava `<nome>.srm` no core em uso (o do save existente; no GBA o Onion troca gpSP por mGBA em alguns jogos) ou no padrão do sistema (Gambatte, gpSP). O estado automático (`<nome>.state.auto`) sai do caminho: sem isso o `savestate_auto_load` carregaria o estado por cima do save novo. A página avisa: o jogo abre deste save.
- **Proteção contra save do jogo errado.** Um save é a memória do cartucho crua, sem nada que identifique o jogo; o que dá para conferir é o tamanho, que cada jogo define:
  - GB/GBC: o cabeçalho da ROM diz se o cartucho tem bateria (byte `0x147`) e o tamanho da RAM (`0x149`); o Gambatte grava exatamente esse tamanho. Saves de outros emuladores com o relógio no fim (até 48 bytes) são aceitos e cortados.
  - GBA: o tipo de save aparece como texto na ROM (`EEPROM_V`, `SRAM_V`, `FLASH_V`, `FLASH512_V`, `FLASH1M_V`); vale o tamanho do tipo ou 128 KB (o gpSP sempre grava 128 KB).
  - Recusado com o motivo: "tamanho errado para este jogo: ele usa 8 KB e o arquivo tem 32 KB. É de outro jogo?", "este jogo não grava saves no cartucho".
  - Não pega dois jogos com o mesmo tamanho de save (ex.: dois GB de 8 KB). Para isso existe a cópia anterior.
- **Cópia anterior.** Ao enviar um save, o save atual vira `<nome>.srm.bak` (e o estado automático, `<nome>.state.auto.bak`). A página mostra "Save anterior" com **Restaurar**, que devolve os dois.
- Envios chegam como `.<nome>.parcial` e só ganham o nome final inteiros: o launcher ignora ocultos, então um envio interrompido nunca vira cartucho quebrado. Sobras são limpas na próxima abertura.

## Biblioteca e saves

> 2026-10-08. Nome de exibição, horas jogadas, manual e nota, ocultar, backup e versões dos saves. Rotas em `src/insertServidor/rotas_biblioteca.c`; regras comuns ao launcher em `src/insertLauncher/biblioteca.c` e `atividade.c`. No console, ver [biblioteca-console.md](biblioteca-console.md).

### Onde cada coisa fica no cartão

| O quê | Onde | Por quê |
|---|---|---|
| Nome de exibição | `Roms/.insertos/nomes`, `<id>\t<nome>` por linha | Junto dos jogos: sobrevive a atualizações (que mexem em `.tmp_update`) e vai junto se as ROMs mudarem de cartão. O ponto inicial deixa a pasta fora da biblioteca |
| Jogos ocultos | `Roms/.insertos/ocultos`, um `<id>` por linha | Idem |
| Nota | `Roms/.insertos/jogos/<id>/nota.txt` (UTF-8, até 16 KB) | Uma pasta por jogo, legível por quem abrir o cartão no PC |
| Manual | `Roms/.insertos/jogos/<id>/manual/<arquivo>` | Idem; o nome do arquivo enviado é mantido ("Manual (2).pdf" se repetir) |
| Versões do save | `Saves/CurrentProfile/saves/.historico/<core>/<save>.srm/<AAAAMMDD-HHMMSS>.srm` (data UTC) | Ao lado dos saves, fora das pastas de core que o RetroArch lê |
| Horas jogadas | Só leitura: `Saves/CurrentProfile/play_activity/play_activity_db.sqlite` (playActivity do Onion) | — |

`<id>` é o caminho relativo a `Roms` ("GB/Tetris (World).gb"), o mesmo que a página usa. Os arquivos de texto são regravados por um temporário + `rename` (um corte de energia deixa o anterior inteiro); sem nenhuma linha, o arquivo sai.

### Nome de exibição

- O arquivo nunca muda: saves, capas (`Imgs/<arquivo>.png`) e recentes continuam pelo nome do arquivo. O nome escolhido vale no cartucho gerado, na pílula do nome, nas Opções, na ordenação e no salto por letra (L2/R2), e é o termo da busca de capas.
- Painel do jogo: **Nome no console** com o nome atual, o nome do arquivo embaixo ("Em branco, volta ao nome do arquivo."), **Limpar nome** (só preenche o campo: tira extensão, região e etiquetas entre parênteses ou colchetes e o ", The"; "Legend of Zelda, The - Link's Awakening (USA)" vira "Legend of Zelda - Link's Awakening") e **Salvar nome**. A pessoa confere antes de salvar.
- Regras: espaços nas pontas saem e repetidos viram um; até 127 bytes; UTF-8 válido, sem caracteres de controle. Igual ao nome do arquivo ou vazio: a linha sai de `nomes`.
- A busca da página acha pelo nome escolhido e pelo do arquivo.

### Horas jogadas

- Na lista, embaixo do nome: "12 h · jogado há 3 dias"; nada se o jogo nunca foi jogado (menos de 1 min) ou não há banco.
- Regra (página e console): menos de 1 h, "45 min"; até 10 h, "2 h 15 min"; depois, "12 h". Última partida por dias de calendário: "jogado hoje", "ontem", "há N dias", "há 1 mês", "há N meses", "há 1 ano", "há N anos". Na página conta o relógio do celular.
- Consulta: soma de `play_time` por `rom.file_path` e o maior `updated_at` (fim da partida). Partida em andamento (`play_time` nulo) não conta. Caminhos antigos absolutos (`/mnt/SDCARD/Roms/...`) também valem.
- A `libsqlite3` é aberta com `dlopen` (`libsqlite3.so.0`, a de `.tmp_update/lib`): sem ela ou sem o banco, nada aparece e nada quebra.

### Manual e nota

- **Adicionar fotos ou PDF** (vários de uma vez, com progresso): `.pdf`, `.jpg`, `.jpeg`, `.png`, `.gif`, `.webp`, `.heic`, `.heif`, até 64 MB cada. Cada arquivo tem **Ver** (foto num quadro por cima; PDF numa aba nova), **Baixar** e **Apagar** (pede confirmação).
- **Nota**: texto livre ("Senhas, dicas, onde você parou…"), **Salvar nota**; vazia apaga. No console ela aparece em Opções do jogo › Nota. O PDF não abre no console (por enquanto).
- Apagar o jogo com "apagar também os saves, a nota e o manual" leva a pasta inteira do jogo e o histórico de versões; sem marcar, a nota e o manual ficam (servem se o jogo voltar).

### Ocultar

- **Ocultar no console** (seção "No console" do painel): o jogo sai do carrossel, mas continua no cartão com saves, capa, nota e nome. Na lista da página ele continua, com o nome em cinza e "oculto"; o painel avisa e o botão vira **Mostrar no console**.
- No console, Opções do jogo › Ocultar jogo, com confirmação. Mostrar de novo só pelo celular.
- Um sistema com todos os jogos ocultos some do L1/R1, como um sistema sem jogos. Todos ocultos: "Todos os jogos estão ocultos. Mostre de novo pelo celular, no painel de cada jogo.", com **A Conectar celular**.

### Versões do save

- Além do "Save anterior" (`.bak`), o console guarda as últimas **5 versões** de cada `.srm`, com a data. Entra uma versão quando o save muda: no envio pela página (o save de antes e o novo), ao restaurar uma versão ou um backup, e no `runtime.sh` antes e depois de cada jogo (`insertLauncher --historico <rom>`; antes do jogo pega saves copiados por fora). Conteúdo igual a uma versão guardada não repete.
- Limite total de **16 MB** na pasta `.historico`: passou, saem as versões mais antigas de qualquer jogo. Por save, sai a mais antiga, nunca a que acabou de entrar (com o relógio atrasado ela teria a data mais antiga).
- Painel do jogo, em Saves: "Versões anteriores", da mais nova para a mais antiga ("8 de out. de 2026, 12:59 · 8 KB"), com **Baixar** e **Restaurar**; a igual ao save de agora aparece como "atual", sem Restaurar. Só aparece quando há alguma versão diferente da atual.
- Restaurar uma versão faz o mesmo que enviar um save: o atual vira "Save anterior" e o estado automático sai do caminho.

### Backup dos saves

- **Baixar todos os saves** (Ajustes › Saves): `insertOS-saves-<AAAA-MM-DD-HHMM>.zip`, com `saves/<core>/*.srm`, `saves/<core>/*.rtc` e `states/<core>/*.state.auto` de todos os cores, na árvore de `Saves/CurrentProfile`, mais um `LEIAME.txt`. Ficam de fora as cópias anteriores (`.bak`), o histórico e os outros estados. Zip *stored* em streaming, o mesmo gerador do diagnóstico (`zip_transmitir`).
- **Restaurar backup**, em dois passos:
  1. O zip vai para o console (com barra de progresso) e é conferido: nada muda ainda. A página pergunta: "Restaurar 4 arquivos de 2 jogos? Os saves de agora ficam guardados como cópia anterior. 3 arquivos ficam de fora (a lista está na página)."
  2. Confirmado, o console aplica. Cada arquivo substituído vira `.bak`, como no envio de um save. Save restaurado sem o estado automático junto: o estado de agora sai do caminho (senão ele entraria por cima).
- O que entra: as três últimas partes do caminho têm de ser `saves/<core>/<save>.srm|.rtc` ou `states/<core>/<save>.state.auto` (aceita uma pasta em volta, como a que o celular cria ao recompactar), de um jogo da biblioteca; `.srm` passa pela mesma conferência de tamanho do envio de um save (o que pega save de outro jogo). Limites: `.srm` 1 MB, `.rtc` 64 bytes, estado 8 MB, zip 256 MB, 8192 arquivos.
- O que fica de fora, com o motivo listado na página: fora de `saves/` e `states/`, não é save, jogo que não está no cartão, tamanho errado, jogo sem bateria, arquivo corrompido (CRC), compactação não suportada. `__MACOSX`, ocultos e o `LEIAME.txt` são ignorados sem aviso.
- Lê zip *stored* e *deflate* (zlib, que o toolchain e o cartão têm em `miyoo/lib`). Zip64 e arquivo com senha: recusados. Descompactar nunca passa do tamanho declarado (zip bomba para no primeiro bloco a mais).
- O zip conferido espera a confirmação em `Saves/CurrentProfile/.backup-restaurar.zip`, com um token; outro envio ou o fim da restauração o apagam, e a abertura do servidor limpa sobras.

### Rotas

| Rota | Faz |
|---|---|
| `GET /api/biblioteca` | Cada jogo ganha `original` (nome do arquivo limpo), `nome_proprio`, `oculto`, `nota`, `manual` (quantos arquivos) e, se jogado, `segundos` e `ultima` |
| `GET /api/jogo?jogo=` | `{"nota","manual":[{arquivo,tamanho,tipo}],"versoes":[{core,save,versao,tamanho,data,atual}]}` |
| `POST /api/jogo/nome` | `jogo`, `nome` → `{"nome","nome_proprio"}` |
| `POST /api/jogo/ocultar` | `jogo`, `oculto=1\|0` |
| `POST /api/jogo/nota` | `jogo`, `nota` (vazia apaga) |
| `POST /api/jogo/manual?jogo=` | multipart, vários arquivos → `{"recebidos","arquivos":[{nome,erro}]}` |
| `GET /api/jogo/manual?jogo=&arquivo=[&baixar=1]` | o arquivo, `inline` ou anexo |
| `POST /api/jogo/manual/apagar` | `jogo`, `arquivo` |
| `GET /api/saves/versao?jogo=&core=&versao=` | a versão como anexo ("Tetris 20261008-173200.srm") |
| `POST /api/saves/versao/restaurar` | `jogo`, `core`, `versao` |
| `GET /api/saves/backup` | o zip |
| `POST /api/saves/backup/analisar` | multipart (o zip) → `{"arquivos","jogos","substitui","total_ignorados","ignorados":[{nome,motivo}],"token"}` |
| `POST /api/saves/backup/restaurar` | `token` → `{"restaurados","jogos","ignorados",...}`; 404 se o token não vale mais |

Sem sessão, 401. Nomes de arquivo passam por `nome_seguro` (sem `/`, `\`, ponto inicial ou controle); manual só da pasta do jogo e sem links. Mudanças de nome, oculto, versões e backup contam como mudança na biblioteca (`seq`): o launcher relê ao fechar a tela. Envios do manual e do backup aparecem em `enviando` no status.

## Relógio pelo celular

O Miyoo não tem rede com internet no Conectar celular, e o relógio dele se perde (sem bateria de RTC no Mini, ou depois de tempo desligado). O celular sabe a hora certa: ao entrar (depois do PIN, ou ao recarregar a página com a sessão), a página manda `POST /api/relogio` com:

| Campo | Valor |
|---|---|
| `agora` | `Date.now()`: milissegundos desde 1970, UTC |
| `minutos` | deslocamento do fuso em minutos **a leste** do UTC: `-new Date().getTimezoneOffset()` (Brasília: `-180`) |
| `fuso` | nome IANA (`Intl.DateTimeFormat().resolvedOptions().timeZone`, ex. `America/Sao_Paulo`); só vai para o registro |

O servidor responde `{"ajustado":true|false}`:

- **Hora**: só muda se a diferença passar de **2 minutos** (evita mexer por causa da latência ou de um celular um pouco adiantado). Acerta o relógio do sistema (`settimeofday`) e o RTC (`/dev/rtc0`, em UTC, como o app Clock do Onion faz com `hwclock --utc -w`).
- **Fuso**: o busybox do Miyoo não tem `zoneinfo`; o Onion guarda o fuso como TZ POSIX em `.tmp_update/config/.tz`, que o `runtime.sh` passa aos jogos (`TZ=$TZ_VALUE`) e o Tweaks lê. O servidor grava no mesmo formato do Tweaks (`UTC`, `UTC+03:00`, `UTC-05:30`) em `.tz` e `.tz_sync` (o automático, que o Tweaks devolve ao desligar o fuso manual). **No POSIX o sinal é invertido**: `UTC+3` quer dizer 3 h a **oeste** do UTC (hora local = UTC − 3). Então Brasília (`minutos=-180`) vira `UTC+03:00` e a Índia (`minutos=330`) vira `UTC-05:30`. Só grava se o deslocamento mudou; com `.tmp_update/config/.manual_tz` (fuso escolhido à mão no Onion) o fuso fica como está.
- Fuso fixo, sem horário de verão: a próxima conexão acerta de novo.
- O launcher relê o `.tz` a cada 10 s (o relógio do topo muda com a tela aberta). Antes ele não lia o fuso e mostrava UTC.
- Cada ajuste vai para o registro (`logs/insertServidor.log`) e o console mostra "Relógio acertado" como último evento.
- Recusa (400): hora fora de 2020–2100, fuso fora de ±14 h ou campos ausentes.
- **Só o aparelho muda o relógio**: o `insert_conectar.sh` passa `--relogio`. Sem ele, nada muda. Com `INSERT_RELOGIO_ARQ=<arquivo>` (simulador, `make run`, testes) o servidor **nunca** mexe no relógio do sistema, mesmo com `--relogio`: anota no arquivo o que faria (`hora=<epoch> diferenca_ms=<ms>`, `fuso=<TZ> iana=<nome>`).

## Redes Wi-Fi do console

Na aba Ajustes, a seção "Redes Wi-Fi do console" lista as redes salvas (só o nome), adiciona (nome e senha, com **Mostrar**/**Ocultar** a senha) e esquece (pede confirmação). Texto: "O Conectar celular sempre usa a rede do console; estas redes são para a internet do console (capas)." A página só grava: o console entra na rede quando o Wi-Fi dele estiver ligado (Ajustes › Wi-Fi). Senha vazia salva rede aberta, depois de confirmar ("Salvar <nome> como rede aberta, sem senha?"). Uma rede com o mesmo nome é substituída ("Senha da rede atualizada.").

- `GET /api/redes` → `{"redes":[{"id":"<ssid em hex>","nome":"..."}]}`, na ordem do arquivo, sem repetir.
- `POST /api/redes` com `nome`, `senha` → `{"atualizada":true|false}`.
- `POST /api/redes/esquecer` com `id` (hex) → 404 se não houver.
- Validação (página e servidor): nome de 1 a 32 **bytes**, sem caracteres de controle (acento conta 2); senha de 8 a 63 caracteres ASCII visíveis ou espaço, ou vazia.

**Formato**: o mesmo `/appconfigs/wpa_supplicant.conf` que o `insert_wifi.sh` lê e grava, com as mesmas regras:

```
ctrl_interface=/var/run/wpa_supplicant
update_config=1

network={
	ssid=43617361203547
	psk="senha da rede"
}

network={
	ssid=436166c3a9
	key_mgmt=NONE
}
```

- SSID em hex (qualquer byte, sem escapar nada), `psk="..."` ou `key_mgmt=NONE`, um bloco por rede no fim do arquivo (como o `gravar_rede()` do script).
- Tirar uma rede segue o `remover_do_conf()` do script, inclusive nas linhas em branco; o SSID entre aspas (conf antigo) também é reconhecido, com os escapes do `hexdesc()` (`\xNN`, `\t`...).
- Sem `ctrl_interface=` no arquivo, ele entra no topo (`garantir_conf()`); arquivo vazio ou ausente começa com o conteúdo de `res/wpa_supplicant.reset`.
- Grava num `.tmp` (permissão 600), `fsync`, `rename` e `sync`. Arquivo maior que 64 KB é recusado.
- Conferido no PC: o resultado do servidor é idêntico, byte a byte, ao das funções do script (`gravar_rede`, `remover_do_conf`, `salvas_hex`) com o awk do busybox.
- Durante o Conectar celular o cliente Wi-Fi está parado (o chip faz hotspot); ao fechar, o `wpa_supplicant` sobe de novo com o arquivo e já vê as redes novas.

## Fotos

- Pasta: `/mnt/SDCARD/Screenshots`, onde o keymon grava as capturas do MENU + R1 (`<jogo>_000.png`, `insertLauncher_000.png` na biblioteca).
- `GET /api/fotos` → `{"fotos":[{"nome","tamanho","data"}]}`, da mais nova para a mais antiga (data de modificação).
- `GET /api/foto?nome=<arquivo>` serve o PNG; com `baixar=1`, como anexo. A miniatura é o próprio arquivo, reduzido pelo navegador (`loading="lazy"`, recorte 4:3).
- `POST /api/foto/apagar` com `nome`.
- Só arquivos `.png` comuns da própria pasta: nada de `/`, `..`, ocultos, subpastas ou links (400 para nome inválido, 404 para o que não existe).

## Diagnóstico

**Baixar diagnóstico** (Ajustes) baixa `insertOS-diagnostico-<AAAA-MM-DD-HHMM>.zip` (`GET /api/diagnostico`):

- `diagnostico.txt` (o resumo que o boot grava em `.tmp_update/logs/`), a pasta `.tmp_update/logs/` em `logs/` (até duas subpastas) e um `LEIAME.txt` dizendo quando foi gerado e o que foi cortado.
- Limites: 4 MB por arquivo (maior que isso vai só o final, a parte mais recente) e 20 MB no total (os mais recentes primeiro; o que não cabe fica listado no LEIAME).
- Zip feito no próprio servidor, sem dependência: método *stored* (sem compressão), CRC32 calculado numa primeira passada, envio em streaming com `Content-Length` exato numa segunda. Nomes em UTF-8.


A página só guarda a chave; a busca de capas saiu dela. Na rede do console não há internet, então quem busca é o próprio console, com o Wi-Fi de casa ligado, em Ajustes › Buscar capas (todos os jogos sem capa) ou Opções do jogo (Y) › Buscar capa.

- `GET /api/sgdb` responde `{"final":"<últimos 4 caracteres>"}` (vazio sem chave); a chave nunca volta inteira.
- `POST /api/sgdb` com `chave=<texto>` grava (só letras, números, `-` e `_`; arquivo com permissão 600); com `chave=` vazia, remove. O campo da página é obrigatório: remover só pelo botão **Remover**.
- Saíram (2026-10-07): a busca no painel do jogo, as capas automáticas com **Parar** e as rotas `/api/sgdb/buscar`, `/api/sgdb/grades`, `/api/sgdb/imagem`, que chamavam o `curl`. O pacote de certificados `.tmp_update/etc/ssl/cacert.pem` continua no cartão para a busca pelo console.

## Sistema: estado, ajustes, BIOS e atualização

Adicionado em 2026-10-08 (alpha.4). Fica no topo da aba Ajustes e no painel do jogo. Rotas em `src/insertServidor/rotas_sistema.c`; `GET /api/sistema` traz tudo de uma vez:

```
{"versao":"v0.1.0-alpha.3","bateria":87,"carregando":false,"livre":<bytes>,"total":<bytes>,
 "bios":{"estado":"original|embutida|diferente","opcao":"auto|builtin|official|"},
 "atualizacao":{"etapa":"nada|recebendo|preparando|confirmar|pronta|erro","feito":<bytes>,"total":<bytes>,
                "atual":"v…","nova":"v…","erro":"…"},
 "ajustes":{"tema":"escuro|claro","imagem":"pixel|cheia","desempenho":"economia|equilibrado|maximo",
            "jogos":{"GBA/Jogo.gba":"maximo"}}}
```

`bios` e `atualizacao` só aparecem com `--raiz` (o cartão; `/mnt/SDCARD` no aparelho). Sem ela, as rotas da BIOS e da atualização respondem 404 "Indisponível neste console.": no PC tudo escreve só dentro da pasta passada em `--raiz`.

### Estado do console

Cartão "Console" no topo de Ajustes: **Versão** (`.tmp_update/onionVersion/version.txt`), **Bateria** (o `/tmp/percBat` do batmon, como o launcher; "· carregando" pela mesma consulta do `battery_isCharging` do Onion: `axp_test` no Mini Plus, GPIO 59 no Mini, guardada por 5 s) e **Livre** ("12,3 GB de 29,7 GB", `statvfs` do cartão) com a barra do espaço usado. Abaixo de 512 MB livres a barra fica vermelha e aparece "Pouco espaço no cartão. Apague jogos que não usa para caber outros e as atualizações."

**Enviar confere o espaço antes de começar.** Ao escolher jogos, a página pede o estado e soma os jogos escolhidos com o que ainda falta da fila; se não couber (deixando 32 MB para saves e capturas), nada entra na fila e o erro fica: "Não cabe no cartão. Estes 3 jogos somam 48,0 MB e há 20,0 MB livres. Apague jogos que não usa ou escolha menos." Sem resposta do console, segue (o servidor recusa o que não couber).

### Ajustes espelhados

O celular grava **nos mesmos arquivos e no mesmo formato** que o console usa:

| Ajuste | Onde | Formato |
|---|---|---|
| Tema (Escuro, Claro) | estado do launcher (`.tmp_update/config/insertLauncher.state`) | linha `tema<TAB>escuro\|claro`; as outras linhas ficam como estão |
| Imagem do jogo (Pixel perfect, Tela cheia) | o mesmo estado | linha `imagem<TAB>pixel\|cheia` (como o `gravar_imagem` do menu rápido) |
| Desempenho geral (Economia, Equilibrado, Máximo) | `insertLauncher.state.desempenho` | linha `*<TAB><perfil>` (como o `gravar_escolha` do menu rápido; o `desempenho.sh qual` lê igual) |
| Desempenho do jogo (painel do jogo) | o mesmo arquivo | linha `<caminho da ROM><TAB><perfil>`; "Igual ao geral" apaga a linha (o "Perfil por jogo: Não") |

- Rotas: `POST /api/sistema/ajustes` com `tema`, `imagem` e/ou `desempenho`; `POST /api/sistema/desempenho` com `jogo` (id da página, "GBA/Jogo.gba") e `perfil` (vazio = geral). Valor fora da lista: 400; jogo que não existe, com `..`, oculto ou com caractere de controle: 404. Ambas devolvem `{"ajustes":{…}}`.
- Na página: botões lado a lado (o escolhido preenchido) com uma linha que explica o valor; tema e imagem mostram "Vale no console ao fechar Conectar celular." e acendem o aviso fixo de mudanças. No painel do jogo, **Desempenho** fica logo abaixo da capa: "Igual ao geral (Equilibrado)", Economia, Equilibrado, Máximo.
- **Quando vale no console**: o launcher grava o estado dele ao abrir o Conectar (o celular parte do que está na tela) e, ao fechar, relê só as linhas `tema` e `imagem` (`reler_aparencia`), sem mexer no foco das pilhas; o tema novo é aplicado na hora. Também relê se o console desligar com a tela aberta, antes de gravar o estado. O desempenho geral vale na hora (o servidor roda `desempenho.sh aplicar`, como o menu rápido); o de um jogo vale ao abrir o jogo (o `runtime.sh` já aplica).

### BIOS do GBA

- O gpSP do insertOS vem com `gpsp_bios = "auto"` (`Saves/CurrentProfile/config/gpSP/gpSP.opt`): ele usa a BIOS original se achar `BIOS/gba_bios.bin` no cartão (o `system_directory` do RetroArch) e, sem ela, a embutida. **Não precisa mudar opção do core.** Se a pessoa pôs `builtin` no menu do RetroArch, a página explica onde voltar para Automática.
- **Enviar BIOS** (`POST /api/sistema/bios`, multipart): o corpo maior que 24 KB é recusado sem chegar ao cartão (413). O arquivo chega como `BIOS/.gba_bios.bin.parcial`, e só vira `gba_bios.bin` se tiver **16 KB** e o **MD5 `a860e8c0b6d573d191e4ec7db1b1e4f6`** (o mesmo dos `.info` do RetroArch).
- **Hash errado: recusa** (decidido). Uma BIOS modificada ou de outro aparelho pode travar jogos sem aviso, e quem envia quase sempre quer a original. Mensagem: "Este arquivo tem o tamanho certo, mas não é a BIOS original do GBA (o código de conferência MD5 não bate). Uma BIOS modificada pode travar jogos, então o console continua com a embutida." Tamanho errado: "Este arquivo não é a BIOS do GBA: ela tem 16 KB e ele tem 120 KB." (a página já confere o tamanho antes de mandar).
- Estado: "Usando a BIOS original." (ponto verde), "Usando a embutida do emulador." ou, com um `gba_bios.bin` que não é o original posto à mão, "O cartão tem um gba_bios.bin que não é o original. Envie o original ou remova." **Remover** (`POST /api/sistema/bios/remover`, pede confirmação) volta à embutida.
- O insertOS **nunca distribui a BIOS**: a atualização pelo celular recusa um zip que traga `BIOS/gba_bios.bin`, e nenhuma BIOS entra no repositório (o teste usa `INSERT_BIOS_MD5` com um arquivo qualquer de 16 KB).

### Atualizar o insertOS pelo celular

A pessoa baixa no celular o `insertOS-v….zip` da página de versões e envia em Ajustes › Atualizar o insertOS. O console confere tudo antes de mudar qualquer coisa, mostra a versão atual e a nova e só instala ao reiniciar, pelo mesmo instalador de quando o zip é extraído por cima no computador (modo atualização: mantém jogos, saves e ajustes).

| Etapa | A página mostra |
|---|---|
| Nada | Texto curto e **Escolher zip**. Antes de enviar, confere a extensão e o espaço (cerca de 2× o zip + 64 MB): "Falta espaço no cartão: a atualização precisa de cerca de 900 MB livres e há 300 MB. Apague alguns jogos e tente de novo." |
| Enviando | "Enviando o zip… 45% de 403 MB", barra, "Deixe esta página e o Conectar celular abertos até terminar." e **Cancelar**. O console mostra "Recebendo atualização do insertOS" |
| Preparando | "Conferindo e preparando… 60%", barra e **Cancelar**; "Nada muda até você confirmar." |
| Confirmar | "Agora: v0.1.0-alpha.3 / Nova: v0.1.0-alpha.4", "Ao reiniciar, o console instala a versão nova. Jogos, saves e ajustes continuam." (mesma versão: "Instalar de novo repara o sistema."), **Instalar ao reiniciar** e **Cancelar** |
| Pronta | "insertOS v0.1.0-alpha.4 pronto para instalar. Feche o Conectar celular e reinicie o console: segure POWER para desligar e ligue de novo." e **Desfazer** (pede confirmação). O console mostra "Atualização pronta: reinicie o console". Reabrir o Conectar antes de reiniciar mostra esta etapa de novo |
| Erro | O motivo (fica), e **Escolher outro zip** |

Rotas: `POST /api/sistema/atualizacao` (multipart, um zip), `GET /api/sistema/atualizacao` (a página consulta a cada segundo na preparação), `POST /api/sistema/atualizacao/instalar`, `POST /api/sistema/atualizacao/cancelar` (na preparação, no confirmar, no erro e na pronta).

**Como o cartão nunca fica pela metade:**

1. O zip chega em `<raiz>/.insertOS-atualizacao/pacote.zip.parcial` e só ganha o nome final inteiro. Recusado antes de receber se passar de 1 GB ou não couber (507).
2. **Preparar** (uma thread, com progresso): lê a lista central do zip e recusa, com o motivo, zip que não é zip ou chegou cortado; zip64, em partes ou com senha; compressão que não seja stored/deflate; caminho com `..`, absoluto, com `\`, `//` ou caracteres proibidos no FAT32; link simbólico ou arquivo especial; arquivos sobrepostos (a zip bomba sem recursão); mais de 4096 arquivos; arquivo em `Roms/`, `Saves/` ou `Screenshots/` (sem diferenciar maiúsculas, como o FAT32); `BIOS/gba_bios.bin`; e zip sem `miyoo/app/MainUI`, `miyoo/app/.tmp_update/install.sh` e `miyoo/app/.tmp_update/onion.pak` ("Este zip não é uma atualização do insertOS"). **Limite descompactado** de 1,5 GB (o release tem ~470 MB) e o espaço livre (+64 MB). Extrai tudo para `.insertOS-atualizacao/novo/` com o zlib (deflate cru), sem nunca escrever mais que o tamanho declarado de cada arquivo, arquivo novo com `O_EXCL|O_NOFOLLOW` (repetido = erro), conferindo o CRC32. O `.tmp_update/` da raiz do zip (o começo de uma instalação do zero) fica de fora: o `runtime.sh` atual continua o mesmo.
3. **Versão**: `miyoo/app/.tmp_update/version.txt` do zip (o Makefile põe ali desde a alpha.4; o `install.sh` o apaga ao fim) ou, nos zips até a alpha.3, de dentro do `onion.pak` (um 7z), com o `7z` do sistema instalado (`.tmp_update/bin/7z`; nunca um binário do zip recebido): `7z e -so onion.pak .tmp_update/onionVersion/version.txt`. SemVer com pré-release (`alpha.10` > `alpha.9`; a final vem depois das pré). Versão anterior à instalada: recusa ("Para voltar a uma versão antiga, instale pelo computador."); a mesma: aceita (repara).
4. **Instalar ao reiniciar**: pede bateria de pelo menos 20% ou o console na tomada. Move os arquivos já prontos com `rename()` (no mesmo cartão, não copia nada), numa ordem em que um corte de energia no meio deixa o sistema atual funcionando: primeiro o que não dispara nada (`RetroArch/retroarch.pak`, temas, `BIOS/…`, `miyoo354/app/MainUI`); depois a pasta `miyoo/app/.tmp_update` inteira, num rename só (uma sobra de tentativa anterior sai antes); `sync`; por último o `miyoo/app/MainUI`, **a marca de "atualização pronta"**: o `check_installer` do `runtime.sh` só roda o instalador quando a pasta e esse script existem. Se o MainUI estiver montado (bind mount do MainUI de fábrica), o `rename` falha com EBUSY e nada é escrito por cima; a pasta sai e "Nada mudou".
5. No próximo boot o `runtime.sh` acha o instalador e o `install.sh` roda em modo atualização (há `onionVersion`), como ao extrair o zip por cima.

Ao subir, o servidor apaga sobras de uma sessão anterior (zip ou preparação pela metade, BIOS chegando); uma atualização já no lugar fica. **Desfazer** tira primeiro a marca (`miyoo/app/MainUI`), depois o resto (`miyoo/app/.tmp_update`, `miyoo354/app/MainUI`, `RetroArch/retroarch.pak` e `ra_package_version.txt`).

Extração: zlib do sistema, ligado dinamicamente (`-lz`). A toolchain tem os cabeçalhos e o cartão tem a `libz.so.1` em `miyoo/lib` (que o `curl` e a `libpng` já usam; o `insert_conectar.sh` põe essa pasta no `LD_LIBRARY_PATH`). Escolhido em vez do `7z`/`unzip` do aparelho para controlar cada caminho (o p7zip antigo já teve falhas com links), os limites e o progresso. O `7z` só lê a versão dos zips antigos.

### Página na tela inicial (PWA)

A página é instalável: `manifest.webmanifest` (nome, `display: standalone`, `start_url` e `scope` `/`, fundo e `theme_color` zinc-950), ícones 192 e 512 (o 512 também `maskable`) e `apple-touch-icon` 180, gerados do cartucho da marca por `tools/marca/gerar_marca.py` (`icone_app`): fundo zinc-950 cheio, cartucho em escala inteira, sem laranja. `theme-color` escuro e claro conforme o celular, `apple-mobile-web-app-capable`, título "insertOS" e barra de status translúcida (a página desce o topo pela `safe-area`). Manifest e ícones são públicos (o navegador os pede sem o cookie). **Sem service worker**: a página só funciona conectada ao console e nada da API é guardado.

Como adicionar (com o celular na rede do console e a página aberta):

- **iPhone (Safari)**: Compartilhar › **Adicionar à Tela de Início** › Adicionar. Abre em tela cheia, sem a barra do Safari.
- **Android (Chrome)**: menu ⋮ › **Adicionar à tela inicial** (ou Instalar app). Como a página é `http` (sem certificado na rede do console), o Chrome pode criar só um atalho que abre numa aba.

O ícone abre `http://192.168.100.100/`, o endereço do console: funciona quando o celular está na rede do console (Conectar celular aberto). A sessão vale até a tela fechar, então ao abrir pelo ícone a página pede o PIN que está na tela do console.

## Prévia e imagem da capa

- O painel do jogo mostra o **cartucho com a capa**, desenhado num `canvas` com as regras do launcher: o mesmo molde (`/api/cartucho`, os PNG de `res/` do launcher), a mesma área do label, recorte pelo centro e, sem capa, o nome em Departure Mono sobre a cor da paleta escolhida pelo CRC32 do nome. Muda na hora ao trocar a capa. Limite: o label do `.p8` em texto (não `.p8.png`) aparece como gerado na prévia.
- **Remover imagem** apaga a imagem enviada da pasta `Imgs`; se ela era a capa escolhida, o cartucho volta à automática.

## Arquitetura

```
launcher ──fork──> insert_conectar.sh ──> rede do console (hostapd + dnsmasq em wlan1)
   │                     └──> insertServidor (CivetWeb, porta 80)
   │                               │
   └── lê a cada 250 ms ── /tmp/insert_conectar   (etapa, rede, senha, url, erro)
                           /tmp/insert_servidor   (pin, celulares, seq, evento, enviando,
                                                   jogos, capas, saves, apagados)
```

- `etapa=rede` enquanto o hotspot sobe, `etapa=pronto` com `rede`, `senha` e `url`, `etapa=erro` com `erro`. No erro o script continua vivo até o SIGTERM, para a tela mostrar o motivo.
- Wi-Fi de casa: o script anota se o cliente (`wpa_supplicant` com IP em `wlan0`) estava ligado ao abrir. Ao subir o hotspot ele o derruba; ao fechar (ou se o hotspot falhar), reconecta com o `/appconfigs/wpa_supplicant.conf`. Se estava desligado, desliga o rádio.
- No simulador, `INSERT_FALHA=1` simula o hotspot sem subir (tela de erro).

Status do servidor (`/tmp/insert_servidor`, `chave=valor` por linha, gravado num temporário e renomeado):

| Chave | Valor |
|---|---|
| `pin` | PIN atual (6 dígitos) |
| `celulares` | sessões abertas |
| `seq` | conta mudanças na biblioteca (ver abaixo) |
| `evento` | o que o celular fez por último ("Recebido: Tetris (World).gb") |
| `enviando` | nome do arquivo chegando agora (jogo, imagem ou save); vazio sem envio. Entra quando o arquivo começa e sai quando o pedido termina, completo, recusado ou com a conexão caída. Com envios simultâneos, o que começou por último; quando ele termina, volta ao que ainda está chegando. O launcher usa para pedir confirmação antes de fechar a tela |
| `jogos` | jogos recebidos na sessão |
| `capas` | capas trocadas, enviadas ou imagens removidas |
| `saves` | saves enviados ou restaurados (recusados não contam) |
| `apagados` | jogos apagados |

- `static/build/.tmp_update/script/network/insert_conectar.sh`: cria a rede do console, sobe o servidor e espera o SIGTERM do launcher. Ao sair, desliga o servidor e o hotspot e devolve o Wi-Fi como estava (desligado, ou de volta à rede de casa se já estava ligado).
- `src/insertServidor/`: o servidor (C, CivetWeb sem SSL/CGI/Lua) e a página (`res/conectar/index.html`, HTML único sem dependências externas).
- O launcher só desenha o que lê nos dois arquivos. Se o script morrer, a tela mostra erro; se travar, o launcher encerra o grupo de processos após 5 s.
- `seq` no status do servidor conta mudanças na biblioteca: com `seq > 0`, o launcher reescaneia ao fechar a tela, mantendo o foco de cada sistema no mesmo jogo.
- A chave do SteamGridDB vai para `.tmp_update/config/steamgriddb.key` (600). O hotspot guarda nome e senha em `.tmp_update/config/insert_hotspot`. A rota antiga `/api/wifi` (uma rede só, que apagava as outras) saiu em 2026-10-07; desde 2026-10-08 as redes voltam pela seção "Redes Wi-Fi do console", que guarda várias no formato do `insert_wifi.sh`.
- Argumentos do servidor para os recursos de 2026-10-08: `--wifi <wpa_supplicant.conf>`, `--fotos <pasta>`, `--logs <pasta>` (zip), `--log <arquivo>` (registro do que mudou no sistema), `--fuso <.tz>` e `--relogio`. O simulador (`tools/simulador/conectar.sh`) usa a pasta de dados dele para tudo e `INSERT_RELOGIO_ARQ=<dados>/relogio.txt`.

## Fora do escopo desta etapa

- Enviar save de PICO-8 (o fake-08 grava dados do cartucho de outro jeito; baixar funciona).
- Internet na rede do console (o hotspot não repassa a conexão de casa).

## Verificado e não verificado

- 2026-10-07 (só hotspot): telas de espera, pronta e erro nos dois temas pelo simulador; launcher e servidor sob AddressSanitizer; rotas removidas respondendo 404 e a chave (salvar, trocar, remover, recusar inválida) por curl e pela página no Chrome headless.
- Verificado no PC (simulador): telas do console nos dois modos, QR codes decodificados (OpenCV), página no Chrome em tela de celular nos dois temas, envio de jogo e de imagem pela página, API com entradas hostis (travessia de caminho, nomes ocultos, campos longos, multipart truncado) sob AddressSanitizer, fluxo ponta a ponta (envio pelo celular → biblioteca relida ao fechar).
- Página (revisão de UX de 2026-10, W1 a W9) no Chrome headless em 390×844, temas escuro e claro: busca, Fechar, aviso de mudanças, erro que fica e sucesso que some, envio com total e Cancelar (sem `.parcial` no cartão), sessão encerrada por 401 e por servidor parado. Status `enviando` e contadores com curl (envio completo, simultâneo e interrompido) sob AddressSanitizer.
- 2026-10-08 (relógio, redes, fotos, diagnóstico): servidor sob AddressSanitizer/UBSan (sem erros nem vazamentos) com curl em todas as rotas novas: 401 sem sessão, relógio em modo arquivo (diferença de 1 min ignorada, 1 h ajustada, fusos −180/+330/0, entradas inválidas → 400), redes (adicionar, atualizar, aberta, esquecer, inválidas → 400, conf maior que 64 KB, bloco sem fim, conf ausente e sem `ctrl_interface`), comparação byte a byte com as funções do `insert_wifi.sh`, fotos (listar, baixar, apagar, `..`, `/`, link, subpasta, oculto → 400/404), zip (`unzip -t` e `zipfile` do Python conferem o CRC; final de 4 MB igual ao do arquivo; acima de 20 MB; quatro downloads ao mesmo tempo; download interrompido; pasta ausente). Página no Chrome headless em 390×844, temas escuro e claro, fuso de São Paulo: sem erros de JS, aviso do relógio, grade de fotos, foto aberta, apagar com foco na seguinte, redes, erro de senha que fica, alvos de toque ≥ 44 px. Build ARM sem avisos.
- 2026-10-08 (biblioteca e saves): servidor sob AddressSanitizer/UBSan (sem erros nem vazamentos) com curl em todas as rotas novas: 401 sem sessão nas 12; 400 para campos ausentes, nome com tab, byte inválido em UTF-8, nome de 200 bytes, nota acima de 16 KB e com caractere de controle, `oculto=2`; 404 para jogo com `..`, arquivo do manual com `../`, `nota.txt`, link simbólico, versão com `../` e core `..`; manual `.exe` e nome oculto recusados; nome repetido vira "(2)". Versões: envio cria versão, conteúdo repetido não, restaurar volta o conteúdo e guarda `.bak`, limite de 5 por save, `insertLauncher --historico`. Backup: `unzip -t` sem erros; restaurar o próprio zip (stored) e um zip deflate com pasta em volta, `__MACOSX`, `LEIAME`, save de jogo sem bateria, de tamanho errado, de jogo ausente, `../../etc/passwd.srm`; zip bomba (declara 8 KB, abre 10 MB) parado; CRC errado, não-zip, vazio, token errado ou já usado. Apagar com e sem saves. Página no Chrome headless em 390×844 nos dois temas, sem erros de JS: lista com horas e "oculto", painel completo, foto do manual, jogo oculto pela busca, "Limpar nome", restaurar backup com a lista do que ficou de fora. Build ARM sem avisos.
- **Não verificado no aparelho** (biblioteca e saves): a `libsqlite3.so.0` do cartão pelo `dlopen`, a `libz.so.1` de `miyoo/lib` para o servidor, o `--historico` no `runtime.sh`, o tempo de restaurar um backup grande no cartão, PDF e foto HEIC do manual no Safari do iPhone.
- 2026-10-08 (sistema: estado, ajustes, BIOS, atualização, PWA): servidor sob AddressSanitizer/UBSan (sem erros nem vazamentos) com curl em todas as rotas novas: 401 sem sessão; ajustes e desempenho com valores inválidos (400), jogo com `..`, inexistente ou com TAB (404), arquivos gravados conferidos com o `desempenho.sh qual`; BIOS de 10 bytes, de 200 KB (413 antes de gravar), de 16 KB com hash errado (recusada, nada fica no cartão), a certa (via `INSERT_BIOS_MD5`; o MD5 do servidor bate com o `md5sum`), remover, arquivo diferente posto à mão; zips maliciosos (lixo, cortado, não-insertOS, senha, `../`, `BIOS/../../`, absoluto, `\`, `Roms/` e `roms/`, `BIOS/gba_bios.bin`, link simbólico, repetido, arquivo e pasta com o mesmo nome, 1,6 GB de zeros declarados, tamanho declarado mentiroso, entradas sobrepostas, CRC errado, versão ilegível, versão anterior): todos recusados com o motivo, nada fora da pasta de teste e a área temporária limpa; espaço fingido (`INSERT_ESPACO_LIVRE`) recusando antes de receber; cancelar no meio da preparação; bateria baixa (409); sobras apagadas e atualização pendente reconhecida ao subir de novo; desfazer. **Zip real do `v0.1.0-alpha.3`** num cartão falso em `v0.1.0-alpha.2`: versão lida do `onion.pak` pelo 7z, extração idêntica ao `unzip` (212 arquivos, 468 MB), instalar deixou `miyoo/app/.tmp_update` (com o `onion.pak` idêntico) e o `MainUI`, e a condição do `check_installer` do `runtime.sh` passou; o `.tmp_update/` da raiz do cartão não mudou. Página no Chrome headless em 390×844, temas escuro e claro: sem erros de JS, manifest sem erros (`Page.getAppManifest`) e sem erros de instalação, capturas de todas as etapas. Launcher: tema e bordas relidos ao fechar o Conectar. Builds PC e ARM sem avisos; clang-format 18 e 21 sem mudanças.
- **Não verificado no aparelho (sistema)**: o boot instalando a atualização enviada pelo celular (ordem do `runtime.sh` → `MainUI` → `install.sh` com o cartão real), tempo de envio de ~400 MB pela rede do console e de preparação no Cortex-A7 (o 7z lê a versão de um zip antigo em ~2 s no PC; no aparelho deve passar de 20 s), `libz.so.1` carregada de `miyoo/lib`, `axp_test` para "carregando", gpSP usando a BIOS original enviada, Safari do iPhone enviando um zip grande e adicionando à Tela de Início.
- **Não verificado no aparelho**: `settimeofday` e `/dev/rtc0` no Miyoo, o relógio do launcher mudando com o `.tz`, o Wi-Fi entrando sozinho numa rede salva pela página depois de fechar o Conectar, download do zip e das fotos no Safari do iPhone (`download` e `<dialog>`), subida do hostapd pelo script, volta do Wi-Fi de casa ao fechar (derrubar `wlan0` para o hotspot e reconectar), tempo real de conexão, alcance, consumo de bateria com o Wi-Fi ligado.
