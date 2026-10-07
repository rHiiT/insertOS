# Conectar celular

> Etapa 2 do plano de capas (local → conectar → SteamGridDB). Decidido em 2026-10-07.

O console não tem teclado bom para digitar senha de Wi-Fi nem chave de API. Quem digita é o celular: a tela "Conectar celular" mostra um QR code, o celular abre uma página servida pelo próprio console e dali gerencia a biblioteca.

## Onde fica

- **Ajustes (X) → Conectar celular**.
- **Biblioteca vazia → A**: a primeira coisa que alguém com o cartão vazio precisa é colocar jogos.

## Fluxo

| Situação | O console faz | A tela mostra |
|---|---|---|
| Primeira vez (nenhuma rede salva) | Cria a própria rede (hotspot) `OrangeOS-XXXX`, com senha aleatória gerada no primeiro uso e guardada no cartão | Dois QR codes: **1. Entre na rede** (QR de Wi-Fi, a câmera do celular conecta sozinha) e **2. Abra a página**, mais nome, senha, endereço e PIN em texto |
| Com a rede de casa salva | Entra na rede de casa (até 20 s) | Enquanto procura: "Procurando <rede>..." e "Esperando até N s. Se não responder, o console cria a própria rede." (contagem regressiva). Pronta: um QR code (página + PIN), nome da rede, endereço e o PIN em destaque |
| Rede de casa fora de alcance | Desiste após 20 s e cria a própria rede | "<rede> não respondeu: criando a rede do console..." e, pronta, como na primeira vez, com "<rede> não respondeu." no lugar da dica |
| Celular conectado | — | "Celular conectado" e, depois, o que ele fez por último ("Recebido: Tetris (World).gb") e, embaixo, o acumulado da sessão sem zeros ("2 jogos recebidos · 1 capa"; se não couber numa linha, a forma curta "2 jogos · 3 capas · 2 saves · 1 apagado") |
| B | Desliga o servidor e devolve o Wi-Fi ao estado anterior; se o celular mudou algo, a biblioteca é relida | "Desligando o Wi-Fi..." e volta para onde estava |
| B com um envio em andamento | Nada, até confirmar: fechar derruba o servidor e o arquivo se perde | Confirmação sozinha na tela: "Um envio está em andamento: <nome>. Fechar mesmo?", **A Fechar** (cor de perigo) ou **B Continuar**. Se o envio terminar com ela aberta, ela some |

O nome `OrangeOS-XXXX` usa o fim do MAC: dois consoles na mesma sala não se confundem. A senha evita caracteres ambíguos (l, 1, 0, o) para quem precisar digitar.

## Acesso

- **PIN de 6 dígitos**, de uso único. O QR code já leva o PIN na URL (`/?pin=...`); a página entra sozinha e tira o PIN da barra de endereço.
- Depois de usado, ou após 5 erros, o PIN muda (a tela mostra o novo). Um segundo celular usa o PIN novo.
- Quem acerta recebe um cookie de sessão (`HttpOnly`, `SameSite=Strict`) que vale até a tela fechar.
- O servidor só roda com a tela aberta. Fechar a tela derruba tudo; nada fica escutando na rede.

## Página do celular

