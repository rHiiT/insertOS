# Planejamento de UX — Launcher do insertOS

> Status: **ideação com decisões de produto fechadas** (2026-10-07). Itens marcados com **[SUPOSIÇÃO]** precisam ser validados com usuários.
>
> **2026-10-21:** o PICO-8 saiu do plano até a versão 1.0 (o código foi removido; o histórico do git guarda o que havia) e volta depois dela. O que este documento diz sobre o PICO-8 fica como registro do plano original.

Launcher próprio que substitui o `MainUI` do Miyoo Mini Plus. A biblioteca é um carrossel horizontal de cartuchos, inspirado no frontend Socket, para GB, GBC, GBA e PICO-8. Norte: **simples e amigável**, como a Apple faz: bons padrões e cada escolha clara (antes chamado de "zero-config").

---

## 1. Estratégia

**Objetivo do usuário:** ligar o console e estar jogando em segundos, com a sensação de escolher um cartucho da própria coleção.

**Objetivo do projeto:** ser o SO para portáteis Nintendo e PICO-8 no Miyoo Mini Plus que funciona bem sem nenhuma configuração.

### Triângulo de ouro

| Ponta | Positivo | Negativo | Resposta |
|---|---|---|---|
| **Desejável** | Mídia física é nostálgica e tátil; o Socket já provou o apelo | Animação pode virar atrito no uso repetido | Animação breve e pulável (ver §4) |
| **Viável** | Projeto pessoal e aberto; nicho claro (4 sistemas) | Escopo pequeno exclui quem quer SNES, PS1 etc. | Persona negativa explícita (§2) |
| **Construível** | Onion já resolve boot, RetroArch, salvar e retomar, nomes de jogo | Sem GPU 3D, 128 MB de RAM, SDL 1.2 | Falso 3D pré-renderizado + cache (§6) |

---

## 2. Escopo

### Proto-persona primária — "Quem joga no intervalo"

| Quem é | Comportamentos |
|---|---|
| Adulto, 25–40 anos, cresceu com Game Boy. Tem pouca paciência para configurar e gosta de objetos bem feitos. | Joga em sessões curtas (fila, transporte, antes de dormir). Copia ROMs para o SD uma vez e esquece. Volta sempre aos mesmos 3–5 jogos. |

**Objetivos finais**
1. Continuar o jogo de onde parou com o mínimo de botões.
2. Achar um jogo específico rápido, mesmo com 200+ ROMs.
3. Colocar jogos novos no console sem estudar pastas nem configurações.

**Objetivo de experiência:** sentir que está mexendo na própria coleção, não num gerenciador de arquivos.

### Persona secundária — "Quem explora o PICO-8"
Baixa muitos carts pequenos, experimenta vários na mesma sessão. Precisa trocar de jogo rápido, então a animação não pode atrasar. Pode ter comprado o PICO-8 oficial.

### Persona negativa
Quem quer muitos sistemas, shaders, overclock e controle fino de cada core. O Onion e o MinUI já atendem essa pessoa.

### Modelo mental
**Estante de cartuchos ao lado do console.** Cada sistema é uma "pilha"; escolher é puxar um cartucho e encaixar. Consequências:
- trocar de sistema = trocar de pilha (botões de ombro, como passar de prateleira);
- jogar = inserir (A);
- o jogo em andamento é o cartucho que "ficou no console".

### Cenário de caminho-chave
> Liga o console no ônibus. A tela abre direto na pilha de **GBA**, com **Pokémon Emerald** em destaque — o último jogo. Aperta **A**: o cartucho desce e encaixa em menos de meio segundo, e o jogo retoma exatamente onde estava. Na volta, quer testar um jogo novo de **GB**: aperta **L1** duas vezes, segura o direcional para a direita até as letras passarem rápido, chega em **Tetris** e aperta **A**.

### Cenários de validação ("e se…?")
- **E se o SD não tiver nenhuma ROM?** → tela de primeiro uso (§5, estado vazio global).
- **E se só houver jogos de GBA?** → só a pilha GBA aparece; os ombros não fazem nada.
- **E se a ROM tiver nome feio** (`pkmn_em_(U)[!].gba`)? → nome limpo via `libgamename`; se falhar, nome do arquivo sem extensão e tags.
- **E se jogar uma imagem `.png` qualquer em `/Roms`?** → ignorada; só `.p8.png` vira PICO-8.
- **E se copiar 300 ROMs de uma vez?** → biblioteca abre na hora com labels gerados; a arte entra aos poucos, sem travar.
- **E se a ROM estiver corrompida?** → erro no próprio cartucho (§5), volta à biblioteca.

