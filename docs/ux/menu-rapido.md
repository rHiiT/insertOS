# Menu rápido (MENU + A)

> **Atualização de 2026-10-10 (build com o insertMotor, sem RetroArch):** o painel tem só **Brilho, Volume e Wi-Fi** (mais a bateria no topo). **Imagem do jogo** saiu: fica exclusiva dos Ajustes (Ajustes › Imagem do jogo), e com ela o aviso do ⓘ/X. **Ajustes do RetroArch** saiu: o RetroArch não existe mais. O que esta nota substitui continua escrito abaixo como histórico.

> Decidido em 2026-10-08. Como o botão "..." (Quick Access Menu) do Steam Deck: o que se muda no meio do jogo sem sair dele, num painel à direita, por cima da tela atual. Vale na biblioteca e no jogo.

![Menu rápido por cima de um jogo de GBA](../ui/telas/menu-rapido.png)

| Biblioteca (tema claro) | Jogo (tema escuro) |
|---|---|
| ![Menu rápido sobre a biblioteca](../ui/telas/menu-rapido-biblioteca.png) | ![Menu rápido sobre o jogo](../ui/telas/menu-rapido.png) |

## Fluxo

1. **MENU + A** abre o painel. Na biblioteca, em qualquer tela do launcher, menos Conectar celular (o Wi-Fi está no hotspot) e o mapa dos controles antes do jogo. No jogo, o jogo pausa (som e imagem param) e o painel aparece por cima da imagem dele.
2. **↑ / ↓** escolhe o item; **← / →** ajusta; **A** alterna (Desfoque/Pretas, Ligado/Desligado) ou abre (Ajustes do RetroArch).
3. Tudo vale na hora: não há "salvar" nem "cancelar", como nos Ajustes.
4. **B** ou **MENU + A** fecham. No jogo, a imagem volta exatamente como estava e o jogo continua. **POWER** no jogo também fecha o painel (o toque seguinte suspende).

É um combo do MENU: apertar o A antes dos 0,6 s não deixa a tela de atalhos abrir, e o A com a tela de atalhos aberta troca a tela pelo painel. Com o painel aberto, segurar o MENU não abre a tela de atalhos ([atalhos.md](atalhos.md)).

Filosofia "Desacelerar" (README): nada de salvar/carregar estado, acelerar ou turbo no painel. Ele só tem o que é do console (energia, tela, som, rede), não do jogo.

## Conteúdo

| Item | Biblioteca | Jogo | Valores |
|---|---|---|---|
| Bateria (topo, não é item) | sim | sim | porcentagem; "Carregando" na tomada; ícone de alerta abaixo de 10% |
| Brilho | sim | sim | 0 a 10, barra de 10 segmentos |
| Volume | sim | sim (VOL± também mexem na barra) | 0 a 20, barra de 20 segmentos |
| Imagem do jogo | sim | sim, com o ícone ⓘ e **X** explicando | Pixel perfect / Tela cheia (o mesmo estado dos Ajustes) |
| Wi-Fi | sim | sim | Ligado / Desligado ("Ligando..." enquanto o script trabalha); com rede, o nome dela ao lado |
| Ajustes do RetroArch | sim, último item, discreto (sem ícone, texto secundário) | — | A abre o RetroArch sem jogo |

### Desempenho: economia fixa

Não há perfis para escolher. O processador (SigmaStar SSD202D, dois Cortex-A7 de até 1,2 GHz) fica sempre em `ondemand` com teto de **800 MHz** (`scaling_max_freq`), o que sobra para GB, GBC, GBA e PICO-8 e poupa bateria. Antes o padrão ia até o máximo de fábrica e ficava em 1,0–1,1 GHz com o launcher aberto.

