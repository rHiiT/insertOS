# Ajustes › Armazenamento

> Decidido em 2026-10-09 (alpha.7): ver e apagar no console; adicionar e editar ficam na página do celular. O apagar saiu da lista só de leitura em 2026-10-10, depois do teste da alpha.7b ("só está servindo para exibição").

Lista todos os jogos da biblioteca (por sistema e nome) com o espaço que cada um ocupa no cartão: **ROM + saves e estados + capturas de tela**. Acima, o espaço livre e o total do cartão; embaixo, o detalhe do jogo selecionado ("Jogo 4,2 MB · Saves 32 KB · Capturas 3 (1,2 MB)").

| Tecla | Ação |
|---|---|
| ↑ / ↓ | Jogo anterior / próximo |
| L1 / R1 | Pula 8 jogos |
| **A** | **Apagar** o jogo selecionado (confirmação abaixo) |
| B | Volta aos Ajustes |

- **Saves e estados:** os mesmos de `listar_saves` (`<Saves>/{saves,states}/<core>/<jogo>.*`).
- **Capturas:** `<Screenshots>/<arquivo do jogo sem extensão>_NNN.png` (`/mnt/SDCARD/Screenshots`, ou `INSERT_CAPTURAS` no simulador). A pasta é lida uma vez ao abrir a tela.
- **Custo:** cada linha só é medida quando aparece (medir todos varreria as pastas de saves uma vez por jogo) e o resultado fica guardado enquanto a tela está aberta.
- **Apagar.** A abre a mesma confirmação das Opções do jogo (Y › Apagar), sozinha na tela, com ←/→ escolhendo o quê: **Só o jogo** (os saves ficam), **Só o save** (o jogo continua), **Só as capturas** (as fotos `<jogo>_NNN.png`; o jogo e os saves ficam) e **Jogo e save** (leva também a nota e o manual). A confirma; B cancela; "Não dá para desfazer." A lista e as medidas se refazem na hora, com a seleção no mesmo jogo (ou no próximo, se ele foi apagado). As Opções do jogo ganharam a mesma quarta escolha.

Código: `src/insertLauncher/armazenamento.c`.