### Análise de tarefas

| Tarefa | Importância | Persona |
|---|---|---|
| Continuar o último jogo | Primária | Ambas |
| Escolher e iniciar um jogo | Primária | Ambas |
| Trocar de sistema | Primária | Ambas |
| Navegar rápido numa lista longa | Secundária | Primária |
| Ajustar brilho e volume | Secundária | Ambas (o Plus tem botões físicos de volume) |
| Configurar Wi-Fi | Terciária | Secundária (Splore) |
| Desligar / suspender | Secundária | Ambas (botão físico) |
| Personalizar cartuchos | **Fora do MVP** | — |

### Requisitos

| Tipo | Requisito |
|---|---|
| **Dados** | Lista de jogos por sistema (nome limpo, caminho, sistema, tem arte?), último jogo por sistema, último sistema aberto, cache de cartuchos renderizados |
| **Funcionalidades** | Escanear `/Roms` e classificar por extensão (`.gb`, `.gbc`, `.gba`, `.p8`, `.p8.png`); renderizar cartucho com label (arte, label embutido do PICO-8 ou label gerado); navegar no carrossel; trocar de sistema pelos ombros; iniciar jogo gravando `/tmp/cmd_to_run.sh` e encerrando; escolher Fake-08 ou PICO-8 oficial pela presença de `pico8_dyn` |
| **Contexto / restrições** | 640×480, sem toque, sem GPU 3D, 128 MB de RAM, SDL 1.2; uso em sessões curtas, muitas vezes com uma mão só, sob luz variável |

### Histórias (priorizadas)

| # | História | Usuário | Negócio | Esforço | MVP |
|---|---|---|---|---|---|
| 1 | Para voltar a jogar rápido, eu, como quem joga no intervalo, quero que o console abra no último jogo em destaque. | G | G | P | ✅ |
| 2 | Para não ter que organizar nada, eu, como quem copia ROMs, quero jogar tudo numa pasta e o sistema separar sozinho. | G | G | M | ✅ |
| 3 | Para escolher como na minha coleção, eu, como quem joga, quero ver os jogos como cartuchos com a arte. | G | G | G | ✅ |
| 4 | Para trocar de console sem menus, eu, como quem joga, quero usar L1/R1 para passar de sistema. | G | M | P | ✅ |
| 5 | Para achar um jogo entre centenas, eu, como quem tem biblioteca grande, quero saltar por letra. | M | M | P | ✅ |
| 6 | Para sentir que inseri o cartucho, eu, como quem joga, quero uma animação curta de encaixe. | M | G | M | ✅ |
| 7 | Para jogar PICO-8 sem comprar nada, eu, como quem explora carts, quero que funcione de imediato. | G | M | P | ✅ |
| 8 | Para ter compatibilidade total, eu, como dono do PICO-8 oficial, quero que o SO use meus binários sozinho. | M | P | P | ✅ |
| 9 | Para usar o Splore, eu, como quem explora carts, quero configurar o Wi-Fi no launcher. | P | P | M | ❌ v2 |
| 10 | Para deixar o console com a minha cara, eu, como quem joga, quero mudar cor e acabamento dos cartuchos. | M | M | G | ❌ futuro |

---

## 3. Estrutura

**Postura:** transitória — a pessoa passa poucos segundos no launcher a caminho do jogo. Tudo deve ser óbvio sem aprendizado.

### Mapa de controles

| Botão | Biblioteca | Observação |
|---|---|---|
| ← / → | Cartucho anterior / próximo | Segurar acelera (repetição progressiva) |
| L1 / R1 | Sistema anterior / próximo | Ordem fixa: GB · GBC · GBA · PICO-8 |
| L2 / R2 | Salta para a letra anterior / próxima | Mostra a letra grande por ~0,5 s |
| A | Inserir (jogar) | |
| B | Durante a animação: cancela | Na biblioteca não faz nada (raiz) |
| X | Abre Ajustes | No Miyoo, botão de cima |
| Menu | Sem função sozinho | No jogo: salva e volta à biblioteca |
| Menu + A | Ajustes do RetroArch | |
| Menu + ↑ / ↓ / R1 | Brilho / screenshot (sistema) | Lista completa em [`atalhos.md`](atalhos.md) |
| ↑ / ↓ | Livre no MVP | Reservado (ex.: favoritos no futuro) |

