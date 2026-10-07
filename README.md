# OrangeOS

SO custom para o **Miyoo Mini Plus**, focado nos portáteis da Nintendo (**Game Boy, Game Boy Color, Game Boy Advance**) e no **PICO-8**.

A proposta é **zero-config**: copiar os jogos para o cartão SD e jogar. A biblioteca é um carrossel de cartuchos em pixel art, inspirado na ideia de mídia física. Escolher um jogo é "inserir" o cartucho no console.

> Em desenvolvimento inicial. Ainda não há imagem para instalar.

## Estrutura

| Caminho | O que é |
|---|---|
| `src/orangeLauncher/` | Launcher novo (C + SDL 1.2), que substitui o `MainUI` |
| `src/orangeServidor/` | Servidor da tela "Conectar celular": página para o celular enviar jogos, trocar capas e gerenciar saves |
| `tools/simulador/` | Simulador de mesa: o launcher no PC, para testes de UX e UI |
| `docs/ux/` | Planejamento de UX: personas, fluxo, wireframes, decisões |
| `docs/ui/` | Sistema visual: tokens, mockups |
| `static/build/.tmp_update/res/fonts/` | Fonte Departure Mono (SIL OFL) |

O restante (boot, runtime, integração com o RetroArch, emuladores, salvar e retomar) vem do Onion.

## Protótipo do launcher no PC

Requer os headers do SDL 1.2 (`libsdl1.2-dev libsdl-ttf2.0-dev libsdl-image1.2-dev`).

```sh
cd src/orangeLauncher
make
make run ROMS=/caminho/para/roms
```

Teclas: setas = direcional, espaço = A, Ctrl esquerdo = B, `E`/`T` = L1/R1, Tab/Backspace = L2/R2.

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
