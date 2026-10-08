# Mudanças

Formato baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/); versões em [SemVer](docs/versao.md).

## [0.1.0-alpha.1] - 2026-10-07

Primeira versão para teste no aparelho ([como instalar](docs/instalacao.md)). Parte do Onion 4.4.0-beta-20260120.

### Biblioteca
- Launcher próprio no lugar do MainUI: carrossel de cartuchos em pixel art, um sistema por vez (GB, GBC, GBA, PICO-8), L1/R1 troca de sistema, L2/R2 pula de letra, posição na pílula do sistema.
- Abre no último sistema e no último jogo; sistemas sem jogos ficam ocultos.
- Temas escuro e claro (paleta zinc), fonte Departure Mono, ícones Lucide.
- Capas: label do próprio cartucho no PICO-8, imagens da pasta `Imgs`, SteamGridDB com a chave da pessoa, ou label gerado. Opções do jogo (Y): capa e apagar.
- Ajustes (X): tema, bordas do jogo, Conectar celular, Controles e Sobre.

### Jogo
- Como no console original: sem fast-forward, save state ou rewind; MENU salva e volta à biblioteca; reinserir o cartucho retoma de onde parou.
- Imagem pixel perfect: escala inteira sem filtro (GB, GBC e PICO-8 em 3×, GBA em 2×), bordas com fundo desfocado da capa.
- Atalhos: POWER toque suspende e segurar desliga, VOL±, MENU+↑/↓ brilho, MENU+R1 screenshot; GameSwitcher removido.

### Conectar celular
- QR code e PIN de uso único; rede do console na primeira vez, Wi-Fi de casa depois.
- Página no celular: enviar e apagar jogos, trocar e buscar capas (inclusive para todos os jogos), prévia do cartucho, baixar e enviar saves com proteção contra save do jogo errado e cópia anterior, Wi-Fi de casa e chave do SteamGridDB.

### Sistema
- Instalação sem escolhas: os emuladores de GB, GBC, GBA e PICO-8 vêm instalados; o instalador não abre mais o manual nem o gerenciador de pacotes do Onion.
- Atualização pela rede (OTA) do Onion desligada.
