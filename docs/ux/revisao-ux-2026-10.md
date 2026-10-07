# Revisão de UX (2026-10-07)

Avaliação heurística (10 heurísticas de Nielsen) de todas as frentes: launcher no console, telas de Opções, Ajustes e Conectar, e a página do celular. Feita sobre capturas do simulador (temas escuro e claro) e o código. Gravidade de 0 a 4 (Nielsen): 4 catástrofe, 3 grave, 2 média, 1 cosmética.

Princípios do projeto que pesam na avaliação: zero-config, jogar como no console original, interface mínima.

## Console

| # | Gravidade | Heurística | Problema | Correção sugerida |
|---|---|---|---|---|
| C1 | 3 | Prevenção de erros | Fechar Conectar (B) no meio de um envio derruba o servidor e perde o arquivo, sem aviso. | O servidor publica `enviando=<nome>` no status; com envio em andamento, B pede confirmação ("Um envio está em andamento. Fechar mesmo?"). |
| C2 | 3 | Visibilidade do status | "Ligando o Wi-Fi..." pode durar até 20 s (rede de casa) e depois troca para o hotspot sem explicar; parece travado. | Mostrar a etapa e o tempo: "Procurando Casa... (até 20 s)" e, ao cair para o hotspot, "Casa não respondeu: criando a rede do console". |
| C3 | 2 | Consistência | Nos Ajustes a mudança vale na hora; nas Opções do jogo a capa só vale com A (Salvar), e B descarta. Mesmo gesto (← / →), comportamentos diferentes. | Opções aplicam na hora como os Ajustes (a prévia já mostra), B só volta. Remove o "Salvar". |
| C4 | 2 | Reconhecimento em vez de memória | Atalhos escondidos: L2/R2 (letra), MENU+A (RetroArch), MENU+↑/↓ (brilho), MENU+R1 (screenshot), POWER. Nada na interface ensina. | Item "Controles" nos Ajustes com a tabela de atalhos (docs/ux/atalhos.md) e uma dica única na primeira abertura. |
| C5 | 2 | Visibilidade do status | O carrossel não diz posição nem tamanho da biblioteca ("3 de 12"). Em pilhas grandes a pessoa se perde. | Contador discreto na pílula do sistema ou sob o nome ("GBA · 3/12"). |
| C6 | 2 | Correspondência com o mundo real | "Bordas do jogo" com ícone de grade (#) e valor "Desfoque" não explica o que muda. | Linha de ajuda sob o item selecionado ("Preenche as laterais do jogo com as cores da capa"). O mesmo para Tema e Conectar. |
| C7 | 2 | Acessibilidade | No tema claro, a faixa do item selecionado (zinc-100 sobre branco) quase some (Opções e Ajustes). | Seleção com contorno de 2 px ou zinc-200; conferir contraste ≥ 3:1 do indicador de foco (WCAG 1.4.11). |
| C8 | 1 | Visibilidade do status | Com o celular conectado, a tela só mostra o último evento; não dá para saber quanto mudou. | "3 jogos recebidos · 2 capas" acumulado. |
| C9 | 1 | Ajuda | Ajustes sem "Sobre": versão, espaço livre no cartão. Espaço livre importa antes de enviar jogos. | Item "Sobre" com versão e espaço livre. |
| C10 | 1 | Estética | Nome cortado nas Opções ("Castlevania - Aria o…") enquanto há espaço à direita. | Nome em até 2 linhas nas Opções. |

## Página do celular

| # | Gravidade | Heurística | Problema | Correção sugerida |
|---|---|---|---|---|
| W1 | 3 | Visibilidade do status | Jogos e capas enviados só aparecem no console ao fechar a tela Conectar; a página não diz isso. | Aviso fixo após mudanças: "As mudanças aparecem no console ao fechar Conectar celular." |
| W2 | 3 | Recuperação de erros | Quando o console fecha a tela, a página volta ao PIN sem explicar. | Mensagem: "A conexão com o console terminou. Abra Conectar celular de novo e escaneie o código." |
| W3 | 2 | Flexibilidade e eficiência | Sem busca: com centenas de jogos, achar um é rolar a lista. | Campo de busca no topo da aba Jogos, filtrando por nome em todos os sistemas. |
| W4 | 2 | Controle do usuário | Capas automáticas começam sozinhas ao salvar a chave e não têm como parar. | Botão "Parar" durante o progresso; manter o início automático (pedido do usuário). |
| W5 | 2 | Visibilidade do status | Erros aparecem num aviso que some em 3 s; dá para perder o motivo de uma recusa. | Erros ficam até serem tocados; sucessos seguem sumindo. |
| W6 | 2 | Prevenção de erros | Envio sem total nem cancelamento; um GBA de 32 MB leva tempo sem estimativa. | Total ("2 de 5 · 18 MB") e "Cancelar" (aborta o XHR; o servidor já descarta o `.parcial`). |
| W7 | 1 | Correspondência com o mundo real | "Repor save" é pouco claro. | "Enviar save" com a explicação já existente. |
| W8 | 1 | Prevenção de erros | Senha do Wi-Fi sem "mostrar"; erro de digitação só aparece no console, na próxima abertura. | Botão mostrar/ocultar senha. |
| W9 | 1 | Estética | O painel do jogo abre embutido na lista e fica longo; fechar é tocar no nome de novo. | Botão "Fechar" no fim do painel. |

## Já está bom

- Confirmação de apagar isolada, padrão seguro ("Saves também: Não"), ação em cor de perigo e "não dá para desfazer".
- Bateria baixa com ícone e número em cor de perigo (não só cor).
- Ações sempre visíveis nos cantos com o botão do console desenhado.
- Biblioteca vazia explica o que fazer e oferece Conectar.
- QR codes com instruções numeradas e alternativa em texto (rede, senha, endereço, PIN).
- Página: alvos de toque de 44 px, temas pelo sistema do celular, saves protegidos por tamanho e com cópia anterior.

## Ordem sugerida

1. Gravidade 3: C1, C2, W1, W2.
2. Gravidade 2: C3, C7, W3, W4, W5, C4, C5, C6, W6.
3. Gravidade 1 quando houver espaço.
