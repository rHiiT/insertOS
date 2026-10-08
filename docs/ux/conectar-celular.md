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
| Abrir | Cria a própria rede (hotspot) `OrangeOS-XXXX`, com senha aleatória gerada no primeiro uso e guardada no cartão (o celular lembra da rede nas próximas vezes). Se o Wi-Fi de casa estava ligado, ele cai enquanto a tela está aberta: o chip faz uma coisa ou outra | "Criando a rede do console..." e **B Cancelar** |
| Rede pronta | Sobe o servidor da página | Dois QR codes: **1. Entre na rede** (QR de Wi-Fi, a câmera do celular conecta sozinha) e **2. Abra a página**, mais nome, senha, endereço e PIN em texto; embaixo, "Aponte a câmera do celular para o código." |
| O hotspot não sobe | Desfaz o que ligou e devolve o Wi-Fi como estava | "Não deu para criar a rede do console." e "Feche e tente de novo.", com **B Voltar** |
| Celular conectado | — | "Celular conectado" e, depois, o que ele fez por último ("Recebido: Tetris (World).gb") e, embaixo, o acumulado da sessão sem zeros ("2 jogos recebidos · 1 capa"; se não couber numa linha, a forma curta "2 jogos · 3 capas · 2 saves · 1 apagado") |
| B | Desliga o servidor e o hotspot e devolve o Wi-Fi ao estado anterior (desligado, ou reconectado ao Wi-Fi de casa se estava ligado); se o celular mudou algo, a biblioteca é relida | "Desligando o Wi-Fi..." e volta para onde estava |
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
| **Ajustes** | Chave da API do SteamGridDB: **Salvar chave** (vira **Trocar chave** com uma salva) e **Remover** (pede confirmação); mostra só o final da chave salva. Um texto explica que as capas são buscadas pelo console quando o Wi-Fi dele está ligado (Ajustes › Wi-Fi, no console), em Ajustes › Buscar capas ou Opções do jogo › Buscar capa: pela rede do console não há internet |

Avisos e estados da página:

- **Mudanças só no fechar.** Depois da primeira mudança na biblioteca (jogo enviado, capa trocada, enviada ou removida, save enviado ou restaurado, jogo apagado), fica fixo abaixo das abas: "As mudanças aparecem no console ao fechar Conectar celular." O launcher só relê a biblioteca ao fechar a tela.
- **Aviso no pé da tela** (`aria-live`): sucesso some em 3 s, com contorno verde; erro fica até ser tocado (no "×" ou em qualquer ponto do aviso), em fundo vermelho e com `role="alert"`.
- **Sessão encerrada.** Se um pedido volta 401 ou não tem resposta depois de já ter entrado (a tela do console fechou), a página volta ao PIN explicando: "A conexão com o console terminou. Abra Conectar celular de novo e escaneie o código." Na primeira entrada a mensagem não aparece. Envios em andamento param.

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

## Capas do SteamGridDB

A página só guarda a chave; a busca de capas saiu dela. Na rede do console não há internet, então quem busca é o próprio console, com o Wi-Fi de casa ligado, em Ajustes › Buscar capas (todos os jogos sem capa) ou Opções do jogo (Y) › Buscar capa.

- `GET /api/sgdb` responde `{"final":"<últimos 4 caracteres>"}` (vazio sem chave); a chave nunca volta inteira.
- `POST /api/sgdb` com `chave=<texto>` grava (só letras, números, `-` e `_`; arquivo com permissão 600); com `chave=` vazia, remove. O campo da página é obrigatório: remover só pelo botão **Remover**.
- Saíram (2026-10-07): a busca no painel do jogo, as capas automáticas com **Parar** e as rotas `/api/sgdb/buscar`, `/api/sgdb/grades`, `/api/sgdb/imagem`, que chamavam o `curl`. O pacote de certificados `.tmp_update/etc/ssl/cacert.pem` continua no cartão para a busca pelo console.

## Prévia e imagem da capa

- O painel do jogo mostra o **cartucho com a capa**, desenhado num `canvas` com as regras do launcher: o mesmo molde (`/api/cartucho`, os PNG de `res/` do launcher), a mesma área do label, recorte pelo centro e, sem capa, o nome em Departure Mono sobre a cor da paleta escolhida pelo CRC32 do nome. Muda na hora ao trocar a capa. Limite: o label do `.p8` em texto (não `.p8.png`) aparece como gerado na prévia.
- **Remover imagem** apaga a imagem enviada da pasta `Imgs`; se ela era a capa escolhida, o cartucho volta à automática.

