# Controles no insertMotor (remapeamento por sistema)

Só vale para os cores que abrem no insertMotor (`config/motor_cores.conf`, ver "Marco 6" em `levantamento.md`). No RetroArch o remapeamento segue sendo o `.rmp`, 1:1: cada botão do core lê de uma só fonte, então não existem apelidos.

## O que o motor faz que o RA não faz

`entrada.c` guarda `remap[botão do Miyoo] → botão do core` e junta os botões com OU. Dois botões do Miyoo podem levar ao mesmo botão do core (apelidos), e soltar um deles não solta o outro enquanto o segundo estiver apertado. Isso resolve o item 10 do backlog sem reinjetar eventos pelo `keymon`.

## Arquivos

Em `<Saves>/CurrentProfile/config/remaps/<core>/`, onde `<core>` é o `library_name` (`Gambatte`, `gpSP`, `mGBA`, `fake-08`), na ordem:

1. `<jogo>.btn` (um jogo só);
2. `<core>.btn` (o sistema);
3. só se nenhum `.btn` existir: `<jogo>.rmp` e depois `<core>.rmp`, o formato do RA, como antes.

O primeiro arquivo que existe vale sozinho; ele não se soma aos outros. Por isso o `.btn` do sistema precisa dizer tudo o que o `.rmp` dizia (ex.: Gambatte desliga L/R).

Formato, uma linha por botão do Miyoo:

```
# comentario
y = b          # o Y aperta o B do core
l = none       # o L não faz nada
```

Nomes (os do libretro): `b y select start up down left right a x l r l2 r2 l3 r3`. Nome desconhecido ou linha malformada é ignorada com um aviso no log. O que não aparece no arquivo fica como é (cada botão é ele mesmo). **MENU não tem nome aqui e nunca é remapeado**: os atalhos do `keymon` não dependem de nenhum arquivo.

## Padrões entregues

| Sistema (arquivo) | Apelidos | Desligados |
|---|---|---|
| GB e GBC (`Gambatte.btn`) | Y→B, X→A | L, R, L2, R2 |
| GBA (`gpSP.btn`, `mGBA.btn`) | Y→B, X→A, L2→L, R2→R | — |
| PICO-8 (fake-08) | sem arquivo | — |

O padrão do PICO-8 está em revisão (o fake-08 lê B como O, A como X e START como pausa): por enquanto fica sem `.btn`.

## Tela de edição (Ajustes › Controles)

Cada página de sistema de Ajustes › Controles (GB, GBC, GBA, PICO-8) passou a ser editável (`src/insertLauncher/remapear.c`):

- **↑ / ↓** escolhe o botão do Miyoo (A, B, X, Y, L1, R1, L2, R2); **← / →** muda o botão do console que ele aperta, só entre os que o sistema tem (GB e GBC: A, B; GBA: A, B, L, R; PICO-8: X e O, que são o A e o B do core) ou **Nenhum**. **L1 / R1** trocam de sistema; **X** volta ao padrão; **B** volta. Cada mudança grava na hora o `<Saves>/CurrentProfile/config/remaps/<core>/<core>.btn`, com as oito linhas explícitas.
- À direita, "Não mudam": direcional, START, SELECT (menos no PICO-8) e MENU.
- **Aviso:** se o core do sistema não está em `config/motor_cores.conf`, a página diz "O mapa ainda não vale neste sistema." (o sistema abre no RetroArch, e o mapa só vale no insertMotor; a tela não cita o RetroArch) O arquivo é gravado do mesmo jeito, para valer quando o motor for ligado.
- **Tela antes do jogo:** com o motor ligado para o sistema, o mapa que aparece ao inserir o cartucho vem do `.btn` (por exemplo "(A) (X) → A"); senão continua o mapa fixo do RetroArch.
- O padrão do PICO-8 ainda está em revisão: hoje cada botão é ele mesmo.

## O que falta

- **Aparelho.** Testado só no simulador (a lista, o `.btn` gravado e a tela antes do jogo, com o motor ligado e desligado).
- **mGBA.** Quem abre o GBA no mGBA (`mGBA.btn`) não é editado por esta tela, que escreve o `gpSP.btn`.
