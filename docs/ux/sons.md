# Sons da interface

> Decidido em 2026-10-22. Pedido para a 1.0: sons de interface satisfatórios, com opção de ligar e desligar. Revisado no mesmo dia: **cada som representa uma ação**, e o estilo é o do **GBA**, para combinar com a interface em pixels.

## Princípio

Cada som diz uma coisa: o que a pessoa fez ou o que aconteceu. Sons diferentes para ações diferentes, o mesmo som para a mesma ação em qualquer tela. Os mais frequentes são os mais curtos e baixos; os que marcam um momento (inserir o cartucho, sucesso) são os mais cheios.

## Estilo GBA

Os sons são **originais**, sintetizados por `tools/sons/gerar_sons.py` com um mini-APU do Game Boy Advance (nenhuma amostra de terceiros, nada copiado de jogo):

- **pulse**: onda quadrada com ciclo de 12,5 / 25 / 50 / 75 %, afinada pelo registrador de 11 bits (`f = 131072 / (2048 − x)`, então as notas saem quantizadas como no hardware) e volume de 4 bits (0 a 15) em degraus;
- **wave**: 32 amostras de 4 bits (os graves e as pancadas);
- **noise**: LFSR de 15 ou 7 bits (as pancadas e o "metálico").

Os canais são gerados a 8 × 32,768 kHz, descem para a taxa do GBA (32,768 kHz), são quantizados em **8 bits** e sobem para 48 kHz por interpolação linear. O degrau do volume de 4 bits e a quantização de 8 bits são o "granulado" de bits. A média da onda é zerada (o capacitor de saída do GBA bloqueia o DC; sem isso o pulso de 25 % estala ao ligar e ao desligar).

## O que toca

| Ação | Som | Duração | Pico |
|---|---|---|---|
| Mover o cursor (direcional, L2/R2) | `mover`: um tique, Mi6, no máximo 1 a cada 55 ms | 34 ms | −13 dBFS |
| Trocar de sistema (L1/R1) | `sistema`: o segundo tique, Fá#6 | 44 ms | −12 dBFS |
| Confirmar (A) | `confirmar`: Mi6 → Si6 | 250 ms | −10 dBFS |
| Voltar (B), fechar painel ou tela | `voltar`: Ré6 → Sol5, mais fosco | 200 ms | −10 dBFS |
| Abrir painel ou tela (X, Y, subtelas) | `abrir`: Dó6 Mi6 Sol6 subindo | 200 ms | −10 dBFS |
| Ligar algo (Sons, Wi-Fi, tela cheia, tema claro) | `ligar`: Lá5 → Mi6 | 165 ms | −10 dBFS |
| Desligar algo | `desligar`: Mi6 → Lá5 | 165 ms | −10 dBFS |
| Pedir confirmação (apagar, ocultar, jogar do início, celular pedindo para entrar) | `aviso`: dois bipes finos iguais (pulse 12,5 %) | 180 ms | −9 dBFS |
| Apagar ou ocultar | `apagar`: ruído que cai e um grave que desce | 150 ms | −9 dBFS |
| Terminar bem (capa aplicada, lote de capas, rede conectada) | `sucesso`: Dó6 Mi6 Sol6 Dó7 | 410 ms | −8 dBFS |
| Não deu / não pode (sem internet, senha errada, nada para abrir, sem arte) | `erro`: dois zumbidos graves | 240 ms | −9 dBFS |
| O direcional bate no fim da lista (primeiro/último jogo, topo/fim de Ajustes e Opções) | `limite`: um "tum" baixo e seco (Sol3) | 46 ms | −12 dBFS |
| O cartucho entra | `inserir`: pancada, encaixe e o jingle Mi6 → Si6 | 450 ms | −7 dBFS |
| Volta de um jogo | `ejetar`: estalo e um tom que cai | 160 ms | −8 dBFS |
| Aparelho liga | `boot`: Dó5 Mi5 Sol5 Dó6 e o acorde Mi6+Sol6 sobre um grave | 690 ms | −8 dBFS |
| Aparelho desliga (pelo botão) | `adeus`: Sol5 Mi5 Dó5 Sol4 e o grave que some | 630 ms | −8 dBFS |
| Suspender (pelo botão) | `suspender`: duas notas descendo, discretas | 240 ms | −10 dBFS |
| Acordar | `acordar`: duas notas subindo | 240 ms | −10 dBFS |
| Celular terminou de enviar um arquivo | `sucesso` | | |
| Espaço e START no teclado de texto | `confirmar` | | |

## Como os sons são escolhidos

Um som por quadro, o de maior prioridade (`som_marcar` / `som_resolver`, em `som.h`):

1. **Tecla** (prioridade 1): o que o botão faz sozinho. Direcional e L2/R2 → `mover`, A → `confirmar`, B → `voltar`, L1/R1 → `sistema`. X e Y não têm som próprio.
2. **Tela** (2): a tela que abriu ou fechou. A profundidade manda: a biblioteca é 0, os painéis (Ajustes, Opções, atalhos) 1, o resto 2. Aprofundar toca `abrir`, subir toca `voltar`. É por aqui que X e Y soam.
3. **Resultado** (3): o que a ação deu. `ligar`/`desligar`, `aviso`, `apagar`, `sucesso`, `erro`.

Assim, apertar A em Ajustes › Wi-Fi toca `abrir` uma vez (e não `confirmar` mais `abrir`), e a capa aplicada toca `sucesso` (e não o `voltar` da tela que fecha). `inserir` e `ejetar` vêm das animações e tocam na hora.