- **Quem aplica:** o `runtime.sh` chama `desempenho.sh aplicar` no boot, ao abrir um jogo e ao voltar à biblioteca (apps e emuladores mexem no governor). Os valores moram só em `static/build/.tmp_update/script/desempenho.sh`.
- **Nunca acima do máximo de fábrica** (`cpuinfo_max_freq`, 1,2 GHz): nada de overclock (o `cpuclock` do Onion mexe direto no PLL e passa disso).
- **Governor ausente:** se o kernel não tiver `ondemand`, fica o atual e só o teto muda.
- **PICO-8 (fake-08):** o `launch.sh` do Fake8 roda o `cpufreq.sh`, que põe o governor em `performance`; o teto de 800 MHz continua valendo.
- **Suspender:** o `system_powersave` do keymon troca o governor e volta ao anterior ao acordar; o teto não é tocado.

### Brilho e volume

As mesmas rotinas do keymon (`src/common/system/settings.h`, `display.h`, `volume.h`), nos mesmos limites (brilho 0 a 10, `MAX_BRIGHTNESS`; volume 0 a 20, `MAX_VOLUME`). O launcher as usa por `src/insertLauncher/sistema.c` (com `comum.c`, que compila os utilitários de `src/common` que elas pedem). O valor vale na hora e vai para o `system.json`; o `/tmp/settings_changed` avisa o keymon, que relê os ajustes. Mexer no volume tira o mudo, como o VOL+.

No jogo, o som fica mudo com o painel aberto (o jogo está pausado): a barra muda e o volume novo vale ao fechar. O brilho muda na hora.

### Bateria

Porcentagem do batmon (`/tmp/percBat`) e "Carregando" com a mesma consulta do keymon e do batmon (`battery_isCharging`: o `axp_test` no Mini Plus, o GPIO no Mini), relida a cada 5 s.

**Sem estimativa de tempo restante.** O console só sabe a porcentagem: o Mini Plus não informa corrente nem taxa de descarga, e a porcentagem anda em degraus. O batmon guarda o histórico num SQLite e o Battery Monitor do Onion estima pela inclinação da sessão atual, mas só depois de um bom tempo de sessão, e o consumo muda muito com o perfil, o brilho e o Wi-Fi. Um número inventado seria pior que nenhum. Fica para quando houver base (ex.: medir no aparelho quanto cada perfil gasta por hora).

### Imagem do jogo e Wi-Fi

Imagem: o mesmo estado dos Ajustes (`imagem` no estado do launcher; ver [imagem-do-jogo.md](imagem-do-jogo.md)). O RetroArch só lê a escala e o fundo ao abrir o jogo: no jogo, a troca vale ao reabrir o cartucho. O item mostra um ícone ⓘ no canto (com o botão **X** ao lado quando está em foco) e **X** abre um aviso por cima do painel: "O jogo lê a imagem só quando abre. A escolha vale na próxima vez que você abrir o jogo."; B, A ou X fecham só o aviso. Antes, o texto "Ao reabrir" ficava na mesma linha do rótulo "Imagem do jogo" e as duas coisas se sobrepunham no painel de 360 px.

Wi-Fi: o mesmo interruptor dos Ajustes › Wi-Fi (`insert_wifi.sh ligar|desligar`, sem esperar o script; ver [wifi.md](wifi.md)). Escolher rede continua nos Ajustes.

### Ajustes do RetroArch

Até agora, o MENU + A da biblioteca abria o RetroArch sem jogo (o menu de ajustes dele). Decisão: virou o último item do menu rápido, **só na biblioteca**, discreto (sem ícone, texto secundário). Nos Ajustes não cabia (7 itens e a ajuda já enchem a tela) e é coisa rara, de quem sabe o que procura; no jogo não aparece (o menu do RetroArch é justamente o que o insertOS esconde).

## Como o painel aparece no jogo

```
MENU + A no jogo
  keymon (menu_rapido_jogo.h)
    PAUSE ao RetroArch (rede), 50 ms, SIGSTOP, som mudo
    guarda todos os buffers do /dev/fb0
    fork + exec: insertLauncher --menu-rapido <res> <fonte> <estado> --fb /dev/fb0
      le a imagem do jogo do fb (buffer na tela, desvirado), escurece, desenha o painel
      escreve em todos os buffers do fb (virado, como a tela do Miyoo)
    repassa cada botao ao painel pela entrada padrao: "<codigo> <valor>\n"
    painel fecha (B, MENU + A, POWER) -> keymon espera ele sair (2 s, depois SIGKILL)
    devolve o fb, SIGCONT, UNPAUSE, relê brilho/volume do system.json
```