### Fluxo de tarefas

```mermaid
flowchart LR
  Boot[Boot] --> Scan{ROMs no SD?}
  Scan -- não --> Vazio[Tela de primeiro uso]
  Vazio -- ROMs copiadas e reinício --> Boot
  Scan -- sim --> Lib[Biblioteca: último sistema, último jogo em destaque]
  Lib -- ←/→ L2/R2 (ordem alfabética) --> Lib
  Lib -- L1/R1 --> Lib
  Lib -- X --> Ajustes --> Lib
  Lib -- A --> Anim[Inserir ~300 ms]
  Anim -- B --> Lib
  Anim --> Grava[grava /tmp/cmd_to_run.sh e encerra]
  Grava --> Jogo[runtime.sh executa o jogo]
  Jogo -- sair do jogo --> Lib
  Jogo -- falha ao abrir --> Erro[Cartucho com erro] --> Lib
```

**Ponto crítico de desempenho:** o launcher **não fica residente** durante o jogo. Ele segue o contrato do `MainUI` (`static/build/.tmp_update/runtime.sh:221-239`): grava o comando, encerra e libera a memória (`freemma`). O jogo roda com o console inteiro para ele; o custo do launcher existe só enquanto ele está na tela.

---

## 4. Esqueleto

### Biblioteca (tela principal) — 640×480 · layout v2

Referência: frontend Socket. Visual final em `docs/ui/biblioteca-v2.png`.

```
┌────────────────────────────────────────────────┐
│ ▢12:45▢        ▢ L GBA R ▢          ▢▭ 76%▢   │  pílulas de contorno flutuando
│ · · · · · · · · · · · · · · · · · · · · · · · ·│  grade de pontos no fundo
│  ┌──┐        ╔══════════════╗          ┌──┐    │  vizinhos 2× desbotando
│  │░░│        ║   [label]    ║          │░░│    │  para a borda da tela
│  └──┘        ║   4×         ║          └──┘    │
│              ╚══════════════╝                  │
│            ▐ Ⓐ Advance Wars ▌                  │  pílula preenchida: a ação principal
│                                                │
│ ▢ Ⓧ Ajustes ▢                                  │
└────────────────────────────────────────────────┘
```

- **Um sistema por vez**, pela sigla (GB, GBC, GBA, PICO-8); L1/R1 trocam. Sistema sem jogos não entra na rotação.
- **Nome do jogo** numa linha só, em pílula com o A; nome longo ganha reticências. Sem contagem.
- **Canto cortado** em tudo; **A/B/X/Y em círculo**, **L/R em retângulo**.
- Relógio acorda o launcher na virada de cada minuto (`SDL_AddTimer`); a bateria vem de `/tmp/percBat`.

### Animação de inserção

- Duração-alvo: **250–350 ms** [SUPOSIÇÃO: validar a sensação no aparelho].
- Sequência: o cartucho sobe levemente (antecipação) → desce até sair da tela → flash breve → jogo.
- **B cancela** enquanto a animação roda; apertar A de novo pula para o fim.
- **Mesma animação para todos os sistemas.** No PICO-8, que não tem console físico, o destino do cartucho é uma moldura estilizada do PICO-8.

### Ajustes (X)

```
┌────────────────────────────────────────────────┐
│                    Ajustes                     │
├────────────────────────────────────────────────┤
│ ▌Tema                          < Escuro >     ▐│  item selecionado com fundo de destaque
│  Brilho        (próximo)                       │
│  Volume        (próximo)                       │
│  Wi-Fi         (v2)                            │
├────────────────────────────────────────────────┤
│ Ⓐ Alterar                           Ⓑ Voltar   │
└────────────────────────────────────────────────┘
```
Feito: **Tema** (escuro/claro, aplicado na hora e persistido). Brilho e volume dependem de integrar com as configurações do Miyoo que o keymon gerencia. Lista curta de propósito: cada item novo precisa justificar por que o padrão não basta.

