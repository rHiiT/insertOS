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
| O cartucho entra | `inserir`: pancada, encaixe e o jingle Mi6 → Si6 | 450 ms | −7 dBFS |
| Volta de um jogo | `ejetar`: estalo e um tom que cai | 160 ms | −8 dBFS |

## Como os sons são escolhidos

Um som por quadro, o de maior prioridade (`som_marcar` / `som_resolver`, em `som.h`):

1. **Tecla** (prioridade 1): o que o botão faz sozinho. Direcional e L2/R2 → `mover`, A → `confirmar`, B → `voltar`, L1/R1 → `sistema`. X e Y não têm som próprio.
2. **Tela** (2): a tela que abriu ou fechou. A profundidade manda: a biblioteca é 0, os painéis (Ajustes, Opções, atalhos) 1, o resto 2. Aprofundar toca `abrir`, subir toca `voltar`. É por aqui que X e Y soam.
3. **Resultado** (3): o que a ação deu. `ligar`/`desligar`, `aviso`, `apagar`, `sucesso`, `erro`.

Assim, apertar A em Ajustes › Wi-Fi toca `abrir` uma vez (e não `confirmar` mais `abrir`), e a capa aplicada toca `sucesso` (e não o `voltar` da tela que fecha). `inserir` e `ejetar` vêm das animações e tocam na hora.

## Ainda sem som (de propósito)

- O menu rápido dentro do jogo, o boot, o desligar e a suspensão: são outros processos ou não têm áudio (o jogo pausado segura o dispositivo).
- O fim da lista: o direcional toca `mover` mesmo onde nada se mexe (um som de "limite" ficaria para depois).
- O teclado de texto: o direcional e A seguem `mover` e `confirmar`; Y (apagar letra) e START não têm som.
- O celular que conectou ou terminou um envio: o launcher não recebe um sinal de "terminou" (só o pedido de entrada, que toca `aviso`).

## Ajustes › Sons

`< Ligados >` ou `< Desligados >` (padrão: ligados), guardado no estado do launcher (`insertLauncher.state`, linha `sons`). Ao ligar, toca `ligar` como prévia; ao desligar, o último som é o `desligar`. O volume e o mudo do sistema valem.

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