Decidido: fazer agora com o RetroArch e, no motor próprio, reaproveitar o desenho (`menu_rapido.c` não sabe de RetroArch; o motor só precisa pausar o laço e chamar o mesmo painel).

Por que este caminho:

- **Desenho direto no fb, sem iniciar o vídeo do SDL.** É o precedente do Onion para um segundo programa com o jogo na tela: o `infoPanel` (o SALVANDO aparece com o RetroArch vivo), o `bootScreen` e o GameSwitcher desenham numa superfície de software e escrevem nos buffers do `/dev/fb0` (`src/common/utils/sdl_direct_fb.h`, `_render_direct_to_fb`). Nada de `SDL_SetVideoMode`: não abre MI_GFX/MI_SYS num segundo processo e não mexe na geometria do fb (o `display_init` do Onion até zera o `yoffset`; o painel nem chama). O keymon já fazia o mesmo com a tela de atalhos (`atalhos_jogo.h`).
- **O controle fica no keymon.** Com o MENU apertado no jogo, o keymon já segura o `/dev/input/event0` (`EVIOCGRAB`). Se o painel lesse o controle sozinho, o keymon teria que soltar a trava: o RetroArch parado guardaria os eventos na fila dele e leria tudo de uma vez ao voltar, e o keymon perderia o soltar do MENU (o toque seguinte viraria combo, ou o soltar viraria o "salva e volta"). Repassando pela entrada padrão, o jogo não recebe nada e o keymon sabe o estado do MENU ao fim.
- **O painel é o launcher.** Um binário só, o mesmo desenho, tema e ícones da biblioteca; um modo novo em vez de um programa a mais no build.
- Alternativa descartada: o keymon desenhar o painel (como a imagem dos atalhos). Seria preciso levar fontes, ícones e o desenho do launcher para o keymon, e um painel que muda a cada botão não cabe numa imagem pronta.

Riscos (só o aparelho mostra):

1. **Entrada:** se um evento escapar entre o MENU + A e a trava, o jogo recebe o A (o MENU apertado já segurava a entrada antes, então o A do combo não chega ao jogo).
2. **Dois processos e o vídeo:** o painel não inicia o SDL, mas linka a libSDL do Miyoo; se o `SDL_FillRect`/`SDL_BlitSurface` em superfície de software pedirem o vídeo iniciado nessa versão, o painel cai (o keymon devolve o jogo, sem menu). O Onion faz o mesmo no `infoPanel`, então é pouco provável.
3. **Double buffering:** o painel escreve em todos os buffers e o keymon devolve todos, como na tela de atalhos. Se o RetroArch trocar o `yoffset` ao voltar, a imagem certa já está em todos.
4. **Tempo para abrir:** carregar o launcher, a fonte e os ícones leva um instante com o jogo pausado (o jogo para na hora; o painel aparece depois).
5. **Memória:** o painel ocupa alguns MB com o jogo carregado (128 MB no total; o RetroArch com GBA fica bem abaixo disso).
6. **keymon parado:** enquanto o painel está aberto, o keymon só repassa botões (sem checar bateria baixa ou hibernação), como na suspensão.
7. **Economia em GBA pesado:** 800 MHz pode engasgar algum jogo; sem perfil para trocar, o teto sobe se a medida no aparelho mostrar o problema.

## Diagnóstico do aparelho

`static/build/.tmp_update/script/diagnostico.sh` roda uma vez por boot, em segundo plano (`runtime.sh`, depois do `init_system`), e grava `.tmp_update/logs/diagnostico.txt`. Só lê: kernel (`uname -a`, `/proc/version`), firmware (o `miyoo_version` do `/etc/fw_printenv`, como o `util_netcheck.sh`, e a `libpadsp.so` que o `install.sh` exige), `/proc/cpuinfo`, núcleos online, cpufreq de cada núcleo (governors e frequências disponíveis, atuais, mínimo e máximo, `time_in_state`), o `cpuclock` (PLL), `/sys/power/state` e `mem_sleep`, `/sys/class/power_supply`, `axp_test`, `/proc/meminfo`, swap e zram, módulos. É a base para a Economia mirar um degrau exato e para a suspensão econômica.

