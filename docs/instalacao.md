# Instalar o OrangeOS no Miyoo Mini Plus

> Versão de teste: **0.1.0-alpha.1**. É a primeira vez no aparelho: espere problemas e anote tudo (ver "O que testar").

## Você vai precisar

- Miyoo Mini Plus com bateria carregada.
- Um cartão microSD de **8 GB ou mais** (de marca; cartões genéricos que vêm com o console costumam falhar). O zip ocupa ~430 MB; o resto fica para os jogos.
- Um computador com leitor de cartão.
- O arquivo **`OrangeOS-v0.1.0-alpha.1.zip`**, na página do release no GitHub (Assets).

## 1. Guarde o que já está no cartão

Se o cartão tem jogos e saves de outro sistema, copie tudo para o computador antes. A formatação apaga o cartão. Os saves do Onion ficam em `Saves/`; os jogos, em `Roms/`.

## 2. Formate o cartão em FAT32

O Miyoo só lê **FAT32** (tabela de partição **MBR**). exFAT e NTFS não funcionam.

- **Windows**: até 32 GB, clique com o botão direito no cartão › Formatar › Sistema de arquivos **FAT32**. Acima de 32 GB, o Windows não oferece FAT32: use o [Rufus](https://rufus.ie) (Dispositivo: o cartão; Seleção de boot: **Não inicializável**; Sistema de arquivos: **FAT32**).
- **macOS**: Utilitário de Disco › Visualizar › Mostrar Todos os Dispositivos › selecione o **cartão** (o dispositivo, não o volume) › Apagar › Formato **MS-DOS (FAT)**, Esquema **Mapa de Partição Mestre (MBR)**.
- **Linux**: no GNOME Discos, formate o cartão com particionamento **MBR/DOS** e uma partição **FAT** (ou `sudo mkfs.vfat -F 32 /dev/sdX1` depois de criar a tabela MBR). Confira o dispositivo duas vezes: formatar o disco errado apaga o computador.

## 3. Copie o OrangeOS para o cartão

1. Extraia o zip **na raiz do cartão**: as pastas `.tmp_update`, `miyoo`, `RetroArch`, `BIOS`, `Themes` e as outras ficam direto no cartão, não dentro de uma pasta `OrangeOS-v0.1.0-alpha.1`.
2. A pasta `.tmp_update` começa com ponto e fica oculta no macOS e no Linux. Ela precisa estar lá: no macOS, `Cmd + Shift + .` mostra os ocultos no Finder.
3. No macOS, rode `dot_clean /Volumes/<nome do cartão>` no Terminal antes de ejetar (remove os arquivos `._*` que o Finder cria).
4. Ejete o cartão com segurança.

## 4. Primeira inicialização

1. Coloque o cartão no Miyoo e ligue (segure POWER).
2. O instalador roda sozinho: barra de progresso "Instalando OrangeOS..." e depois "RetroArch". Leva alguns minutos. **Não desligue** nem tire o cartão.
3. No fim, o console abre o OrangeOS com a biblioteca vazia: "Nenhum jogo no cartão".

Nada para escolher: GB, GBC, GBA e PICO-8 já vêm prontos.

## 5. Coloque os jogos

- **Pelo celular**: na biblioteca vazia, aperte **A** (Conectar celular). O console cria a própria rede: escaneie o primeiro QR code para entrar nela e o segundo para abrir a página. Em **Enviar**, escolha os jogos.
- **Pelo computador**: copie os arquivos para `Roms/GB`, `Roms/GBC`, `Roms/GBA` e `Roms/PICO` no cartão (`.gb`, `.gbc`, `.gba`, `.p8`, `.p8.png`). Jogos compactados (`.zip`) ainda não são reconhecidos.

A chave do SteamGridDB (para capas) se salva na aba **Ajustes** da página do celular; as capas o console busca com o Wi-Fi de casa ligado (Ajustes › Wi-Fi, no console) em Ajustes › Buscar capas.

## Controles

Ajustes (X) › **Controles** mostra a tabela no console. O essencial:

| Onde | Botão | Faz |
|---|---|---|
| Biblioteca | ← / → | Cartucho anterior / próximo |
| Biblioteca | L1 / R1 | Troca de sistema |
| Biblioteca | A | Joga |
| Biblioteca | X / Y | Ajustes / Opções do jogo |
| No jogo | MENU | Salva e volta à biblioteca |
| Qualquer tela | POWER (toque / segurar) | Suspende / desliga |
| Qualquer tela | MENU + ↑ / ↓ | Brilho |
| Qualquer tela | MENU + R1 | Screenshot |

## O que testar

Anote o que acontecer (foto da tela ajuda; MENU + R1 salva um screenshot em `Screenshots/`):

1. Instalação: terminou sozinha? Quanto tempo levou?
2. Biblioteca: abre rápido? Carrossel, troca de sistema e salto de letra fluidos?
3. Conectar celular: a rede do console aparece? O QR code de Wi-Fi conecta? A página abre? Na segunda vez, o celular entra sozinho na rede?
4. Envio de um jogo de cada sistema pelo celular; ao fechar Conectar, os jogos aparecem.
5. Jogar GB, GBC, GBA e PICO-8: imagem nítida (pixel perfect), bordas com o fundo desfocado, som, desempenho.
6. MENU no jogo volta à biblioteca; inserir o cartucho de novo continua de onde parou.
7. POWER: toque suspende e acorda; segurar desliga salvando.
8. Brilho (MENU + ↑/↓), volume e screenshot.
9. Com o Wi-Fi de casa ligado, abra e feche Conectar celular: o Wi-Fi de casa volta sozinho?
10. Capas do SteamGridDB (chave salva pela página, busca pelo console no Wi-Fi de casa).
11. Bateria: quanto tempo dura jogando? E parada na biblioteca?

Se algo der errado, os registros ficam em `.tmp_update/logs/` no cartão: copie a pasta junto com o relato.

## Voltar ao sistema anterior

Formate o cartão de novo e instale o outro sistema. O OrangeOS não mexe no firmware interno do Miyoo: tudo fica no cartão.
