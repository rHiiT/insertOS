# Mudanças

Formato baseado em [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/); versões em [SemVer](docs/versao.md).

## [0.1.0-alpha.6] - 2026-10-08

### Jogo
- Bordas do jogo (escala inteira) passam a usar o mesmo fundo do launcher — cor do tema e grade de pontos — em vez do desfoque com as cores da capa.

## [0.1.0-alpha.5] - 2026-10-08

### Corrigido
- Tela de cabeça para baixo na alpha.4 (efeito da correção dos ícones): a imagem volta a passar pelo caminho que gira a tela no Miyoo, com os ícones certos.
- Rede do console (Conectar celular) não subia: o `hostapd` não achava uma biblioteca (`libatomic`) que o Onion deixa numa pasta à parte.
- Wi-Fi sem redes: a busca achava as redes, mas a lista saía vazia no aparelho; agora o launcher monta a lista a partir do resultado da busca.

## [0.1.0-alpha.4] - 2026-10-08

### Corrigido
- Ícones quadrados no aparelho: a tela de desenho do launcher passa a ser sempre de software (no aparelho era de hardware, e a cópia com transparência ignorava o alfa).
- Wi-Fi sem redes e rede do console que não subia (teste da alpha.3): os scripts de rede gravam log sempre, com a saída de cada passo, e o diagnóstico ganhou a seção Rede, para achar a causa no próximo teste. O Conectar não herda mais o `libpadsp`.

### Biblioteca
- Nome de exibição do jogo (o arquivo não muda), horas jogadas e última partida, manual e nota por jogo (a nota abre no console, em Opções), ocultar jogo.

### Saves
- Últimas 5 versões de cada save, para restaurar pelo celular; backup de todos os saves num zip e restauração com conferência.

### Sistema pelo celular
- Atualizar o insertOS enviando o zip pela página (instala ao reiniciar; vale a partir desta versão), BIOS original do GBA, estado do console (versão, bateria, espaço) com aviso antes de enviar jogos que não cabem, tema, bordas e desempenho pelo celular, e página instalável na tela inicial.

### Registro de uso
- O console registra no cartão o que é usado (telas, jogos, atalhos, erros e tempos) em `logs/uso.jsonl`, que vai no zip do diagnóstico. Nada sai do console sem você.

## [0.1.0-alpha.3] - 2026-10-08

### Marca
- Projeto renomeado para insertOS (antes OrangeOS): boot, instalador, ícone e nome do cartão, página do celular e a rede do console (`insertOS-XXXX`, mesma senha; o celular pede a senha uma vez). A marca deixa o laranja e usa só a paleta zinc: cartucho com label escuro. Cartões já instalados mantêm o último jogo, as capas e a rede pela migração.

### Jogo
- Ao inserir o cartucho, uma tela mostra os botões do Miyoo → os do console original (GB, GBC, GBA, PICO-8); some em 2 s ou com A, B volta. Ela fica na tela enquanto o jogo carrega, no lugar do aviso "CARREGANDO". Ajustes › Controles ganhou uma página por sistema.
- Sem turbo (X/Y), troca de paleta (L2/R2 no GB) e acelerar (R2 no GBA), herdados do Onion: só os botões do console original. Cartões já instalados mudam pela migração.
- Segurar o MENU sozinho (~0,6 s) mostra todos os atalhos, na biblioteca e no jogo (o jogo pausa); soltar fecha. Com outro botão junto, vale o combo de sempre.

### Menu rápido
- MENU + A abre um painel à direita, na biblioteca e no jogo (o jogo pausa): desempenho (Economia, Equilibrado, Máximo; geral ou só para o jogo), brilho, volume, bateria, bordas do jogo e Wi-Fi. Os ajustes do RetroArch, antes em MENU + A na biblioteca, viraram o último item do painel.

### Celular
- O relógio do console se acerta sozinho pela hora e o fuso do celular ao conectar; o relógio da biblioteca segue o fuso.
- Redes Wi-Fi do console: listar, adicionar (com a senha digitada no celular) e esquecer. O console conecta com o Wi-Fi ligado.
- Aba Fotos: as capturas do MENU + R1, para ver, baixar e apagar.
- Baixar diagnóstico: zip com o diagnóstico do aparelho e os registros, para enviar num relato.

### Sistema
- Diagnóstico do aparelho a cada boot (`logs/diagnostico.txt`): kernel, processador, memória, bateria e firmware, sem mudar nada.

## [0.1.0-alpha.2] - 2026-10-08

Correções e mudanças a partir do primeiro teste no aparelho.

### Corrigido
- Ícones apareciam como quadrados no aparelho: as imagens com transparência passaram a ser superfícies de software ARGB (a cópia por hardware do Miyoo ignora o alfa).

### Wi-Fi e Conectar celular
- **Wi-Fi** separado do Conectar celular, em Ajustes: interruptor (desligado por padrão, guardado no `system.json` que o boot respeita), lista de redes com sinal e cadeado, conectar, esquecer, aviso de senha errada e de rede que não respondeu.
- Teclado na tela (abc, ABC, símbolos com L1/R1), usado na senha do Wi-Fi.
- **Conectar celular é sempre a rede do console (hotspot)**; se o Wi-Fi estava ligado, ele volta ao fechar a tela. A página do celular perdeu o Wi-Fi de casa e a busca de capas (sem internet no hotspot) e guarda só a chave do SteamGridDB.

### Capas
- Busca no SteamGridDB pelo console, com o Wi-Fi ligado: Opções do jogo (Y) › Buscar capa, com prévia no cartucho e escolha entre as capas; Ajustes › Buscar capas para todos os jogos sem capa, com progresso e B para parar. Só capas PNG (a biblioteca de imagens do aparelho não abre JPEG).

### Marca
- Boot, desligar, bateria fraca, carregamento e instalador com a marca do OrangeOS, em pt-BR; 4 dicas do OrangeOS no instalador no lugar das novidades do Onion; ícone e nome do cartão.
- Quick Guide do Onion removido (inclusive de cartões já instalados).
- PDF e vídeo de exemplo do Onion (`Media/`) removidos, inclusive de cartões já instalados.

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