## Testar no aparelho

1. **Biblioteca:** MENU + A abre o painel à direita, com a biblioteca escurecida atrás; ↑/↓ andam, B fecha, MENU + A fecha.
2. Segurar o MENU sozinho ainda abre a tela de atalhos (0,6 s); MENU segurado + A com a tela de atalhos aberta troca pelo painel; com o painel aberto, segurar o MENU não abre os atalhos.
3. **Brilho:** ←/→ muda a luz na hora, de 0 a 10; ao fechar e reabrir, o valor continua; MENU + ↑/↓ depois continua do valor novo.
4. **Volume:** ←/→ muda o som na hora (biblioteca não tem som: confira no jogo seguinte); VOL± depois continua do valor novo.
5. **Desempenho na biblioteca:** por telnet/ssh, `cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor scaling_max_freq` mostra `ondemand` e 800000 (ou o degrau abaixo), no boot, no jogo e de volta à biblioteca.
6. **Ajustes do RetroArch:** o último item abre o RetroArch sem jogo, como o antigo MENU + A; sair dele volta à biblioteca.
7. **Imagem e Wi-Fi na biblioteca:** trocam como nos Ajustes (abrir os Ajustes mostra o mesmo valor); Wi-Fi mostra "Ligando..." e depois "Ligado".
8. **No jogo (GB, GBC, GBA e PICO-8):** MENU + A pausa o jogo (som e imagem param) e o painel aparece sobre a imagem do jogo escurecida, sem tela preta antes. Anotar quanto tempo leva.
9. Com o painel aberto, apertar A, B, direcional, START e SELECT várias vezes: ao fechar, **nada disso pode ter chegado ao jogo** (personagem parado, sem menu do jogo aberto).
10. Fechar com B, com MENU + A e com POWER: o jogo volta exatamente como estava (sem lixo na tela, sem a imagem do painel piscando) e continua com som. Depois do POWER, um novo toque no POWER suspende.
11. Depois de fechar com MENU + A e soltar o MENU: o jogo **não** salva e volta à biblioteca. Um toque curto no MENU depois disso salva e volta, como sempre.
12. Soltar o MENU logo depois do A (o jeito comum) e usar o painel: tudo responde; ao fechar, o toque curto no MENU continua salvando e voltando.
13. **Volume no jogo:** com o painel aberto o som fica mudo; mudar o volume e fechar: o som volta no volume novo. VOL± com o painel aberto mexem na barra.
14. **Brilho no jogo** muda na hora, com o painel aberto.
16. Abrir o painel várias vezes seguidas (20x) no mesmo jogo: sem travar, sem vazamento (o `free` não pode cair a cada vez).
17. **Imagem no jogo:** trocar para Tela cheia, voltar à biblioteca, reabrir o cartucho: a imagem ocupa a altura toda (GB) ou a largura toda (GBA).
18. **Wi-Fi no jogo:** ligar pelo painel, fechar; o jogo continua normal; nos Ajustes o Wi-Fi está ligado.
19. **Bateria:** na tomada aparece "Carregando" e o ícone de raio; fora dela, só a porcentagem.
20. **PICO-8:** com Economia, conferir que o jogo roda (o `cpufreq.sh` do Fake8 põe `performance`, mas o teto de 800 MHz segue).
21. Nos ajustes do RetroArch sem jogo, MENU + A abre o painel normalmente.
22. **Diagnóstico:** depois do boot, `.tmp_update/logs/diagnostico.txt` existe com todas as seções; o boot não ficou mais lento.
23. Desligar (POWER segurado) e suspender com o jogo aberto continuam iguais (com o painel fechado).
