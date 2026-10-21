# Simulador de mesa

O launcher do insertOS rodando no PC, numa janela 2×, para testes de UX e UI. Não roda jogos: ao inserir um cartucho, o terminal mostra o jogo que abriria e o launcher volta, como no retorno de um jogo no aparelho.

```sh
tools/simulador/simular.sh /caminho/das/roms
```

As ROMs podem ser arquivos vazios: o launcher só lê nome e extensão. Para uma biblioteca pronta, com nomes reais nos 4 sistemas:

```sh
tools/simulador/roms-exemplo.sh ~/insertos-roms
tools/simulador/simular.sh ~/insertos-roms
```

O launcher é compilado na imagem `insertos-dev` (`make dev-image`) ou, se ela não existir, com o SDL 1.2 do sistema. Estado e recentes ficam em `~/.local/share/insertos-simulador/`; apague a pasta para simular o primeiro uso.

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
| SELECT | Ctrl direito | Back (só o insertMotor usa) |
| MENU | Esc | Guide (botão central) |

O mapa do controle segue a **posição** dos botões: o A do Miyoo fica à direita, como o B do Xbox.

Outro controle: rode com `INSERT_CONTROLE_DEBUG=1` para ver o número de cada botão e ajuste com `INSERT_CONTROLE_MAPA`, por exemplo `INSERT_CONTROLE_MAPA="A=1,B=0,L1=4,R1=5,X=3,Y=2,START=7,MENU=8,SELECT=6"`.

## Variáveis

| Variável | Padrão no simulador | Efeito |
|---|---|---|
| `INSERT_ESCALA` | `2` | Ampliação inteira da janela (640×480 × escala) |
| `INSERT_CONTROLE` | `1` | Lê o primeiro controle conectado |
| `INSERT_SAVES` | `~/.local/share/insertos-simulador/saves` | Pasta de saves/estados que "Só o save" e "Jogo e save" limpam (no aparelho, `/mnt/SDCARD/Saves/CurrentProfile`) |
| `INSERT_BATERIA` | `76` | Nível da bateria na barra (no aparelho vem de `/tmp/percBat`). Teste o alerta com `INSERT_BATERIA=7` |
| `INSERT_FALHA` | `0` | Conectar celular: com `1`, simula a rede do console sem subir (tela de erro) |
| `INSERT_NA_REDE` | `6` | Conectar celular: segundos até simular o celular entrando na rede (a tela passa ao QR da página); `0` nunca |
| `INSERT_PORTA` | `8080` | Porta do servidor da página do celular |
| `INSERT_WIFI_OCIOSO_S` | `300` | Segundos sem uso até o Wi-Fi de casa desligar sozinho e a tela Conectar celular fechar sozinha (vale também no aparelho). Para testar, `10` |
| `INSERT_SGDB_BASE` / `INSERT_SGDB_CDN` | (o SteamGridDB de verdade) | API e CDN das capas; aponte para o `sgdb_falso.py` nos testes |
| `INSERT_DESEMPENHO` / `INSERT_CPUFREQ` | o `desempenho.sh` do repositório / `~/.local/share/insertos-simulador/cpufreq` | Perfis do menu rápido (MENU + A): o script escreve governor e frequência máxima numa pasta falsa, nunca no `/sys` do PC. Sem `INSERT_DESEMPENHO`, a troca de perfil não aplica nada |
| `INSERT_CARREGANDO` | (vazio) | Com `1`, o menu rápido mostra a bateria carregando |

## Menu rápido no jogo

No aparelho, MENU + A no jogo roda `insertLauncher --menu-rapido` por cima do RetroArch pausado (ver [docs/ux/menu-rapido.md](../../docs/ux/menu-rapido.md)). No PC, o mesmo modo abre numa janela com uma imagem qualquer no lugar do jogo:

```sh
INSERT_ESCALA=2 INSERT_DESEMPENHO=static/build/.tmp_update/script/desempenho.sh \
INSERT_CPUFREQ=~/.local/share/insertos-simulador/cpufreq \
~/.cache/insertos-simulador/insertLauncher --menu-rapido src/insertLauncher/res \
    static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf ~/.local/share/insertos-simulador/estado.txt \
    --fundo docs/ui/telas/jogo-bordas.png --jogo "/caminho/do/jogo.gba"
```

Esc (MENU) + espaço (A) ou Ctrl (B) fecham. `INSERT_ROTEIRO` e `INSERT_CAPTURA` valem como na biblioteca (`M`/`m` apertam e soltam o MENU).

## Conectar celular

No simulador, a tela não mexe no Wi-Fi do PC: o `tools/simulador/conectar.sh` sobe o servidor de verdade com o IP do PC na rede local. A tela mostra os dois QR codes como no aparelho, mas a rede do primeiro (`insertOS-1A2B`) é fictícia: com o celular na mesma rede do PC, pule o passo 1 e aponte a câmera para o QR code da página. Jogos, capas e saves enviados vão para a pasta de ROMs e para `~/.local/share/insertos-simulador/`; a chave do SteamGridDB salva pela página fica na mesma pasta. Se o celular não abrir a página, confira se o firewall do PC libera a porta 8080.

## Capas do SteamGridDB

Opções (Y) › Buscar capa e Ajustes › Buscar capas usam o curl do sistema e a chave salva pela página do celular em `~/.local/share/insertos-simulador/steamgriddb.key`. Com a chave e internet, a busca é real.

Para testar sem internet, use o SteamGridDB falso (`tools/simulador/sgdb_falso.py`): serve a API e PNGs gerados na hora, com um caso para cada caminho (lista de jogos para "Tetris", jogo sem capas para "Alleyway", nada encontrado para "Shantae"). Aceita qualquer chave, menos `chave-recusada` (401). `--atraso 0.5` simula rede lenta (para ver o progresso e cancelar com B) e `--cair-apos N` derruba a conexão depois de N pedidos.

```sh
python3 -I tools/simulador/sgdb_falso.py --porta 8765 &
# sem chave salva pela página, qualquer uma serve para o servidor falso
k=~/.local/share/insertos-simulador/steamgriddb.key; [ -s "$k" ] || echo teste > "$k"
INSERT_SGDB_BASE=http://127.0.0.1:8765/api/v2 INSERT_SGDB_CDN=http://127.0.0.1:8765/cdn/ \
    tools/simulador/simular.sh /tmp/roms-copia
```

As capas aplicadas vão para a pasta `Imgs` das ROMs: use uma cópia se não quiser mexer na sua. Fora do `simular.sh`, `INSERT_DADOS` diz a pasta da chave (sem ele, o launcher lê `/mnt/SDCARD/.tmp_update/config/steamgriddb.key`, como no aparelho) e `INSERT_RAIZ`, a raiz do repositório, para o curl usar o `cacert.pem` do cartão.

## Limites

O simulador valida navegação, visual, animação e atalhos. Não substitui o aparelho: a tela de 3,5", o tamanho dos botões e o desempenho real só se avaliam no Miyoo.

## Atualização pelo console (OTA)

A parte de rede do OTA (`src/insertLauncher/atualizacao_rede.c`) tem um GitHub falso, `ota_falso.py`, servido por HTTPS com um certificado gerado na hora. Ele derruba a conexão no meio, recusa o `Range`, anuncia um sha256 errado ou responde com o limite da API. Um comando roda todos os cenários (buscar, baixar, retomar, cancelar e retomar, defeito, sem espaço, sem internet, certificado que não confere):

```sh
tools/simulador/ota_teste.sh
```

Precisa de `gcc`, `curl`, `openssl` e `python3`. O teste compila com ASan/UBSan.
