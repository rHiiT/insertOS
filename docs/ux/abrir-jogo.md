# Ao abrir o jogo: retomar ou do início

> Pedido em 2026-10-10, no teste da alpha.7b: abrir o jogo **sem** carregar o ponto salvo, como opção em Ajustes.

**Ajustes › Ao abrir o jogo** troca entre dois valores (A, ← ou →, vale na hora):

| Valor | O que faz |
|---|---|
| **Retomar** (padrão) | O jogo volta de onde parou: o RetroArch carrega o ponto salvo automático (`savestate_auto_load`). É o comportamento de um console que dorme. |
| **Do início** | O jogo abre sem carregar o ponto salvo. A ajuda avisa: "Do início; ao sair, troca o ponto salvo." |

O save do próprio jogo (a SRAM, `.srm`) nunca é ignorado: "Do início" vale para o *estado* do emulador, não para o save in-game. Quem quer jogar do zero de verdade apaga o save em Opções (Y) › Apagar jogo › Só o save.

## Como funciona

- O launcher guarda a escolha no estado (`retomar\tsim|nao`) e, ao inserir o cartucho, cria (ou apaga) `/tmp/insert_sem_retomar`, ao lado de `/tmp/insert_cheia` (Imagem do jogo).
- O `runtime.sh` (`force_retroarch_cfg`) lê o marcador e grava `savestate_auto_load = "false"` no patch do `retroarch.cfg`; sem o marcador, `"true"`.
- **Ao sair, o ponto salvo é trocado** (o RetroArch grava o estado automático ao fechar, para o desligar e o MENU voltarem ao jogo). Não dá para evitar sem perder o "desliga e volta": por isso o aviso na ajuda.
- Depois de desligar o aparelho com um jogo aberto, o boot reabre o jogo e **retoma**: `/tmp` é limpo no boot, então o marcador não existe e o ponto salvo é carregado.
- O insertMotor ainda não lê o marcador (pendente: `motor.sh` exportar `INSERT_SEM_ESTADO` e o motor pular só o carregar do estado).

## Lista de Ajustes

Com 10 itens a lista não cabe mais na tela: ela **rola** (o item selecionado e a ajuda dele sempre ficam visíveis) e mostra uma seta pequena em cima ou embaixo quando há itens escondidos. Ícone novo: `history` do Lucide (`tools/gerar_icones.py`).