| Aba | O que faz |
|---|---|
| **Jogos** | Lista por sistema, com **Buscar jogo** no topo: a busca filtra pelo nome em todos os sistemas (ignora maiúsculas e acentos) e mostra o sistema de cada resultado; com a busca ativa, os botões de sistema somem. Tocar num jogo abre: capa (Automática, Gerada, Do jogo no PICO-8, Do cartão se houver imagem), **Enviar imagem** (a página reduz para até 384 px e converte para PNG antes de mandar), saves e estados com **Baixar**, **Enviar save** (GB, GBC e GBA), **Apagar jogo** (com "apagar os saves também") e **Fechar** no fim (devolve o foco ao nome do jogo) |
| **Enviar** | Vários jogos de uma vez, um por pedido, numa fila. O quadro do topo mostra o total ("2 de 5 · 18 MB"), a barra do lote inteiro e **Cancelar**, que aborta o envio atual e os que faltam (o servidor apaga o `.parcial`); cada arquivo tem a própria barra e o resultado. Escolher mais jogos no meio entra na mesma fila. Cada arquivo vai para a pasta do sistema pela extensão (`Roms/GB`, `GBC`, `GBA`, `PICO`). Recusa o que não é jogo, arquivo vazio e jogo que já está no cartão |
| **Ajustes** | Wi-Fi de casa (nome e senha, com **Mostrar**/**Ocultar** a senha) e chave da API do SteamGridDB (mostra só o final da chave salva) |

Avisos e estados da página:

- **Mudanças só no fechar.** Depois da primeira mudança na biblioteca (jogo enviado, capa trocada, enviada ou removida, save enviado ou restaurado, jogo apagado), fica fixo abaixo das abas: "As mudanças aparecem no console ao fechar Conectar celular." O launcher só relê a biblioteca ao fechar a tela.
- **Aviso no pé da tela** (`aria-live`): sucesso some em 3 s, com contorno verde; erro fica até ser tocado (no "×" ou em qualquer ponto do aviso), em fundo vermelho e com `role="alert"`.
- **Sessão encerrada.** Se um pedido volta 401 ou não tem resposta depois de já ter entrado (a tela do console fechou), a página volta ao PIN explicando: "A conexão com o console terminou. Abra Conectar celular de novo e escaneie o código." Na primeira entrada a mensagem não aparece. Envios e capas automáticas em andamento param.

Mesma linguagem visual do launcher: zinc, Departure Mono (servida pelo console), cantos cortados, escuro por padrão e claro conforme o celular.

### Regras que valem para console e celular

Apagar, trocar capa e registrar recentes usam o mesmo código (`src/orangeLauncher/biblioteca.c`) no launcher e no servidor:

- Apagar remove a ROM, a imagem da `Imgs`, a entrada nos recentes, a escolha de capa e, se pedido, os saves e estados `<nome>.*` de todos os cores.
- **Enviar save** grava `<nome>.srm` no core em uso (o do save existente; no GBA o Onion troca gpSP por mGBA em alguns jogos) ou no padrão do sistema (Gambatte, gpSP). O estado automático (`<nome>.state.auto`) sai do caminho: sem isso o `savestate_auto_load` carregaria o estado por cima do save novo. A página avisa: o jogo abre deste save.
- **Proteção contra save do jogo errado.** Um save é a memória do cartucho crua, sem nada que identifique o jogo; o que dá para conferir é o tamanho, que cada jogo define:
  - GB/GBC: o cabeçalho da ROM diz se o cartucho tem bateria (byte `0x147`) e o tamanho da RAM (`0x149`); o Gambatte grava exatamente esse tamanho. Saves de outros emuladores com o relógio no fim (até 48 bytes) são aceitos e cortados.
  - GBA: o tipo de save aparece como texto na ROM (`EEPROM_V`, `SRAM_V`, `FLASH_V`, `FLASH512_V`, `FLASH1M_V`); vale o tamanho do tipo ou 128 KB (o gpSP sempre grava 128 KB).
  - Recusado com o motivo: "tamanho errado para este jogo: ele usa 8 KB e o arquivo tem 32 KB. É de outro jogo?", "este jogo não grava saves no cartucho".
  - Não pega dois jogos com o mesmo tamanho de save (ex.: dois GB de 8 KB). Para isso existe a cópia anterior.
- **Cópia anterior.** Ao enviar um save, o save atual vira `<nome>.srm.bak` (e o estado automático, `<nome>.state.auto.bak`). A página mostra "Save anterior" com **Restaurar**, que devolve os dois.
- Envios chegam como `.<nome>.parcial` e só ganham o nome final inteiros: o launcher ignora ocultos, então um envio interrompido nunca vira cartucho quebrado. Sobras são limpas na próxima abertura.

## Capas do SteamGridDB (etapa 3)

No painel do jogo, **Buscar no SteamGridDB** (só aparece com a chave salva) busca pelo nome do jogo, lista os jogos encontrados (nome e ano) e mostra as capas; um toque aplica.

- O console faz os pedidos à API com a chave da pessoa; o celular nunca vê a chave e a API não aceita pedidos do navegador (CORS).
- Grades no formato do label: **512×512 / 1024×1024** no GB, GBC e PICO-8; **460×215 / 920×430** no GBA (quase 2:1, como o label do cartucho). Só estáticas, PNG ou JPEG, sem conteúdo adulto.
- A imagem escolhida vem pelo console (`/api/sgdb/imagem`, só do CDN `cdn2.steamgriddb.com`), para o navegador poder reduzi-la no `canvas` e mandá-la pelo mesmo caminho de "Enviar imagem": PNG de até 384 px na pasta `Imgs`, capa "Do cartão".
- HTTPS pelo `curl` do Onion com `--cacert` (certificados da Mozilla no cartão, `.tmp_update/etc/ssl/cacert.pem`); o Onion usa `curl -k`, sem verificar o certificado, o que exporia a chave. A chave vai ao curl pela entrada padrão (`-K -`), não pela linha de comando, visível no `ps`.
- **Só funciona com o console no Wi-Fi de casa**: na rede própria não há internet, e a página diz isso.
- Erros em português: sem chave, chave recusada (401/403), sem internet, jogo sem capas no formato.
- **Capas automáticas.** Ao salvar a chave (e no botão "Buscar capas para todos os jogos" dos Ajustes), a página busca capa para cada jogo sem capa: primeiro resultado da busca pelo nome ("Legend of Zelda, The - X" vira "The Legend of Zelda: X") e a capa mais votada. Pula PICO-8 (cartuchos têm o próprio label, e "celeste" traria o jogo de PC), jogos com imagem e jogos com capa escolhida à mão; pode rodar de novo. Mostra o progresso e, no fim, os jogos sem capa encontrada. **Parar** interrompe entre um jogo e outro (o jogo em andamento termina) e mostra o resumo: quantos jogos foram vistos, quantas capas aplicadas e quais ficaram sem capa; o botão dos Ajustes continua de onde parou, porque os jogos que ganharam capa são pulados. Para sozinho no primeiro erro de internet ou de chave. O primeiro resultado pode ser o jogo errado: troca-se no painel do jogo.

## Prévia e imagem da capa

- O painel do jogo mostra o **cartucho com a capa**, desenhado num `canvas` com as regras do launcher: o mesmo molde (`/api/cartucho`, os PNG de `res/` do launcher), a mesma área do label, recorte pelo centro e, sem capa, o nome em Departure Mono sobre a cor da paleta escolhida pelo CRC32 do nome. Muda na hora ao trocar a capa. Limite: o label do `.p8` em texto (não `.p8.png`) aparece como gerado na prévia.
- **Remover imagem** apaga a imagem enviada da pasta `Imgs`; se ela era a capa escolhida, o cartucho volta à automática.

## Arquitetura

```
launcher ──fork──> orange_conectar.sh ──> rede (wpa_supplicant | hostapd + dnsmasq)
   │                     └──> orangeServidor (CivetWeb, porta 80)
   │                               │
   └── lê a cada 250 ms ── /tmp/orange_conectar   (etapa, modo, fase, rede, espera, aviso, senha, url)
                           /tmp/orange_servidor   (pin, celulares, seq, evento, enviando,
                                                   jogos, capas, saves, apagados)
```

- `fase=casa` (com `rede=<ssid salvo>` e `espera=20`) enquanto o script procura a rede de casa; `fase=hotspot` ao criar a própria rede, com `aviso=<ssid> não respondeu` quando caiu para ela. O SSID salvo sai do `wpa_supplicant.conf` (em hex, como o servidor grava, ou entre aspas).
- No simulador, `ORANGE_MODO=queda` (com `ORANGE_ESPERA`, padrão 20 s) simula a rede de casa sem responder e a queda para o hotspot.

Status do servidor (`/tmp/orange_servidor`, `chave=valor` por linha, gravado num temporário e renomeado):

| Chave | Valor |
|---|---|
| `pin` | PIN atual (6 dígitos) |
| `celulares` | sessões abertas |
| `seq` | conta mudanças na biblioteca (ver abaixo) |
| `evento` | o que o celular fez por último ("Recebido: Tetris (World).gb") |
| `enviando` | nome do arquivo chegando agora (jogo, imagem ou save); vazio sem envio. Entra quando o arquivo começa e sai quando o pedido termina, completo, recusado ou com a conexão caída. Com envios simultâneos, o que começou por último; quando ele termina, volta ao que ainda está chegando. O launcher usa para pedir confirmação antes de fechar a tela |
| `jogos` | jogos recebidos na sessão |
| `capas` | capas trocadas, enviadas (inclui SteamGridDB) ou imagens removidas |
| `saves` | saves enviados ou restaurados (recusados não contam) |
| `apagados` | jogos apagados |

- `static/build/.tmp_update/script/network/orange_conectar.sh`: liga a rede, sobe o servidor e espera o SIGTERM do launcher. Ao sair, desliga o servidor e devolve o Wi-Fi como estava (desligado, ou de volta à rede de antes se já estava ligado).
- `src/orangeServidor/`: o servidor (C, CivetWeb sem SSL/CGI/Lua) e a página (`res/conectar/index.html`, HTML único sem dependências externas).
- O launcher só desenha o que lê nos dois arquivos. Se o script morrer, a tela mostra erro; se travar, o launcher encerra o grupo de processos após 5 s.
- `seq` no status do servidor conta mudanças na biblioteca: com `seq > 0`, o launcher reescaneia ao fechar a tela, mantendo o foco de cada sistema no mesmo jogo.
- A rede de casa vai para `/appconfigs/wpa_supplicant.conf` (uma rede só, SSID em hex, permissão 600). A chave do SteamGridDB vai para `.tmp_update/config/steamgriddb.key` (600). O hotspot guarda nome e senha em `.tmp_update/config/orange_hotspot`.

## Fora do escopo desta etapa

- Enviar save de PICO-8 (o fake-08 grava dados do cartucho de outro jeito; baixar funciona).
- Trocar para a rede de casa sem fechar a tela: a rede salva vale a partir da próxima abertura.

## Verificado e não verificado

- Verificado no PC (simulador): telas do console nos dois modos, QR codes decodificados (OpenCV), página no Chrome em tela de celular nos dois temas, envio de jogo e de imagem pela página, API com entradas hostis (travessia de caminho, nomes ocultos, campos longos, multipart truncado) sob AddressSanitizer, fluxo ponta a ponta (envio pelo celular → biblioteca relida ao fechar).
- Página (revisão de UX de 2026-10, W1 a W9) no Chrome headless em 390×844, temas escuro e claro: busca, Fechar, aviso de mudanças, erro que fica e sucesso que some, envio com total e Cancelar (sem `.parcial` no cartão), Parar das capas automáticas contra um SteamGridDB falso, sessão encerrada por 401 e por servidor parado. Status `enviando` e contadores com curl (envio completo, simultâneo e interrompido) sob AddressSanitizer.
- **Não verificado no aparelho**: subida do hostapd/wpa_supplicant pelo script, tempo real de conexão, alcance, consumo de bateria com o Wi-Fi ligado.
