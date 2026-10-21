<p align="center">
  <img src="docs/ui/telas/capa-giro.gif" width="480" alt="The insertOS cartridge spinning at the center of the library">
</p>

<h1 align="center">insertOS</h1>

<p align="center"><b>Insert. Play. Power off. Come back.</b></p>

<p align="center">
  A system for the <b>Miyoo Mini Plus</b> that gives<br>
  <b>Game Boy</b>, <b>Game Boy Color</b> and <b>Game Boy Advance</b> games back their cartridge feel.
</p>

<p align="center">
  <a href="docs/instalacao.md">Install</a> ·
  <a href="https://github.com/rHiiT/insertOS/releases">Releases</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="README.md">Português</a>
</p>

<p align="center"><sub>The console interface and the docs are in Brazilian Portuguese.</sub></p>

---

## Slow down

Before everything was instant, there was the cartridge.\
You slid it in, turned the console on and waited for the screen to light up.

insertOS gives that time back. There is no turbo here, no fast-forward, no going back. The game runs at the pace it was made for, and every button does only what it did on the device that fit in your hands.

A hard level isn't skipped: it's learned. Victory doesn't fall in a rain of easy rewards; it comes slowly, attempt after attempt, and that's why it stays.

Slowing down isn't missing out. It's finding patience again, the quiet between one session and the next, and the calm of turning the console off knowing it will wait for you exactly where you left.

## What it's like

**The library is a shelf of cartridges.** Each game becomes a pixel-art cartridge with its cover on the label, and the one in the middle slowly spins. One system at a time: L1 and R1 switch systems, L2 and R2 jump between letters. The console opens on the last game you played.

| | |
|---|---|
| ![Library in the dark theme, a Game Boy Advance cartridge in the middle](docs/ui/telas/biblioteca-escuro.png) | ![Library in the light theme, a Game Boy Color cartridge in the middle](docs/ui/telas/biblioteca-claro.png) |

**Playing is like on the original console.** No turbo, no fast-forward, no rewind and no save states: only the buttons the device had. When you insert a cartridge, the controls map shows up while the game loads. MENU saves and goes back to the shelf; insert it again and you continue where you stopped. Powering off works the same way: turn it on and the game is there.

| | |
|---|---|
| ![Game Boy Advance controls map shown when inserting the cartridge](docs/ui/telas/controles-gba.png) | ![Game Boy Advance game in sharp pixels, borders filled with the cover colors](docs/ui/telas/jogo-bordas.png) |

**Sharp pixels.** Games are shown at integer scale with no filter, and the leftover borders get a blurred background in the cover's colors. Prefer full screen? It's a setting.

**Your phone does the rest.** In Settings › Connect phone, the console creates its own network and shows a QR code. The phone's camera joins the network and the page opens by itself; the first time, the console asks whether that phone may come in. From the page you send games, change covers, back up and restore saves, write notes and take your screenshots to the phone.

