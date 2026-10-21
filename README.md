# insertOS

SO custom para o **Miyoo Mini Plus**, focado nos portáteis da Nintendo (**Game Boy, Game Boy Color, Game Boy Advance**). O PICO-8 saiu do plano até a versão 1.0 e volta depois dela.

A proposta é ser **simples e amigável**: copiar os jogos para o cartão SD e jogar, com bons padrões e cada escolha clara. A biblioteca é um carrossel de cartuchos 3D em pixel art, inspirado na ideia de mídia física. Escolher um jogo é "inserir" o cartucho no console.

> Em desenvolvimento inicial. Ainda não há imagem para instalar. Versão de teste: **0.1.0-alpha.5**: [como instalar](docs/instalacao.md), [mudanças](CHANGELOG.md), [versões](docs/versao.md).

![Biblioteca do insertOS: cartucho de GBA em foco no carrossel](docs/ui/telas/biblioteca-escuro.png)

## Desacelerar

Antes de tudo ser instantâneo, havia o cartucho.\
Você o encaixava, ligava o console e esperava a tela acender.

O insertOS devolve esse tempo. Aqui não há turbo, nem avanço rápido, nem como voltar atrás. O jogo corre no ritmo em que foi feito, e cada botão faz apenas o que fazia no aparelho que cabia nas suas mãos.

Uma fase difícil não se pula: se aprende. A vitória não cai numa chuva de recompensas fáceis; chega devagar, tentativa após tentativa, e por isso fica.

Desacelerar não é perder nada. É reencontrar a paciência, o silêncio entre uma partida e outra, e a calma de desligar o console sabendo que ele vai esperar por você exatamente onde você parou.

*Inserir. Jogar. Desligar. Voltar.*

## Como é

- **Um sistema por vez**, trocado com L1/R1; L2/R2 pulam de letra. Abre no último sistema e no último jogo.
- **Jogar como no console original**: sem turbo, fast-forward, rewind ou save state; só os botões que o console tinha. Ao inserir o cartucho, uma tela mostra o mapa dos controles enquanto o jogo carrega. MENU salva e volta à biblioteca; reinserir o cartucho retoma de onde parou.
- **Pixels nítidos**: escala inteira, sem filtro (GB e GBC em 3×, GBA em 2×). As bordas que sobram ganham um fundo desfocado com as cores da capa.
- **Capas**: imagens da pasta `Imgs` ou busca no SteamGridDB pelo próprio console (um jogo ou todos de uma vez), com a sua chave (só capas quadradas). Sem capa, o cartucho fica sem adesivo.
- **Conectar celular**: o console cria a própria rede e mostra dois QR codes; o celular gerencia tudo por uma página: enviar e apagar jogos, trocar capas, baixar e repor saves.
- **Wi-Fi**: em Ajustes, desligado por padrão; lista as redes e a senha se digita num teclado na tela. Serve para buscar capas.
- **Temas escuro e claro**, paleta zinc, fonte Departure Mono e ícones Lucide.

## Telas

| Biblioteca (tema claro) | Controles antes do jogo |
|---|---|
| ![Biblioteca no tema claro com cartucho de GBC](docs/ui/telas/biblioteca-claro.png) | ![Mapa dos controles do GBA ao inserir o cartucho](docs/ui/telas/controles-gba.png) |
| **Opções do jogo (Y)**: capa, capturas, nota, ocultar e apagar | **Ajustes (X)** |
| ![Opções do jogo com prévia da capa](docs/ui/telas/opcoes.png) | ![Ajustes: tema, bordas do jogo, Wi-Fi, conectar celular, buscar capas, controles e sobre](docs/ui/telas/ajustes.png) |
| **Conectar celular**: o console cria a própria rede | **Biblioteca vazia**: A conecta o celular |
| ![Dois QR codes: entrar na rede do console e abrir a página](docs/ui/telas/conectar.png) | ![Biblioteca vazia com a ação Conectar celular](docs/ui/telas/vazia.png) |

**No jogo**: pixel perfect com as bordas preenchidas pelo fundo desfocado da capa (cena de exemplo, sem conteúdo de jogo real).

![Jogo de GBA em 2× com fundo desfocado nas bordas](docs/ui/telas/jogo-bordas.png)

**Wi-Fi (Ajustes)**: redes ao alcance e teclado na tela para a senha.

| Redes | Teclado |
|---|---|
| ![Lista de redes Wi-Fi com sinal, cadeado e rede conectada](docs/ui/telas/wifi-redes.png) | ![Teclado na tela digitando a senha](docs/ui/telas/wifi-teclado.png) |