## Arquitetura

```
launcher ──fork──> orange_conectar.sh ──> rede do console (hostapd + dnsmasq em wlan1)
   │                     └──> orangeServidor (CivetWeb, porta 80)
   │                               │
   └── lê a cada 250 ms ── /tmp/orange_conectar   (etapa, rede, senha, url, erro)
                           /tmp/orange_servidor   (pin, celulares, seq, evento, enviando,
                                                   jogos, capas, saves, apagados)
```

- `etapa=rede` enquanto o hotspot sobe, `etapa=pronto` com `rede`, `senha` e `url`, `etapa=erro` com `erro`. No erro o script continua vivo até o SIGTERM, para a tela mostrar o motivo.
- Wi-Fi de casa: o script anota se o cliente (`wpa_supplicant` com IP em `wlan0`) estava ligado ao abrir. Ao subir o hotspot ele o derruba; ao fechar (ou se o hotspot falhar), reconecta com o `/appconfigs/wpa_supplicant.conf`. Se estava desligado, desliga o rádio.
- No simulador, `ORANGE_FALHA=1` simula o hotspot sem subir (tela de erro).

Status do servidor (`/tmp/orange_servidor`, `chave=valor` por linha, gravado num temporário e renomeado):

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

- `static/build/.tmp_update/script/network/orange_conectar.sh`: cria a rede do console, sobe o servidor e espera o SIGTERM do launcher. Ao sair, desliga o servidor e o hotspot e devolve o Wi-Fi como estava (desligado, ou de volta à rede de casa se já estava ligado).
- `src/orangeServidor/`: o servidor (C, CivetWeb sem SSL/CGI/Lua) e a página (`res/conectar/index.html`, HTML único sem dependências externas).
- O launcher só desenha o que lê nos dois arquivos. Se o script morrer, a tela mostra erro; se travar, o launcher encerra o grupo de processos após 5 s.
- `seq` no status do servidor conta mudanças na biblioteca: com `seq > 0`, o launcher reescaneia ao fechar a tela, mantendo o foco de cada sistema no mesmo jogo.
- A chave do SteamGridDB vai para `.tmp_update/config/steamgriddb.key` (600). O hotspot guarda nome e senha em `.tmp_update/config/orange_hotspot`. A página não grava mais o Wi-Fi de casa (`/api/wifi` saiu); ele é configurado em Ajustes › Wi-Fi, no console.

## Fora do escopo desta etapa

- Enviar save de PICO-8 (o fake-08 grava dados do cartucho de outro jeito; baixar funciona).
- Internet na rede do console (o hotspot não repassa a conexão de casa).

## Verificado e não verificado

- 2026-10-07 (só hotspot): telas de espera, pronta e erro nos dois temas pelo simulador; launcher e servidor sob AddressSanitizer; rotas removidas respondendo 404 e a chave (salvar, trocar, remover, recusar inválida) por curl e pela página no Chrome headless.
- Verificado no PC (simulador): telas do console nos dois modos, QR codes decodificados (OpenCV), página no Chrome em tela de celular nos dois temas, envio de jogo e de imagem pela página, API com entradas hostis (travessia de caminho, nomes ocultos, campos longos, multipart truncado) sob AddressSanitizer, fluxo ponta a ponta (envio pelo celular → biblioteca relida ao fechar).
- Página (revisão de UX de 2026-10, W1 a W9) no Chrome headless em 390×844, temas escuro e claro: busca, Fechar, aviso de mudanças, erro que fica e sucesso que some, envio com total e Cancelar (sem `.parcial` no cartão), sessão encerrada por 401 e por servidor parado. Status `enviando` e contadores com curl (envio completo, simultâneo e interrompido) sob AddressSanitizer.
- **Não verificado no aparelho**: subida do hostapd pelo script, volta do Wi-Fi de casa ao fechar (derrubar `wlan0` para o hotspot e reconectar), tempo real de conexão, alcance, consumo de bateria com o Wi-Fi ligado.
