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
| Com a rede de casa salva | Entra na rede de casa (até 20 s) | Um QR code (página + PIN), nome da rede, endereço e o PIN em destaque |
| Rede de casa fora de alcance | Desiste após 20 s e cria a própria rede | Como na primeira vez |
| Celular conectado | — | "Celular conectado" e, depois, o que ele fez por último ("Recebido: Tetris (World).gb") |
| B | Desliga o servidor e devolve o Wi-Fi ao estado anterior; se o celular mudou algo, a biblioteca é relida | "Desligando o Wi-Fi..." e volta para onde estava |

O nome `OrangeOS-XXXX` usa o fim do MAC: dois consoles na mesma sala não se confundem. A senha evita caracteres ambíguos (l, 1, 0, o) para quem precisar digitar.

## Acesso

- **PIN de 6 dígitos**, de uso único. O QR code já leva o PIN na URL (`/?pin=...`); a página entra sozinha e tira o PIN da barra de endereço.
- Depois de usado, ou após 5 erros, o PIN muda (a tela mostra o novo). Um segundo celular usa o PIN novo.
- Quem acerta recebe um cookie de sessão (`HttpOnly`, `SameSite=Strict`) que vale até a tela fechar.
- O servidor só roda com a tela aberta. Fechar a tela derruba tudo; nada fica escutando na rede.

## Página do celular

| Aba | O que faz |
|---|---|
| **Jogos** | Lista por sistema. Tocar num jogo abre: capa (Automática, Gerada, Do jogo no PICO-8, Do cartão se houver imagem), **Enviar imagem** (a página reduz para até 384 px e converte para PNG antes de mandar), saves e estados com **Baixar**, **Repor save** (GB, GBC e GBA) e **Apagar jogo** (com "apagar os saves também") |
| **Enviar** | Vários jogos de uma vez, um por pedido, com barra de progresso. Cada arquivo vai para a pasta do sistema pela extensão (`Roms/GB`, `GBC`, `GBA`, `PICO`). Recusa o que não é jogo, arquivo vazio e jogo que já está no cartão |
| **Ajustes** | Wi-Fi de casa (nome e senha) e chave da API do SteamGridDB (mostra só o final da chave salva) |

Mesma linguagem visual do launcher: zinc, Departure Mono (servida pelo console), cantos cortados, escuro por padrão e claro conforme o celular.

### Regras que valem para console e celular

Apagar, trocar capa e registrar recentes usam o mesmo código (`src/orangeLauncher/biblioteca.c`) no launcher e no servidor:

- Apagar remove a ROM, a imagem da `Imgs`, a entrada nos recentes, a escolha de capa e, se pedido, os saves e estados `<nome>.*` de todos os cores.
- **Repor save** grava `<nome>.srm` no core em uso (o do save existente ou o padrão do sistema: Gambatte, gpSP) e apaga o estado automático (`<nome>.state.auto`). Sem isso o `savestate_auto_load` carregaria o estado por cima do save novo. A página avisa: o jogo abre deste save.
- Envios chegam como `.<nome>.parcial` e só ganham o nome final inteiros: o launcher ignora ocultos, então um envio interrompido nunca vira cartucho quebrado. Sobras são limpas na próxima abertura.

## Capas do SteamGridDB (etapa 3)

No painel do jogo, **Buscar no SteamGridDB** (só aparece com a chave salva) busca pelo nome do jogo, lista os jogos encontrados (nome e ano) e mostra as capas; um toque aplica.

- O console faz os pedidos à API com a chave da pessoa; o celular nunca vê a chave e a API não aceita pedidos do navegador (CORS).
- Grades no formato do label: **512×512 / 1024×1024** no GB, GBC e PICO-8; **460×215 / 920×430** no GBA (quase 2:1, como o label do cartucho). Só estáticas, PNG ou JPEG, sem conteúdo adulto.
- A imagem escolhida vem pelo console (`/api/sgdb/imagem`, só do CDN `cdn2.steamgriddb.com`), para o navegador poder reduzi-la no `canvas` e mandá-la pelo mesmo caminho de "Enviar imagem": PNG de até 384 px na pasta `Imgs`, capa "Do cartão".
- HTTPS pelo `curl` do Onion com `--cacert` (certificados da Mozilla no cartão, `.tmp_update/etc/ssl/cacert.pem`); o Onion usa `curl -k`, sem verificar o certificado, o que exporia a chave. A chave vai ao curl pela entrada padrão (`-K -`), não pela linha de comando, visível no `ps`.
- **Só funciona com o console no Wi-Fi de casa**: na rede própria não há internet, e a página diz isso.
- Erros em português: sem chave, chave recusada (401/403), sem internet, jogo sem capas no formato.

## Arquitetura

```
launcher ──fork──> orange_conectar.sh ──> rede (wpa_supplicant | hostapd + dnsmasq)
   │                     └──> orangeServidor (CivetWeb, porta 80)
   │                               │
   └── lê a cada 250 ms ── /tmp/orange_conectar   (etapa, modo, rede, senha, url)
                           /tmp/orange_servidor   (pin, celulares, seq, evento)
```

- `static/build/.tmp_update/script/network/orange_conectar.sh`: liga a rede, sobe o servidor e espera o SIGTERM do launcher. Ao sair, desliga o servidor e devolve o Wi-Fi como estava (desligado, ou de volta à rede de antes se já estava ligado).
- `src/orangeServidor/`: o servidor (C, CivetWeb sem SSL/CGI/Lua) e a página (`res/conectar/index.html`, HTML único sem dependências externas).
- O launcher só desenha o que lê nos dois arquivos. Se o script morrer, a tela mostra erro; se travar, o launcher encerra o grupo de processos após 5 s.
- `seq` no status do servidor conta mudanças na biblioteca: com `seq > 0`, o launcher reescaneia ao fechar a tela, mantendo o foco de cada sistema no mesmo jogo.
- A rede de casa vai para `/appconfigs/wpa_supplicant.conf` (uma rede só, SSID em hex, permissão 600). A chave do SteamGridDB vai para `.tmp_update/config/steamgriddb.key` (600). O hotspot guarda nome e senha em `.tmp_update/config/orange_hotspot`.

## Fora do escopo desta etapa

- Repor save de PICO-8 (o fake-08 grava dados do cartucho de outro jeito; baixar funciona).
- Trocar para a rede de casa sem fechar a tela: a rede salva vale a partir da próxima abertura.

## Verificado e não verificado

- Verificado no PC (simulador): telas do console nos dois modos, QR codes decodificados (OpenCV), página no Chrome em tela de celular nos dois temas, envio de jogo e de imagem pela página, API com entradas hostis (travessia de caminho, nomes ocultos, campos longos, multipart truncado) sob AddressSanitizer, fluxo ponta a ponta (envio pelo celular → biblioteca relida ao fechar).
- **Não verificado no aparelho**: subida do hostapd/wpa_supplicant pelo script, tempo real de conexão, alcance, consumo de bateria com o Wi-Fi ligado.