**Página do web mobile**: biblioteca e painel do jogo (capa, saves, apagar); a aba Ajustes guarda a chave do SteamGridDB.

![Página do celular: lista de jogos e painel do jogo](docs/ui/telas/celular.png)

As telas saem do simulador de mesa (`tools/simulador/`) com a biblioteca de exemplo; os labels são gerados, nenhuma arte oficial é distribuída.

## Estrutura

| Caminho | O que é |
|---|---|
| `src/insertLauncher/` | Launcher novo (C + SDL 1.2), que substitui o `MainUI` |
| `src/insertServidor/` | Servidor da tela "Conectar celular": página para o celular enviar jogos, trocar capas e gerenciar saves |
| `tools/simulador/` | Simulador de mesa: o launcher no PC, para testes de UX e UI |
| `docs/ux/` | Planejamento de UX e decisões: [atalhos](docs/ux/atalhos.md), [conectar celular](docs/ux/conectar-celular.md), [Wi-Fi](docs/ux/wifi.md), [imagem do jogo](docs/ux/imagem-do-jogo.md) |
| `docs/ui/` | Sistema visual: [tokens](docs/ui/tokens.md), [marca](docs/ui/marca.md), mockups e telas |
| `static/build/.tmp_update/res/fonts/` | Fonte Departure Mono (SIL OFL) |

Boot, instalação e carregamento usam a marca do insertOS (`tools/marca/`). O restante (runtime, integração com o RetroArch, emuladores, salvar e retomar) vem do Onion.

## Simulador no PC

O launcher roda no PC numa janela 2× para testes de UX e UI, com a tela Conectar celular funcionando de verdade (o celular na mesma rede abre a página). Detalhes e controles em [`tools/simulador/README.md`](tools/simulador/README.md).

```sh
tools/simulador/roms-exemplo.sh ~/insertos-roms   # biblioteca de exemplo (arquivos vazios)
tools/simulador/simular.sh ~/insertos-roms
```

Compila na imagem Docker `insertos-dev` (`make dev-image`, ver [`docker/README.md`](docker/README.md)) ou com o SDL 1.2 do sistema. Teclas: setas, Espaço = A, Ctrl = B, Shift = X, Alt = Y, `E`/`T` = L1/R1, Tab/Backspace = L2/R2, Esc = MENU.

## Créditos e licença

O insertOS é um **derivado do [Onion OS](https://github.com/OnionUI/Onion)**, criado por Aemiii91 e pela comunidade Onion. Este repositório parte do histórico completo do Onion. A autoria de cada commit original está preservada no `git log`. As modificações a partir dele são do projeto insertOS.

- Licença: **GNU GPL v3.0** (ver [`LICENSE`](LICENSE)), herdada do Onion.
- Componentes de terceiros mantêm as próprias licenças (ver `third-party/` e `lib/`).
- Fonte [Departure Mono](https://departuremono.com) de Helena Zhang, sob a SIL Open Font License 1.1 (ver `static/build/.tmp_update/res/fonts/DepartureMono-OFL.txt`).
- Ícones do [Lucide](https://lucide.dev), sob a licença ISC (ver `src/insertLauncher/res/icones/LUCIDE-LICENSE.txt`).
- Modelo 3D e textura do cartucho: modelo de cartucho e caixa de Game Boy de [leafthief](https://leafthief.itch.io/gbcartridge), que libera o uso e pede crédito (ver `src/insertLauncher/res/cartucho-3d-CREDITO.txt`).
- Servidor HTTP [CivetWeb](https://github.com/civetweb/civetweb) 1.16 e gerador de QR code [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) 1.8.0 de Project Nayuki, ambos sob a licença MIT (ver `third-party/civetweb/` e `third-party/qrcodegen/`; as licenças vão para o cartão em `.tmp_update/res/licencas/`).
- Certificados raiz da Mozilla (`static/build/.tmp_update/etc/ssl/cacert.pem`, extraídos pelo projeto [curl](https://curl.se/docs/caextract.html)), sob a Mozilla Public License 2.0: verificam o TLS da busca de capas no SteamGridDB.
- Capas buscadas no [SteamGridDB](https://www.steamgriddb.com) com a chave de API de cada pessoa. O insertOS não distribui nenhuma capa.
- A ideia de biblioteca como mídia física se inspira no frontend [Socket](https://retrododo.com/socket-is-a-upcoming-emulator-front-end-that-priortises-cartridge-art/), de Depmots. Nenhum asset do Socket é usado.

O insertOS não é afiliado ao Onion, à Miyoo nem à Nintendo.
