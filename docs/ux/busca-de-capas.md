# Busca de capas (SteamGridDB) pelo console

Tela de `src/insertLauncher/sgdb.c`, aberta por Opções (Y) › Buscar capa. Textos de erro, formatos de capa e segurança: [imagem-do-jogo.md](imagem-do-jogo.md). Teclado: [wifi.md](wifi.md).

> Revisão de UX de 2026-10: o aviso sem resultado passou a oferecer **digitar outro nome** antes de mandar para o celular, e o nome pré-preenchido no teclado vem **selecionado**.

## Princípios

- **A é sempre a ação principal** (pílula cheia, à esquerda), **B volta** (à direita), como no resto do launcher. X é atalho secundário (Digitar nome), no meio.
- Tentar outro nome é mais barato que pegar o celular: o aviso sem resultado diz isso primeiro e só depois sugere a imagem pelo celular.
- Quem digita quase sempre quer **trocar** o nome, não editar: o texto inicial vem selecionado.

## Estados e teclas

| Estado | Mostra | Teclas |
|---|---|---|
| Espera ("Buscando “termo”", "Buscando capas") | reticências andando, termo ou jogo entre aspas | B Cancelar: volta à tela de origem (fecha, lista ou, se a busca foi digitada, o **teclado** com o texto) |
| Lista ("Qual destes é “termo”?") | até 5 jogos com ano | ↑/↓ escolhe, A Ver capas, X Digitar nome, B Voltar (fecha) |
| Capas | cartucho, "< n de N >", jogo e autor | ←/→ troca, A Usar capa, X Digitar nome, B Outro jogo (lista) ou Voltar |
| Aviso sem resultado ("Nada encontrado…", "Nenhuma capa neste formato.") | 3 linhas: o que houve / "Tente digitar outro nome." / "Ou envie a imagem pelo celular." | **A Digitar o nome**, B Voltar (X também digita, por compatibilidade, sem aparecer na barra) |
| Outros avisos (erro de rede, chave) | o que houve e o que fazer | A ou B voltam |
| Teclado | campo com o nome, selecionado | A digita (1º caractere substitui tudo), B apaga tudo (com seleção) ou um caractere, Y espaço, L/R camadas, START Buscar; B com o campo vazio volta |

## Fluxo

```
Opções › Buscar capa
   └─ Espera (busca) ──┬─ 1 jogo, ou nome igual ──────────► Capas ──A──► aplica e fecha
                       ├─ vários ─► Lista ──A──► Espera ──► Capas   (B volta à Lista)
                       ├─ nada ───► Aviso ──A──► Teclado
                       └─ erro ───► Aviso (A/B fecham)
Capas sem formato ─► Aviso ──A──► Teclado
Lista / Capas ──X──► Teclado ──START──► Espera (busca) ─► (igual acima)
                         └─ B (vazio) ► tela de onde saiu (se a busca já foi refeita: fecha)
Espera de uma busca digitada ──B──► Teclado (com o texto digitado)
```

## Teclado com texto selecionado

Só a busca usa: `abrir_digitar` chama `teclado_selecionar_tudo()` depois de `teclado_abrir`. O Wi-Fi não chama, e nada muda nele. Selecionado, o texto é desenhado com fundo de `COR_ACAO` (sem cursor) e a barra diz "B Apagar tudo". Mover entre as teclas não desfaz a seleção; o primeiro caractere (A numa tecla, Y ou A em Espaço) substitui tudo; B ou Apagar limpam o campo de uma vez.

## Decisões de revisão

- **Mudou:** A Digitar o nome nos avisos; mensagem em 3 linhas (nome, "Tente digitar outro nome.", "Ou envie a imagem pelo celular."); rótulo do meio "Digitar nome" (só "Digitar" não dizia o quê); B na espera de busca digitada volta ao teclado (antes fechava tudo e perdia o que a pessoa digitou); falha ao iniciar a busca digitada também volta ao teclado.
- **Não mudou:** busca com 1 resultado ou nome igual já vai direto às capas; o texto de espera já mostra o termo digitado; erros de rede já dizem o que fazer ("Ligue o Wi-Fi em Ajustes", "Tente de novo daqui a pouco"); em "Nada encontrado" depois de digitar, B fecha a tela (a lista e as capas anteriores já foram descartadas pela nova busca).
