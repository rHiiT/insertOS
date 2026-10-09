# Ajustes › Armazenamento

> Decidido em 2026-10-09 (alpha.7): ver e apagar no console; adicionar e editar ficam na página do celular.

Lista todos os jogos da biblioteca (por sistema e nome) com o espaço que cada um ocupa no cartão: **ROM + saves e estados + capturas de tela**. Acima, o espaço livre e o total do cartão; embaixo, o detalhe do jogo selecionado ("Jogo 4,2 MB · Saves 32 KB · Capturas 3 (1,2 MB)").

| Tecla | Ação |
|---|---|
| ↑ / ↓ | Jogo anterior / próximo |
| L1 / R1 | Pula 8 jogos |
| B | Volta aos Ajustes |

- **Saves e estados:** os mesmos de `listar_saves` (`<Saves>/{saves,states}/<core>/<jogo>.*`).
- **Capturas:** `<Screenshots>/<arquivo do jogo sem extensão>_NNN.png` (`/mnt/SDCARD/Screenshots`, ou `INSERT_CAPTURAS` no simulador). A pasta é lida uma vez ao abrir a tela.
- **Custo:** cada linha só é medida quando aparece (medir todos varreria as pastas de saves uma vez por jogo) e o resultado fica guardado enquanto a tela está aberta.
- **Só mostra.** Apagar continua em Opções do jogo (Y › Apagar), com as três opções: só o jogo, só o save, jogo e save.

Código: `src/insertLauncher/armazenamento.c`.
