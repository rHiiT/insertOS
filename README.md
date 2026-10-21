<p align="center">
  <img src="docs/ui/telas/capa-giro.gif" width="480" alt="Cartucho do insertOS girando no centro da biblioteca">
</p>

<h1 align="center">insertOS</h1>

<p align="center"><b>Inserir. Jogar. Desligar. Voltar.</b></p>

<p align="center">
  Um sistema para o <b>Miyoo Mini Plus</b> que devolve aos jogos de<br>
  <b>Game Boy</b>, <b>Game Boy Color</b> e <b>Game Boy Advance</b> o jeito de cartucho.
</p>

<p align="center">
  <a href="docs/instalacao.md">Instalar</a> ·
  <a href="https://github.com/rHiiT/insertOS/releases">Versões</a> ·
  <a href="CHANGELOG.md">Mudanças</a> ·
  <a href="README.en.md">English</a>
</p>

---

## Desacelerar

Antes de tudo ser instantâneo, havia o cartucho.\
Você o encaixava, ligava o console e esperava a tela acender.

O insertOS devolve esse tempo. Aqui não há turbo, nem avanço rápido, nem como voltar atrás. O jogo corre no ritmo em que foi feito, e cada botão faz apenas o que fazia no aparelho que cabia nas suas mãos.

Uma fase difícil não se pula: se aprende. A vitória não cai numa chuva de recompensas fáceis; chega devagar, tentativa após tentativa, e por isso fica.

Desacelerar não é perder nada. É reencontrar a paciência, o silêncio entre uma partida e outra, e a calma de desligar o console sabendo que ele vai esperar por você exatamente onde você parou.

## Como é

**A biblioteca é uma estante de cartuchos.** Cada jogo vira um cartucho em pixel art, com a capa no adesivo, e o do centro gira devagar. Um sistema por vez: L1 e R1 trocam de sistema, L2 e R2 pulam de letra. O console abre no último jogo que você jogou.

| | |
|---|---|
| ![Biblioteca no tema escuro, com um cartucho de Game Boy Advance no centro](docs/ui/telas/biblioteca-escuro.png) | ![Biblioteca no tema claro, com um cartucho de Game Boy Color no centro](docs/ui/telas/biblioteca-claro.png) |

**Jogar é como no console original.** Sem turbo, sem avanço rápido, sem voltar no tempo e sem estados salvos: só os botões que o aparelho tinha. Ao inserir o cartucho, o mapa dos controles aparece enquanto o jogo carrega. MENU guarda o jogo e volta à estante; inserir de novo continua de onde parou. Desligar também: ao ligar, o jogo está lá.

| | |
|---|---|
| ![Mapa dos controles do Game Boy Advance ao inserir o cartucho](docs/ui/telas/controles-gba.png) | ![Jogo de Game Boy Advance em pixels nítidos, com as bordas preenchidas pelas cores da capa](docs/ui/telas/jogo-bordas.png) |

**Pixels nítidos.** O jogo aparece em escala inteira, sem filtro, e as bordas que sobram ganham um fundo desfocado com as cores da capa. Prefere a tela cheia? É um ajuste.

**O celular cuida do resto.** Em Ajustes › Conectar celular, o console cria a própria rede e mostra um QR code. A câmera do celular entra na rede e a página abre sozinha; na primeira vez, o console pergunta se o celular pode entrar. Pela página você envia jogos, troca capas, guarda e devolve saves, escreve notas e leva as capturas de tela para o celular.

| | |
|---|---|
| ![Conectar celular: o QR code da rede do console](docs/ui/telas/conectar.png) | ![Um celular quer entrar: A permite, B recusa](docs/ui/telas/conectar-aprovar.png) |

| Biblioteca | Jogo | Capturas |
|---|---|---|
| ![Página do celular: a estante de jogos com as capas](docs/ui/telas/celular-biblioteca.png) | ![Página do celular: um jogo com capa, save e nota](docs/ui/telas/celular-jogo.png) | ![Página do celular: as capturas de tela do console](docs/ui/telas/celular-capturas.png) |

**Capas sem esforço.** Com o Wi-Fi ligado e uma chave do [SteamGridDB](https://www.steamgriddb.com), o próprio console busca as capas, de um jogo ou de todos. Ou envie a sua pela página do celular.

**Feito para durar a bateria.** O Wi-Fi fica desligado por padrão e desliga sozinho depois de 5 minutos sem uso. O motor de emulação é próprio e leve: o RetroArch não entra no sistema.

| | |
|---|---|
| ![Opções do jogo: capa, capturas, nota, ocultar e apagar](docs/ui/telas/opcoes.png) | ![Ajustes do console](docs/ui/telas/ajustes.png) |

As telas saem do simulador de mesa, com capas criadas para os exemplos. O insertOS não distribui jogos, capas nem BIOS.

## Instalar

O insertOS está em **beta**, a caminho da versão 1.0. O passo a passo, do cartão formatado ao primeiro jogo, está em [**Instalar o insertOS**](docs/instalacao.md). Em resumo:

1. Baixe o zip da versão mais nova em [Versões](https://github.com/rHiiT/insertOS/releases).
2. Formate um cartão microSD em FAT32 e extraia o zip na raiz dele.
3. Coloque os jogos em `Roms/GB`, `Roms/GBC` e `Roms/GBA`, ou envie pelo celular depois.
4. Ligue o console.

O PICO-8 saiu do plano até a 1.0 e volta depois dela.

## Para quem desenvolve

O insertOS é um derivado do [Onion OS](https://github.com/OnionUI/Onion). Do Onion vêm o runtime, o keymon (botões, suspensão, capturas) e a instalação; o launcher, o motor de emulação e a página do celular são novos.

| Caminho | O que é |
|---|---|
| [`src/insertLauncher/`](src/insertLauncher) | Launcher (C + SDL 1.2): a estante de cartuchos, Ajustes, Opções do jogo e Conectar celular. Substitui o `MainUI` da Miyoo |
| [`src/insertMotor/`](src/insertMotor) | Motor de emulação: roda os cores libretro (Gambatte, gpSP, mGBA) sem o RetroArch, com saída pelo blitter 2D do console |
| [`src/insertServidor/`](src/insertServidor) | Servidor da página do celular (CivetWeb): portal cativo, aprovação do celular no console, jogos, capas, saves e capturas |
| [`tools/simulador/`](tools/simulador) | Simulador de mesa: o launcher no PC, com a página do celular funcionando de verdade |
| [`docs/`](docs) | Decisões de UX ([`docs/ux/`](docs/ux)), sistema visual ([`docs/ui/`](docs/ui)), motor ([`docs/motor/`](docs/motor)), registro de uso e versões |

**Simulador no PC.** O launcher roda numa janela 2×, para testar UX e UI sem o console. Detalhes em [`tools/simulador/README.md`](tools/simulador/README.md).

```sh
tools/simulador/roms-exemplo.sh ~/insertos-roms   # biblioteca de exemplo (arquivos vazios)
tools/simulador/simular.sh ~/insertos-roms
```

Teclas: setas, Espaço = A, Ctrl = B, Shift = X, Alt = Y, `E`/`T` = L1/R1, Tab/Backspace = L2/R2, Esc = MENU.

**Build.** O simulador compila na imagem Docker `insertos-dev` (`make dev-image`, ver [`docker/README.md`](docker/README.md)) ou com o SDL 1.2 do sistema. A imagem para o cartão sai da toolchain do Miyoo:

```sh
make with-toolchain CMD="release SEM_RA=1"   # zip em release/
```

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