## Sons do sistema (sem o launcher aberto)

`boot`, `adeus`, `suspender` e `acordar` acontecem fora do launcher, então tocam pelo modo de ajuda `insertLauncher --som <nome> <res> <estado> [espera-max-ms]`, que toca um som e sai (o `main` tira o `LD_PRELOAD` do ambiente logo no início, como no launcher). Ele respeita Ajustes › Sons e espera o `audioserver` subir até o limite; sem ele, sai calado.

- **Boot** (`runtime.sh`): logo depois do `bootScreen "Boot"`, em segundo plano, o `audioserver` sobe e o `boot` toca assim que o dispositivo abre (até 4 s). Não segura o boot.
- **Desligar** (`runtime.sh`, `check_off_order`): o `adeus` sai dentro do `sleep 1` que já existia para mostrar a tela de saída. Desligando sozinho por **inatividade** (a tela estava apagada), o `keymon` deixa a marca `/tmp/off_sem_som` e o aparelho desliga em silêncio. Bateria fraca e desligar pelo botão tocam.
- **Suspender e acordar** (`keymon`): `suspender` toca antes de congelar os processos, no máximo 0,5 s de espera pelo dispositivo; só quando a suspensão veio do **botão** (a de inatividade é silenciosa). `acordar` toca em segundo plano depois de reativar os processos. Suspensão forçada (POWER segurado) não toca.

## Menu rápido dentro do jogo (em teste, desligado por padrão)

O jogo pausado fica mudo (`setVolume(0)` do `keymon`), então o painel era silencioso. Com o arquivo **`/mnt/SDCARD/.tmp_update/config/.somMenuRapido`** no cartão, o `keymon` não cala o jogo e o painel toca os sons de sempre (direcional → `mover`, A → `confirmar`, B → `voltar`, VOL± → `mover`). O painel abre o `libpadsp` e o `audioserver` serve os dois clientes. **Risco a conferir**: o áudio do jogo pausado pode chiar ou repetir um pedaço do buffer (o motivo do `setVolume(0)`). Sem o arquivo, nada muda. Se funcionar sem chiado, vira o padrão.

## Ainda sem som (de propósito)

- A suspensão pela inatividade, o desligar por inatividade e a suspensão forçada: ficam em silêncio de propósito.
- O fim das listas do Wi-Fi, Capturas, Armazenamento e do teclado de texto: só a biblioteca, Ajustes e Opções tocam `limite`.
- Y (espaço) e START no teclado tocam `confirmar`, B apaga letra e toca `voltar`; L1/R1 trocam a camada e tocam `sistema`.

## Ajustes › Sons

`< Ligados >` ou `< Desligados >` (padrão: ligados), guardado no estado do launcher (`insertLauncher.state`, linha `sons`). Ao ligar, toca `ligar` como prévia; ao desligar, o último som é o `desligar`. Vale para todos os sons, também os do sistema (`boot`, `adeus`, `suspender`, `acordar`). O volume e o mudo do sistema valem.

## Como funciona

- `src/insertLauncher/som.c`: carrega os WAVs (48 kHz, estéreo, 16 bits) depois do primeiro quadro. No aparelho toca por uma thread com um mixer de 4 vozes no `/dev/dsp` do `audioserver` (o mesmo caminho do motor); o laço da interface só empilha o pedido e nunca espera o dispositivo.
- O `runtime.sh` sobe o `audioserver` em segundo plano e abre o launcher com o `libpadsp` no `LD_PRELOAD`; o launcher tira essa variável do próprio ambiente ao abrir, para os processos que ele inicia (Wi-Fi, curl) não herdarem a biblioteca.
- O dispositivo abre no primeiro som e fecha depois de 5 s sem som. Se não abrir ou parar de consumir, o launcher fica mudo, tenta de novo a cada 2 s e grava `som_falhou`.
- No PC (simulador) o mesmo mixer toca pelo áudio do SDL. Para testar sem alto-falante: `SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/tmp/saida.raw`.

## Ouvir e ajustar

```sh
python3 tools/sons/gerar_sons.py --previa   # refaz os WAVs e grava /tmp/previa-sons.wav (todos em sequência)
paplay /tmp/previa-sons.wav                 # ou aplay / pw-play
```

Notas, durações, ciclos de trabalho e volumes estão em `sons()`, no próprio script. O build copia `src/insertLauncher/res` para `.tmp_update/res`.

## Registro (docs/registro.md)

`som_aberto`, `som_falhou`, `som_arquivos` (WAVs que faltaram) e `sons_trocados`.

## A conferir no aparelho

1. Toca? (`som_aberto` no `uso.jsonl`; `som_falhou` com o `erro` se não.)
2. O volume e o mudo do sistema mandam nos sons? Os níveis entre os sons estão bons?
3. Atrasa a tecla ou o quadro? (`navegacao` e `tela_pronta` antes e depois.)
4. O `mover` cansa na rolagem segurada? (intervalo de 55 ms em `INTERVALO_MOVER_MS`.)
5. O Wi-Fi e o Conectar seguem normais (o `LD_PRELOAD` não pode vazar para eles)?
6. O `boot` toca com o cartucho girando? Não atrasa o boot (`sistema_ligado` e `launcher_aberto` antes e depois)?
7. O `adeus` sai antes de a tela apagar? O `suspender` atrasa a suspensão? O `acordar` toca depois de a tela voltar?
8. O painel do menu rápido no jogo com o arquivo `.somMenuRapido`: chia ou repete o jogo pausado?
