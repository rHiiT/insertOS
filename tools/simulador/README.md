# Simulador de mesa

O launcher do OrangeOS rodando no PC, numa janela 2×, para testes de UX e UI. Não roda jogos: ao inserir um cartucho, o terminal mostra o jogo que abriria e o launcher volta, como no retorno de um jogo no aparelho.

```sh
tools/simulador/simular.sh /caminho/das/roms
```

As ROMs podem ser arquivos vazios: o launcher só lê nome e extensão. Para uma biblioteca pronta, com nomes reais nos 4 sistemas:

```sh
tools/simulador/roms-exemplo.sh ~/orangeos-roms
tools/simulador/simular.sh ~/orangeos-roms
```

O launcher é compilado na imagem `orangeos-dev` (`make dev-image`) ou, se ela não existir, com o SDL 1.2 do sistema. Estado e recentes ficam em `~/.local/share/orangeos-simulador/`; apague a pasta para simular o primeiro uso.

## Controles

| Miyoo | Teclado | Controle (estilo Xbox) |
|---|---|---|
| Direcional | Setas | D-pad ou analógico esquerdo |
| A | Espaço | B (botão da direita) |
| B | Ctrl esquerdo | A (botão de baixo) |
| L1 / R1 | E / T | LB / RB |
| L2 / R2 | Tab / Backspace | LT / RT |
| X | Shift esquerdo | Y (botão de cima) |
| Y | Alt esquerdo | X (botão da esquerda) |
| START | Enter | Start |
| MENU | Esc | Guide (botão central) |

O mapa do controle segue a **posição** dos botões: o A do Miyoo fica à direita, como o B do Xbox.

Outro controle: rode com `ORANGE_CONTROLE_DEBUG=1` para ver o número de cada botão e ajuste com `ORANGE_CONTROLE_MAPA`, por exemplo `ORANGE_CONTROLE_MAPA="A=1,B=0,L1=4,R1=5,X=3,Y=2,START=7,MENU=8"`.

## Variáveis

| Variável | Padrão no simulador | Efeito |
|---|---|---|
| `ORANGE_ESCALA` | `2` | Ampliação inteira da janela (640×480 × escala) |
| `ORANGE_CONTROLE` | `1` | Lê o primeiro controle conectado |
| `ORANGE_SAVES` | `~/.local/share/orangeos-simulador/saves` | Pasta de saves/estados que "Apagar jogo e saves" limpa (no aparelho, `/mnt/SDCARD/Saves/CurrentProfile`) |
| `ORANGE_BATERIA` | `76` | Nível da bateria na barra (no aparelho vem de `/tmp/percBat`). Teste o alerta com `ORANGE_BATERIA=7` |
| `ORANGE_FALHA` | `0` | Conectar celular: com `1`, simula a rede do console sem subir (tela de erro) |
| `ORANGE_PORTA` | `8080` | Porta do servidor da página do celular |

## Conectar celular

No simulador, a tela não mexe no Wi-Fi do PC: o `tools/simulador/conectar.sh` sobe o servidor de verdade com o IP do PC na rede local. A tela mostra os dois QR codes como no aparelho, mas a rede do primeiro (`OrangeOS-1A2B`) é fictícia: com o celular na mesma rede do PC, pule o passo 1 e aponte a câmera para o QR code da página. Jogos, capas e saves enviados vão para a pasta de ROMs e para `~/.local/share/orangeos-simulador/`; a chave do SteamGridDB salva pela página fica na mesma pasta. Se o celular não abrir a página, confira se o firewall do PC libera a porta 8080.

## Limites

O simulador valida navegação, visual, animação e atalhos. Não substitui o aparelho: a tela de 3,5", o tamanho dos botões e o desempenho real só se avaliam no Miyoo.
