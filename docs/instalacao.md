# Instalar o insertOS no Miyoo Mini Plus

> O insertOS está em **beta**: baixe a versão mais nova em [Versões](https://github.com/rHiiT/insertOS/releases). Ainda em teste no aparelho: espere problemas e anote tudo (ver "O que testar"). Já tem uma versão anterior? Veja "Atualizar" (o nome muda para insertOS e a rede do console para `insertOS-XXXX`, com a mesma senha).

## Você vai precisar

- Miyoo Mini Plus com bateria carregada.
- Um cartão microSD de **8 GB ou mais** (de marca; cartões genéricos que vêm com o console costumam falhar). O zip tem ~80 MB; o resto fica para os jogos.
- Um computador com leitor de cartão.
- O arquivo **`insertOS-v<versão>.zip`** da versão mais nova, na página [Versões](https://github.com/rHiiT/insertOS/releases) (Assets).

## 1. Guarde o que já está no cartão

Se o cartão tem jogos e saves de outro sistema, copie tudo para o computador antes. A formatação apaga o cartão. Os saves costumam ficar em `Saves/`; os jogos, em `Roms/`.

## 2. Formate o cartão em FAT32

O Miyoo só lê **FAT32** (tabela de partição **MBR**). exFAT e NTFS não funcionam.

- **Windows**: até 32 GB, clique com o botão direito no cartão › Formatar › Sistema de arquivos **FAT32**. Acima de 32 GB, o Windows não oferece FAT32: use o [Rufus](https://rufus.ie) (Dispositivo: o cartão; Seleção de boot: **Não inicializável**; Sistema de arquivos: **FAT32**).
- **macOS**: Utilitário de Disco › Visualizar › Mostrar Todos os Dispositivos › selecione o **cartão** (o dispositivo, não o volume) › Apagar › Formato **MS-DOS (FAT)**, Esquema **Mapa de Partição Mestre (MBR)**.
- **Linux**: no GNOME Discos, formate o cartão com particionamento **MBR/DOS** e uma partição **FAT** (ou `sudo mkfs.vfat -F 32 /dev/sdX1` depois de criar a tabela MBR). Confira o dispositivo duas vezes: formatar o disco errado apaga o computador.

## 3. Copie o insertOS para o cartão

1. Extraia o zip **na raiz do cartão**: as pastas `.tmp_update`, `miyoo`, `BIOS` e as outras ficam direto no cartão, não dentro de uma pasta `insertOS-v<versão>`.
2. A pasta `.tmp_update` começa com ponto e fica oculta no macOS e no Linux. Ela precisa estar lá: no macOS, `Cmd + Shift + .` mostra os ocultos no Finder.
3. No macOS, rode `dot_clean /Volumes/<nome do cartão>` no Terminal antes de ejetar (remove os arquivos `._*` que o Finder cria).
4. Ejete o cartão com segurança.

## 4. Primeira inicialização

1. Coloque o cartão no Miyoo e ligue (segure POWER).
2. O instalador roda sozinho: barra de progresso "1/2: Instalando insertOS…" e depois "2/2: Instalando emuladores…". Leva alguns minutos. **Não desligue** nem tire o cartão.
3. No fim, o console abre o insertOS com a biblioteca vazia: "Nenhum jogo no cartão".

Nada para escolher: GB, GBC e GBA já vêm prontos. O PICO-8 fica para depois da versão 1.0.

## 5. Coloque os jogos

- **Pelo celular**: na biblioteca vazia, aperte **A** (Conectar celular). O console cria a própria rede e mostra um QR code: aponte a câmera do celular, entre na rede e a página abre sozinha. Na primeira vez, aperte **A** no console para deixar o celular entrar. Na página, toque em **Enviar jogos**.
- **Pelo computador**: copie os arquivos para `Roms/GB`, `Roms/GBC` e `Roms/GBA` no cartão (`.gb`, `.gbc`, `.gba`). Uma pasta `Roms/PICO` de antes continua no cartão, mas a biblioteca não a mostra até o PICO-8 voltar, depois da 1.0. Jogos compactados (`.zip`) ainda não são reconhecidos.

## 6. Wi-Fi e capas (opcional)

1. No console, Ajustes (X) › **Wi-Fi**: ligue, escolha a rede e digite a senha no teclado da tela (L1/R1 trocam abc, ABC e símbolos; START conecta).
2. A chave do SteamGridDB se salva na aba **Ajustes** da página do celular (Conectar celular).
3. Com o Wi-Fi ligado: Ajustes › **Buscar capas** preenche todos os jogos sem capa; Opções do jogo (Y) › **Buscar capa** escolhe a capa de um jogo.

O Wi-Fi vem desligado (poupa bateria) e não é usado pelo Conectar celular, que sempre cria a rede do próprio console.

## Atualizar (de uma versão anterior)

1. Desligue o console e coloque o cartão no computador.
2. Extraia o zip novo na raiz do cartão, **substituindo** os arquivos existentes. Jogos, capas e saves não são tocados.
3. Ligue o console: o instalador pergunta o que fazer; escolha **Atualizar (mantém ajustes e saves)**.

### Pelo celular, sem tirar o cartão

A partir da alpha.4 (o console precisa já estar nela ou numa mais nova):

1. Baixe no celular o zip da versão nova (`insertOS-v….zip`, na página de versões).
2. No console: Ajustes › **Conectar celular**, e entre na página pelo celular.
3. Na aba **Ajustes**, em **Atualizar o insertOS**, toque em **Escolher zip** e escolha o arquivo. Deixe a página e o Conectar abertos até o envio terminar.
4. O console confere o zip (é do insertOS, chegou inteiro, a versão é igual ou mais nova, cabe no cartão) e mostra a versão atual e a nova. Toque em **Instalar ao reiniciar** (com pelo menos 20% de bateria ou na tomada).
5. Feche o Conectar celular e reinicie o console (segure POWER para desligar e ligue de novo). A instalação começa sozinha, em modo atualização: jogos, saves e ajustes continuam.

Até o **Instalar ao reiniciar**, nada no sistema muda; se a energia cair no meio, o console liga na versão atual. Para desistir depois de confirmar, toque em **Desfazer** antes de reiniciar. Ver [Conectar celular](ux/conectar-celular.md#atualizar-o-insertos-pelo-celular).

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

1. Instalação: terminou sozinha? Quanto tempo levou? As telas de boot, instalador, carregamento (console desligado na tomada) e desligar mostram a marca insertOS? Os ícones aparecem (na alpha.1 eram quadrados)?
2. Biblioteca: abre rápido? Carrossel, troca de sistema e salto de letra fluidos?
3. Conectar celular: a rede do console aparece? O QR code de Wi-Fi conecta? A página abre? Na segunda vez, o celular entra sozinho na rede?
4. Envio de um jogo de cada sistema pelo celular; ao fechar Conectar, os jogos aparecem.
5. Jogar GB, GBC e GBA: imagem nítida (pixel perfect) e, em Ajustes › Imagem do jogo, tela cheia; bordas com o fundo do launcher, som, desempenho.
6. MENU no jogo volta à biblioteca; inserir o cartucho de novo continua de onde parou.
7. POWER: toque suspende e acorda; segurar desliga salvando.
8. Brilho (MENU + ↑/↓), volume e screenshot.
9. Ajustes › Wi-Fi: a lista de redes aparece? Conecta com a senha certa? Com a senha errada, avisa? Depois de desligar e ligar o console, o interruptor fica como estava?
10. Com o Wi-Fi ligado, abra e feche Conectar celular: o Wi-Fi volta sozinho?
11. Capas: Ajustes › Buscar capas e Opções do jogo › Buscar capa (chave salva pela página). Quanto tempo leva cada capa?
12. Bateria: quanto tempo dura jogando? E parada na biblioteca?
13. Ao inserir o cartucho: a tela com os controles aparece e fica até o jogo abrir (sem o aviso CARREGANDO)? X/Y e L2/R2 não fazem mais nada no jogo?
14. Segurar o MENU (biblioteca e jogo): a tela de atalhos aparece e some ao soltar? Um toque curto no jogo ainda salva e volta?
15. MENU + A (biblioteca e jogo): o menu rápido abre? No jogo, nenhum botão apertado com o painel aberto chega ao jogo? Troque o brilho; feche com B. Lista completa em [docs/ux/menu-rapido.md](ux/menu-rapido.md).
16. Página do celular: o relógio do console ficou certo? Adicione uma rede Wi-Fi pela página e veja se o console conecta com o Wi-Fi ligado. Aba Fotos mostra os screenshots do MENU + R1?

17. Ícones: aparecem desenhados (não mais quadrados)?
18. Wi-Fi e Conectar: tente ligar o Wi-Fi e abrir o Conectar mesmo que falhe; os logs novos (`logs/insert_wifi.log`, `insert_conectar.log`, `insert_hostapd.log`) contam o que aconteceu.
19. Página: nome de exibição, nota, ocultar jogo, versões e backup dos saves, estado do console.

**Mande o diagnóstico junto com o relato**: na página do celular, aba Ajustes › **Baixar diagnóstico**. O zip traz `diagnostico.txt` (kernel, processador, memória, bateria, rede), os registros do sistema e o registro de uso. **Se a página não abrir** (Conectar falhou), copie do cartão a pasta `.tmp_update/logs/` inteira.

Se algo der errado, os registros ficam em `.tmp_update/logs/` no cartão: copie a pasta junto com o relato.

## Voltar ao sistema anterior

Formate o cartão de novo e instale o outro sistema. O insertOS não mexe no firmware interno do Miyoo: tudo fica no cartão.
