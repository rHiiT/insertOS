# OrangeOS

SO custom para o **Miyoo Mini Plus**, focado nos portáteis da Nintendo (**Game Boy, Game Boy Color, Game Boy Advance**) e no **PICO-8**.

A proposta é **zero-config**: copiar os jogos para o cartão SD e jogar. A biblioteca é um carrossel de cartuchos em pixel art, inspirado na ideia de mídia física. Escolher um jogo é "inserir" o cartucho no console.

> Em desenvolvimento inicial. Ainda não há imagem para instalar. Versão de teste: **0.1.0-alpha.1**, a primeira no aparelho: [como instalar](docs/instalacao.md), [mudanças](CHANGELOG.md), [versões](docs/versao.md).

![Biblioteca do OrangeOS: cartucho de GBA em foco no carrossel](docs/ui/telas/biblioteca-escuro.png)

## Como é

- **Um sistema por vez**, trocado com L1/R1; L2/R2 pulam de letra. Abre no último sistema e no último jogo.
- **Jogar como no console original**: sem fast-forward, save state ou rewind. MENU salva e volta à biblioteca; reinserir o cartucho retoma de onde parou.
- **Pixels nítidos**: escala inteira, sem filtro (GB, GBC e PICO-8 em 3×, GBA em 2×). As bordas que sobram ganham um fundo desfocado com as cores da capa.
- **Capas**: label do próprio cartucho no PICO-8, imagens da pasta `Imgs` ou busca no SteamGridDB com a sua chave. Sem capa, o label é gerado.
- **Conectar celular**: o console mostra um QR code e o celular gerencia tudo por uma página: enviar e apagar jogos, trocar capas, baixar e repor saves, Wi-Fi de casa.
- **Temas escuro e claro**, paleta zinc, fonte Departure Mono e ícones Lucide.

## Telas

| Biblioteca (tema claro) | PICO-8 |
|---|---|
| ![Biblioteca no tema claro com cartucho de GBC](docs/ui/telas/biblioteca-claro.png) | ![Cartucho de PICO-8 em foco](docs/ui/telas/pico8.png) |
| **Opções do jogo (Y)**: capa e apagar | **Ajustes (X)** |
| ![Opções do jogo com prévia da capa](docs/ui/telas/opcoes.png) | ![Ajustes: tema, bordas do jogo e conectar celular](docs/ui/telas/ajustes.png) |
| **Conectar celular**: na primeira vez, o console cria a própria rede | **Biblioteca vazia**: A conecta o celular |
| ![Dois QR codes: entrar na rede do console e abrir a página](docs/ui/telas/conectar.png) | ![Biblioteca vazia com a ação Conectar celular](docs/ui/telas/vazia.png) |

**No jogo**: pixel perfect com as bordas preenchidas pelo fundo desfocado da capa (cena de exemplo, sem conteúdo de jogo real).

![Jogo de GBA em 2× com fundo desfocado nas bordas](docs/ui/telas/jogo-bordas.png)

**Página do celular**: biblioteca, painel do jogo (capa, SteamGridDB, saves, apagar) e ajustes.

![Página do celular: lista de jogos, painel do jogo e ajustes](docs/ui/telas/celular.png)

As telas saem do simulador de mesa (`tools/simulador/`) com a biblioteca de exemplo; os labels são gerados, nenhuma arte oficial é distribuída.

## Estrutura

| Caminho | O que é |
|---|---|
| `src/orangeLauncher/` | Launcher novo (C + SDL 1.2), que substitui o `MainUI` |
| `src/orangeServidor/` | Servidor da tela "Conectar celular": página para o celular enviar jogos, trocar capas e gerenciar saves |
| `tools/simulador/` | Simulador de mesa: o launcher no PC, para testes de UX e UI |
| `docs/ux/` | Planejamento de UX e decisões: [atalhos](docs/ux/atalhos.md), [conectar celular](docs/ux/conectar-celular.md), [imagem do jogo](docs/ux/imagem-do-jogo.md) |
| `docs/ui/` | Sistema visual: [tokens](docs/ui/tokens.md), mockups e telas |
| `static/build/.tmp_update/res/fonts/` | Fonte Departure Mono (SIL OFL) |

O restante (boot, runtime, integração com o RetroArch, emuladores, salvar e retomar) vem do Onion.

## Simulador no PC

O launcher roda no PC numa janela 2× para testes de UX e UI, com a tela Conectar celular funcionando de verdade (o celular na mesma rede abre a página). Detalhes e controles em [`tools/simulador/README.md`](tools/simulador/README.md).

```sh
tools/simulador/roms-exemplo.sh ~/orangeos-roms   # biblioteca de exemplo (arquivos vazios)
tools/simulador/simular.sh ~/orangeos-roms
```

Compila na imagem Docker `orangeos-dev` (`make dev-image`, ver [`docker/README.md`](docker/README.md)) ou com o SDL 1.2 do sistema. Teclas: setas, Espaço = A, Ctrl = B, Shift = X, Alt = Y, `E`/`T` = L1/R1, Tab/Backspace = L2/R2, Esc = MENU.

## Créditos e licença

O OrangeOS é um **derivado do [Onion OS](https://github.com/OnionUI/Onion)**, criado por Aemiii91 e pela comunidade Onion. Este repositório parte do histórico completo do Onion. A autoria de cada commit original está preservada no `git log`. As modificações a partir dele são do projeto OrangeOS.

- Licença: **GNU GPL v3.0** (ver [`LICENSE`](LICENSE)), herdada do Onion.
- Componentes de terceiros mantêm as próprias licenças (ver `third-party/` e `lib/`).
- Fonte [Departure Mono](https://departuremono.com) de Helena Zhang, sob a SIL Open Font License 1.1 (ver `static/build/.tmp_update/res/fonts/DepartureMono-OFL.txt`).
- Ícones do [Lucide](https://lucide.dev), sob a licença ISC (ver `src/orangeLauncher/res/icones/LUCIDE-LICENSE.txt`).
- Servidor HTTP [CivetWeb](https://github.com/civetweb/civetweb) 1.16 e gerador de QR code [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) 1.8.0 de Project Nayuki, ambos sob a licença MIT (ver `third-party/civetweb/` e `third-party/qrcodegen/`; as licenças vão para o cartão em `.tmp_update/res/licencas/`).
- Certificados raiz da Mozilla (`static/build/.tmp_update/etc/ssl/cacert.pem`, extraídos pelo projeto [curl](https://curl.se/docs/caextract.html)), sob a Mozilla Public License 2.0: verificam o TLS da busca de capas no SteamGridDB.
- Capas buscadas no [SteamGridDB](https://www.steamgriddb.com) com a chave de API de cada pessoa. O OrangeOS não distribui nenhuma capa.
- A ideia de biblioteca como mídia física se inspira no frontend [Socket](https://retrododo.com/socket-is-a-upcoming-emulator-front-end-that-priortises-cartridge-art/), de Depmots. Nenhum asset do Socket é usado.

O OrangeOS não é afiliado ao Onion, à Miyoo nem à Nintendo.