| | |
|---|---|
| ![Connect phone: the QR code for the console's network](docs/ui/telas/conectar.png) | ![A phone wants to join: A allows, B refuses](docs/ui/telas/conectar-aprovar.png) |

| Library | Game | Screenshots |
|---|---|---|
| ![Phone page: the game shelf with covers](docs/ui/telas/celular-biblioteca.png) | ![Phone page: a game with cover, save and note](docs/ui/telas/celular-jogo.png) | ![Phone page: the console's screenshots](docs/ui/telas/celular-capturas.png) |

**Covers without effort.** With Wi-Fi on and a [SteamGridDB](https://www.steamgriddb.com) key, the console fetches covers itself, for one game or all of them. Or send your own from the phone.

**Made to save battery.** Wi-Fi is off by default and turns itself off after 5 minutes without use. The emulation engine is its own and lightweight: RetroArch isn't part of the system.

| | |
|---|---|
| ![Game options: cover, screenshots, note, hide and delete](docs/ui/telas/opcoes.png) | ![Console settings](docs/ui/telas/ajustes.png) |

Screenshots come from the desktop simulator, with covers made for the examples. insertOS doesn't distribute games, covers or BIOS files.

## Install

insertOS is in **beta**, on its way to 1.0. The step-by-step guide, from formatting the card to the first game, is in [**Instalar o insertOS**](docs/instalacao.md) (Portuguese). In short:

1. Download the latest zip from [Releases](https://github.com/rHiiT/insertOS/releases).
2. Format a microSD card as FAT32 and extract the zip to its root.
3. Put your games in `Roms/GB`, `Roms/GBC` and `Roms/GBA`, or send them from the phone later.
4. Turn the console on.

PICO-8 is out of the plan until 1.0 and comes back after it.

## For developers

insertOS is a derivative of [Onion OS](https://github.com/OnionUI/Onion). The runtime, keymon (buttons, sleep, screenshots) and installer come from Onion; the launcher, the emulation engine and the phone page are new.

| Path | What it is |
|---|---|
| [`src/insertLauncher/`](src/insertLauncher) | Launcher (C + SDL 1.2): the cartridge shelf, Settings, Game options and Connect phone. Replaces Miyoo's `MainUI` |
| [`src/insertMotor/`](src/insertMotor) | Emulation engine: runs the libretro cores (Gambatte, gpSP, mGBA) without RetroArch, drawing through the console's 2D blitter |
| [`src/insertServidor/`](src/insertServidor) | Phone page server (CivetWeb): captive portal, phone approval on the console, games, covers, saves and screenshots |
| [`tools/simulador/`](tools/simulador) | Desktop simulator: the launcher on a PC, with the phone page working for real |
| [`docs/`](docs) | UX decisions ([`docs/ux/`](docs/ux)), visual system ([`docs/ui/`](docs/ui)), engine ([`docs/motor/`](docs/motor)), usage log and versions |

**Simulator.** The launcher runs in a 2× window, to test UX and UI without the console. Details in [`tools/simulador/README.md`](tools/simulador/README.md).

```sh
tools/simulador/roms-exemplo.sh ~/insertos-roms   # sample library (empty files)
tools/simulador/simular.sh ~/insertos-roms
```

Keys: arrows, Space = A, Ctrl = B, Shift = X, Alt = Y, `E`/`T` = L1/R1, Tab/Backspace = L2/R2, Esc = MENU.

**Build.** The simulator builds in the `insertos-dev` Docker image (`make dev-image`, see [`docker/README.md`](docker/README.md)) or with the system's SDL 1.2. The SD card image comes from the Miyoo toolchain:

```sh
make with-toolchain CMD="release SEM_RA=1"   # zip in release/
```

## Credits and license

insertOS is a **derivative of [Onion OS](https://github.com/OnionUI/Onion)**, created by Aemiii91 and the Onion community. This repository starts from Onion's full history; the authorship of each original commit is preserved in `git log`. Changes from there on belong to the insertOS project.

- License: **GNU GPL v3.0** (see [`LICENSE`](LICENSE)), inherited from Onion.
- Third-party components keep their own licenses (see `third-party/` and `lib/`).
- [Departure Mono](https://departuremono.com) font by Helena Zhang, under the SIL Open Font License 1.1.
- [Lucide](https://lucide.dev) icons, under the ISC license.
- 3D cartridge model and texture: Game Boy cartridge and box model by [leafthief](https://leafthief.itch.io/gbcartridge), who allows its use with credit.
- [CivetWeb](https://github.com/civetweb/civetweb) 1.16 HTTP server and Project Nayuki's [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) 1.8.0, both under the MIT license.
- Mozilla root certificates (extracted by the [curl](https://curl.se/docs/caextract.html) project), under the Mozilla Public License 2.0.
- Covers are fetched from [SteamGridDB](https://www.steamgriddb.com) with each person's own API key. insertOS doesn't distribute any cover.
- The idea of a library as physical media is inspired by the [Socket](https://retrododo.com/socket-is-a-upcoming-emulator-front-end-that-priortises-cartridge-art/) frontend by Depmots. No Socket asset is used.

insertOS is not affiliated with Onion, Miyoo or Nintendo.