### Estados

| Tela / elemento | Estado | Comportamento |
|---|---|---|
| Biblioteca | **Carregando** (primeiro scan) | Mostra a pilha assim que o primeiro sistema for lido; o resto completa em segundo plano |
| Biblioteca | **Vazio global** | Tela de primeiro uso: "Copie seus jogos para a pasta **Roms** do cartão SD e reinicie." + ilustração de cartucho vazio |
| Sistema | **Sem jogos** | Sistema não aparece nas abas |
| Cartucho | **Com arte** | Label com a arte |
| Cartucho | **Sem arte** | Label gerado: nome + cor derivada do título |
| Cartucho | **PICO-8** | Label embutido no próprio arquivo |
| Cartucho | **Arte carregando** | Label gerado até a arte ficar pronta, troca sem piscar |
| Cartucho | **Erro ao abrir** | Volta à biblioteca com o cartucho marcado e o aviso "Não foi possível abrir este jogo. O arquivo pode estar corrompido." |
| Animação | **Cancelada** | Cartucho volta ao lugar, foco mantido |
| Bateria | **Normal** | Ícone (cheia/média/baixa) + número na barra superior, lido de `/tmp/percBat` |
| Bateria | **Baixa (<10%)** | Ícone de alerta + número em `COR_PERIGO`; nada bloqueia o jogo |
| Bateria | **Sem informação** | Indicador não aparece |

---

## 5. Superfície (diretrizes iniciais)

- **O cartucho é o protagonista.** Fundo escuro e neutro, sem textura competindo com o label.
- **Uma cor de destaque por sistema** nas abas e no foco, derivada do hardware original.
- **Legível no sol:** texto grande (nome do jogo ≥ 24 px), contraste alto.
- **Falso 3D:** cartuchos renderizados em poucos ângulos fixos, com sombra e brilho "assados" na imagem. O resultado é visual de objeto físico sem cálculo 3D.
- Detalhes visuais ficam para a skill `ui` quando o esqueleto estiver aprovado.

---

## 6. Orçamento de desempenho [SUPOSIÇÃO: medir no aparelho]

| Métrica | Meta |
|---|---|
| Boot até biblioteca interativa | ≤ 3 s depois do logo do sistema |
| Navegação no carrossel | 60 fps, nunca abaixo de 30 |
| Troca de sistema | ≤ 200 ms |
| Resposta ao botão | ≤ 50 ms |
| RAM do launcher | ≤ 24 MB |
| Impacto no jogo | **Zero** — launcher encerrado durante o jogo |

**Técnicas:**
- **Cache de cartuchos:** cada cartucho (moldura + label + sombra) é composto **uma vez** e salvo em disco no tamanho exato da tela. Na navegação, só se copia a imagem pronta, sem compor nada.
- **Janela de memória:** ficam em RAM só o cartucho em foco, os vizinhos e os próximos 2 de cada lado.
- **Scan incremental:** o índice de jogos é salvo e, no boot, só se reescaneia o que mudou (data de modificação das pastas).
- **Blitter de hardware** (`MI_GFX`) para copiar e escalar imagens, como os apps do Onion já fazem.

---

## 7. Decisões tomadas (2026-10-07)

1. **Sistema inicial:** abre no último sistema usado, com o último jogo em destaque.
2. **Sistemas sem jogos:** somem das abas.
3. **Inserção no PICO-8:** mesma animação de todos os sistemas; o que muda é o destino — o cartucho entra numa moldura estilizada do PICO-8.
4. **Botão Menu na biblioteca:** sem função no MVP.
5. **Ordem da pilha:** alfabética.

## 8. Suposições a validar e teste rápido

- 250–350 ms de animação é "breve" e não irrita na 10ª vez.
- L1/R1 para sistema e L2/R2 para letra são descobertos sem explicação.
- Um cartucho em destaque com dois vizinhos basta para a pessoa entender que pode navegar.
- O nome limpo (`libgamename`) é reconhecido pelas pessoas.

**Teste:** 3 a 5 pessoas com o protótipo no aparelho, sem instrução. Tarefas: (1) jogar o último jogo; (2) achar *Tetris* de GB numa biblioteca de 150 ROMs; (3) jogar 3 jogos seguidos e comentar a animação. Medir tempo e hesitações e anotar o que falam.
