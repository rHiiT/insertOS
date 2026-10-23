# Jogar do início

> Pedido em 2026-10-10, no teste da alpha.7b: abrir o jogo **sem** carregar o ponto salvo. Primeiro foi uma opção dos Ajustes ("Ao abrir o jogo"); o usuário corrigiu: é **exclusiva das Opções do jogo**, não precisa estar em outras telas.

**Caso de uso:** quem não quer apenas apertar A e voltar de onde estava entra nas **Opções do jogo (Y)**, escolhe **Jogar do início** e o jogo dá boot como na primeira vez. A opção vale só para aquela abertura: na próxima, o A retoma como sempre.

## Fluxo

1. Na biblioteca, **Y** abre as Opções do jogo. **Jogar do início** é a primeira linha (a seleção continua começando em Capa, para o A não recomeçar um jogo sem querer).
2. **A** abre uma confirmação, sozinha na tela: "Jogar do início?" / "O jogo abre como na primeira vez." / "Os saves do jogo ficam." / **"Ao sair, o ponto salvo é trocado."** (em vermelho). **A Jogar**, **B Cancelar**.
3. Confirmada, o cartucho entra como no A da biblioteca e aparece o mapa dos controles; **A** abre o jogo, **B** desiste (e o marcador some, então o jogo seguinte retoma).

O save do próprio jogo (SRAM, `.srm`) nunca é ignorado: "do início" vale para o *estado* do emulador, não para o save in-game. Para jogar do zero de verdade, apague o save em Opções › Apagar jogo › Só o save.

## Como funciona

- O launcher cria `/tmp/insert_sem_retomar` quando o cartucho é inserido (`gerar_fundo_jogo`, ao lado de `/tmp/insert_cheia`) e o apaga a cada inserção seguinte.
- O `runtime.sh` (`force_retroarch_cfg`) lê o marcador e grava `savestate_auto_load = "false"` no patch do `retroarch.cfg`; sem o marcador, `"true"`.
- O `motor.sh` exporta `INSERT_SEM_ESTADO=1` com o marcador, e o insertMotor pula só o carregar do estado (branch do motor).
- **Ao sair, o ponto salvo é trocado** (o RetroArch grava o estado automático ao fechar, para o desligar e o MENU voltarem ao jogo). Não dá para evitar sem perder o "desliga e volta"; por isso a confirmação avisa.
- Depois de desligar o aparelho com um jogo aberto, o boot reabre o jogo e **retoma**: `/tmp` é limpo no boot, então o marcador não existe.

## Voltar à biblioteca (2026-10-10)

O painel "Salvando o jogo..." saiu com o RetroArch: o insertMotor grava o estado em 140 a 300 ms e fecha. A espera que restava (o launcher abrir, cerca de 1 s) é coberta por uma animação, o inverso da entrada do cartucho: a imagem do jogo fica na tela até o launcher abrir e o cartucho sobe de baixo para o lugar dele (600 ms), com o nome voltando no fim. O launcher sabe que veio de um jogo pelo `insert_fundo.raw`, que ele mesmo grava ao inserir o cartucho e apaga ao começar; sem esse arquivo (ligar o aparelho, voltar dos Ajustes), não anima.

## Resumo ao ligar: o cartucho gira até o jogo

> Decidido em 2026-10-22. Antes, o `runtime.sh` parava o cartucho do boot e o último quadro ficava congelado enquanto o motor abria o vídeo (~2,3 s, só no primeiro uso depois do boot) e lia a ROM: ~4,2 s até o primeiro quadro do jogo.

Agora o cartucho continua girando até o primeiro quadro do jogo, como já faz no boot até o primeiro quadro do launcher. O `runtime.sh` só o para antes de abrir um jogo no RetroArch ou um app. Com o insertMotor, o motor guarda a tela intacta (não apaga o framebuffer nem pinta o fundo) e, no primeiro quadro, para o `bootScreen`, pinta o fundo e apresenta o jogo. Se o motor cair antes, o `runtime.sh` o para ao voltar do comando.
