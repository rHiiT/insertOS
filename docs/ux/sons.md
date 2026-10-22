# Sons da interface

> Decidido em 2026-10-22. Pedido para a 1.0: sons de interface satisfatórios, no espírito dos consoles Nintendo, com opção de ligar e desligar.

## Princípio

O som confirma que a ação aconteceu e dá peso a ela, sem cansar. Curtos, redondos e suaves (timbre de sino, ataque rápido, decaimento curto). O som mais frequente é o mais baixo e o mais curto; o que marca um momento (inserir o cartucho) é o mais cheio.

Os sons são **originais**, sintetizados por `tools/sons/gerar_sons.py` (nenhuma amostra de terceiros, nada copiado da Nintendo): é o espírito, não a cópia.

## O que toca

| Quando | Som | Duração | Pico |
|---|---|---|---|
| Direcional, L2/R2 | `mover` (3 afinações em rodízio, no máximo 1 a cada 55 ms) | 90 ms | −13 dBFS |
| A | `confirmar` (duas notas subindo, a segunda com cauda de sino) | 495 ms | −10 dBFS |
| B | `voltar` (duas notas descendo, mais foscas) | 200 ms | −10 dBFS |
| L1/R1 | `sistema` (sopro que sobe e um tique no fim) | 185 ms | −9 dBFS |
| O cartucho entra | `inserir` (pancada seca, estalo e o sino de "pronto") | 620 ms | −7 dBFS |
| Volta de um jogo (o cartucho sobe) | `ejetar` (sopro que desce e um tom que cai) | 160 ms | −7 dBFS |

Os botões tocam em **qualquer tela do launcher** (um gancho só, em `som_da_tecla`). Apertar A para jogar toca `confirmar` na hora e `inserir` quando o cartucho chega ao fim, durante a animação.

**Fora do escopo agora:** o menu rápido dentro do jogo (é outro processo e o jogo pausado segura o áudio), o boot e o desligar, a música de fundo.

## Ajustes › Sons

`< Ligados >` ou `< Desligados >` (padrão: ligados). Está no estado do launcher (`insertLauncher.state`, linha `sons`). Ao ligar, toca `confirmar` como prévia. O volume e o mudo do sistema valem (o som sai pelo mesmo mixer do jogo).

## Como funciona no aparelho

- `src/insertLauncher/som.c`: carrega os WAVs (48 kHz, estéreo, 16 bits) depois do primeiro quadro e toca por uma **thread** com um mixer de 4 vozes; o laço da interface só empilha o pedido e nunca espera o dispositivo.
- O dispositivo é o `/dev/dsp` do `audioserver`, o mesmo caminho do motor. O `runtime.sh` sobe o `audioserver` em segundo plano e abre o launcher com o `libpadsp` no `LD_PRELOAD`; o launcher tira essa variável do próprio ambiente ao abrir, para os processos que ele inicia (Wi-Fi, curl) não herdarem a biblioteca.
- O dispositivo abre no primeiro som e fecha depois de 5 s sem som. Se não abrir (ou parar de consumir), o launcher fica mudo, tenta de novo no máximo a cada 2 s e grava um evento; a navegação segue igual.
- No PC (simulador) o mesmo mixer toca pelo áudio do SDL (callback, aberto no primeiro som); sem placa de som, fica mudo. Para testar sem alto-falante: `SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/tmp/saida.raw` grava o que tocaria (PCM 16 bits, estéreo, 48 kHz).

## Registro (docs/registro.md)

`som_aberto` (ms para abrir o dispositivo), `som_falhou` (`erro`, uma vez por falha), `som_arquivos` (WAVs que faltaram), `sons_trocados`.

## Ajustar os sons

`python3 tools/sons/gerar_sons.py` refaz os WAVs em `src/insertLauncher/res/sons/` (o build copia a pasta `res` para `.tmp_update/res`). Afinações, durações e níveis estão no topo de cada som na função `main` do script.

## A conferir no aparelho

1. Toca? (`som_aberto` no `uso.jsonl`; `som_falhou` com o `erro` se não.)
2. O volume e o mudo do sistema mandam nos sons? O volume padrão é confortável?
3. Atrasa a tecla ou o quadro? (`navegacao` e `tela_pronta` antes e depois.)
4. O `mover` cansa na rolagem segurada? (intervalo de 55 ms e 3 afinações; ajustar `INTERVALO_MOVER_MS` e os níveis.)
5. O Wi-Fi e o Conectar seguem normais (o `LD_PRELOAD` não pode vazar para eles)?
