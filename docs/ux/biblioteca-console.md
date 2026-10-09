# Biblioteca no console: nome, horas, nota e ocultar

> 2026-10-08. A parte do console do que a página do celular faz em [Biblioteca e saves](conectar-celular.md#biblioteca-e-saves). Onde cada coisa fica no cartão está lá.

O console só lê o que o celular escreve (nome, nota, oculto) e o que o playActivity grava (horas). Escrever nome ou nota com o direcional seria lento; quem escreve é o celular. O console só oculta, porque é um gesto de um botão.

## Nome de exibição

- O carrossel, o cartucho gerado, a pílula do nome, as Opções e a confirmação de apagar usam o nome escolhido no celular ("Link's Awakening" no lugar de "Legend of Zelda, The - Link's Awakening"). A ordem alfabética e o salto por letra (L2/R2) seguem o nome escolhido; a busca de capas usa ele também.
- A cor do label gerado vem do nome: trocar o nome troca a cor (a prévia da página faz igual).
- O arquivo não muda, então saves e capas continuam.

## Opções do jogo (Y)

Lista: **Capa**, **Buscar capa**, **Nota** (só se o jogo tem nota), **Ocultar jogo**, **Apagar jogo**. Embaixo da lista, discretas, em cor secundária, as horas jogadas: uma linha "12 h · jogado há 3 dias" se couber, senão duas, "12 h de jogo" e "Jogado há 3 dias". Nada se o jogo nunca foi jogado. Mesma regra de texto da página (`atividade.c`); "há N dias" pelo relógio do console.

### Nota

- **Nota ›** (A) abre a nota sozinha na tela: título "Nota", o nome do jogo em cor secundária e o texto quebrado em linhas (nas palavras; palavra maior que a linha quebra no meio), 11 linhas por tela.
- ↑/↓ rolam uma linha; L1/R1 (ou ←/→) uma tela. Com texto maior que a tela aparece uma barra de rolagem fina à direita e a pílula "↑↓ Rolar". B (ou A) volta às Opções.
- Só leitura: escrever e apagar, pelo celular. PDF e fotos do manual ficam no celular por enquanto.

### Ocultar jogo

- A pede confirmação, sozinha na tela como a de apagar: "Ocultar este jogo?", o nome, "Ele sai da biblioteca, mas fica no cartão com os saves." e "Mostre de novo pelo celular.", com **A Ocultar** e **B Cancelar**.
- Oculto, o jogo sai do carrossel e o próximo assume o lugar (como ao apagar). Saves, capa, nota e nome ficam.
- Sistema com todos os jogos ocultos: some do L1/R1. Todos os jogos ocultos: "Todos os jogos estão ocultos. Mostre de novo pelo celular, no painel de cada jogo.", com **A Conectar celular**.
- Mostrar de novo é só pelo celular. Decisão: um item "Jogos ocultos" nos Ajustes resolveria no console, mas ocultar é raro e a página já lista os ocultos com o botão ao lado.

### Apagar

A confirmação pergunta **Apagar o quê?**, com ← / → entre três escolhas (a linha de baixo explica cada uma): **Só o jogo** (padrão: a ROM sai e os saves ficam no cartão), **Só o save** (saves, estados e histórico de versões saem; o jogo continua na biblioteca) e **Jogo e save** (tudo, mais a nota e o manual). A tela é a mesma para as três e sempre diz que não dá para desfazer.

## Versões do save

Antes e depois de cada jogo o `runtime.sh` chama `insertLauncher --historico <rom>` (sem SDL, sai em seguida), que guarda o `.srm` se ele mudou. A lista e o restaurar ficam no celular.

## Verificado

- PC, ASan/UBSan, roteiros com `INSERT_ROTEIRO`/`INSERT_CAPTURA` (`INSERT_RELOGIO=12:34 INSERT_BATERIA=76 INSERT_ESCALA=1`, `INSERT_AGORA` fixa o "há N dias") nos dois temas: carrossel com nome escolhido, Opções com horas e Nota, Opções sem nota nem horas, nota no topo e rolada, confirmação de ocultar, ocultar de verdade (próximo jogo no lugar, arquivo `ocultos` gravado), todos ocultos, confirmação de apagar. Build ARM sem avisos.
- Não verificado no aparelho: leitura do banco pela `libsqlite3` do cartão e o tempo dela ao abrir as Opções.
