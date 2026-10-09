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

## O que falta

- **Tela de edição.** "Controles por sistema" (`controles_jogo.c`) só mostra o mapa do RA. Com o motor ligado, ela deixa de mostrar os apelidos. Editar e gravar o `.btn` ali é a próxima etapa.
- **Aparelho.** Testado em `make test` (src/insertMotor), sem aparelho: apelidos, `none`, MENU intocável, precedência entre os arquivos e o fallback para o `.rmp`.
