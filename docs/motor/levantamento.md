# Motor próprio: levantamento

> Escrito em 2026-10-08, antes do marco 1. O RetroArch (RA) continua em produção; o **insertMotor** é construído em paralelo e só entra no lugar dele, sistema por sistema, depois de medido no aparelho (marcos 5 e 6).
>
> **2026-10-21:** o PICO-8 (fake-08) saiu até a versão 1.0 e volta depois dela. O build não leva mais o core `fake08` nem o põe em `motor_cores.conf`; o que este levantamento mediu e decidiu sobre ele fica como registro.

O insertMotor é um frontend libretro pequeno, só para o insertOS: carrega os mesmos cores que o RA usa hoje (gpSP no GBA, Gambatte no GB/GBC, fake-08 no PICO-8) pela API do `libretro.h` (MIT) e não acompanha as atualizações do RA. Como o insertOS é GPL-3.0, como o RA e o Onion, podemos copiar do RA as peças difíceis, sempre com comentário de origem.

Referências usadas neste levantamento:

- RA do submódulo: `third-party/RetroArch-patch` no commit `f9e959f` ("Update to v1.22.2"), que aponta `submodules/RetroArch` para `libretro/RetroArch@69a4f0ea1e8aaf442ae4858f2e7f2b31a1776576` (`PACKAGE_VERSION "1.22.2"`, `version.all`). Os patches do Onion (`patches/*.patch`) mexem em mensagens, comandos de rede e no `float_to_s16.c`; **nenhum muda o formato de saves ou estados** (o `00003` só esconde a mensagem do autoload em `tasks/task_save.c`).
- Drivers do Miyoo do Onion: `third-party/RetroArch-patch/src/` (copiados por cima do RA no build, `Makefile` alvo `assemble`).
- Configuração do insertOS: `static/configs/RetroArch/.retroarch/retroarch.cfg`, `static/configs/Saves/CurrentProfile/config/`, `static/build/.tmp_update/runtime.sh`, `src/insertLauncher/biblioteca.c`.
- Cores do aparelho: binários ARM prontos em `static/build/RetroArch/.retroarch/cores/` (`gpsp_libretro.so`, `gambatte_libretro.so` v0.5.0 `04e73b8`, `fake08_libretro.so` 0.0.2.20). O motor deve carregar **esses mesmos arquivos**: o formato do `.srm` e do estado é o do core, e só fica idêntico ao do RA se o core for o mesmo.

## (a) O que um frontend libretro mínimo precisa

Ordem de chamada (a mesma do RA, `runloop.c`):

1. `dlopen` do core e `dlsym` das funções `retro_*` (o RA faz em `runloop.c`, `libretro_get_system_info` linha 3598 e `runloop_init_libretro_symbols` linha 3681).
2. `retro_get_system_info` (pode ser antes do `retro_init`): `library_name` define a pasta dos saves, estados e opções; `need_fullpath` diz se o core quer só o caminho ou a ROM na memória.
3. `retro_set_environment` **antes** do `retro_init`: os cores registram as opções aqui (o gpSP chama `libretro_set_core_options` dentro do `retro_set_environment`, `libretro/libretro.c:823`).
4. `retro_set_video_refresh`, `retro_set_audio_sample`, `retro_set_audio_sample_batch`, `retro_set_input_poll`, `retro_set_input_state`; `retro_init`.
5. `retro_load_game` (com `path` sempre, e `data`/`size` se `need_fullpath` for falso); `retro_get_system_av_info` (geometria, `timing.fps`, `timing.sample_rate`); `retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD)` (o `.rmp` do insertOS tem `input_libretro_device_p1 = "1"`).
6. Laço: `retro_run` uma vez por quadro. Dentro dele o core chama `input_poll`, `input_state`, `video_refresh` (uma vez) e `audio_sample_batch` (várias).
7. Saída: grava SRAM e estado, `retro_unload_game`, `retro_deinit`.

### Environment

O que os três cores pedem (contado em `gambatte-libretro/libgambatte/libretro/libretro.cpp`, `gpsp/libretro/libretro.c` e `fake-08/platform/libretro/libretro.cpp`):

| Comando | Para quê | No marco 1 |
|---|---|---|
| `GET_LOG_INTERFACE` | log do core | stderr |
| `SET_PIXEL_FORMAT` | RGB565 (os três), XRGB8888, 0RGB1555 (padrão) | os três aceitos |
| `GET_SYSTEM_DIRECTORY` | BIOS: o gpSP procura `<dir>/gba_bios.bin` e, sem ela, usa a BIOS aberta embutida (`gpsp_bios = "auto"`, `libretro.c:1240`) | `INSERT_BIOS`, padrão `/mnt/SDCARD/BIOS` (`system_directory` do `retroarch.cfg`) |
| `GET_SAVE_DIRECTORY` | o RA responde a pasta **já separada por core** (`runloop.c:1978` lê `savefile_dir`, que `runloop_path_set_redirect` troca por `saves/<core>`, `runloop.c:8403`) | igual |
| `GET_CORE_OPTIONS_VERSION`, `SET_CORE_OPTIONS(_INTL)`, `SET_CORE_OPTIONS_V2(_INTL)`, `SET_VARIABLES`, `GET_VARIABLE`, `SET_VARIABLE`, `GET_VARIABLE_UPDATE`, `SET_CORE_OPTIONS_DISPLAY` | opções do core | versão 2; padrão de cada opção + valores do `.opt` (abaixo) |
| `SET_SYSTEM_AV_INFO`, `SET_GEOMETRY` | troca de resolução/ritmo | aceitos |
| `GET_INPUT_BITMASKS`, `GET_CAN_DUPE`, `GET_LANGUAGE`, `GET_INPUT_DEVICE_CAPABILITIES` | entrada e quadros repetidos | aceitos (idioma inglês, para os valores das opções serem os do `.opt`) |
| `SET_AUDIO_BUFFER_STATUS_CALLBACK` | frameskip do gpSP por ocupação do buffer | recusado: com `gpsp_frameskip = "disabled"` o gpSP não usa (decidido no marco 2) |
| `GET_RUMBLE_INTERFACE`, `GET_VFS_INTERFACE`, `GET_PERF_INTERFACE`, `SET_FRAME_TIME_CALLBACK`, `SET_FASTFORWARDING_OVERRIDE` | extras | recusados; os cores seguem sem eles |

**Opções de core como o RA.** Com `game_specific_options = "true"` e `global_core_options = "false"` (`retroarch.cfg`, linhas 132 e 135), o RA procura `<config>/<core>/<jogo>.opt`, depois `<config>/<core>/<core>.opt` (`runloop.c`, `validate_per_core_options` linha 1083 e `runloop_init_core_options_path` linha 1147), com `<config>` = `rgui_config_directory = /mnt/SDCARD/Saves/CurrentProfile/config`. Formato: `chave = "valor"`. Um valor só vale se estiver entre os aceitos pelo core; senão fica o padrão.

**SRAM.** `retro_get_memory_data/size(RETRO_MEMORY_SAVE_RAM)` e, para o Gambatte, também `RETRO_MEMORY_RTC` (relógio dos cartuchos MBC3). O gpSP sempre informa 128 KiB (`libretro.c`, `retro_get_memory_size`), seja qual for o tipo de save do cartucho.

**Estados.** `retro_serialize_size`, `retro_serialize`, `retro_unserialize`. O tamanho pode mudar depois do primeiro quadro em alguns cores (o RA chama `retro_serialize_size` na hora de salvar); o Gambatte guarda o tamanho em cache até o próximo `load_game`/`reset` (`libretro.cpp:1885`).

## (b) Peças difíceis: onde estão e quanto custa extrair

Linhas contadas no commit do submódulo. "Esforço" é para um frontend do tamanho do insertMotor.

| Peça | Onde | Tamanho | Depende de | Extrair isolada? | Esforço |
|---|---|---|---|---|---|
| Controle dinâmico de taxa (DRC) | `audio/audio_driver.c`, `audio_driver_flush` (linha 448, bloco "Readjust the audio input rate" ~linha 510) | ~15 linhas de lógica dentro de 140 | `audio_driver_state_t`, driver (`write_avail`, `buffer_size`), configuração | **Sim**: a fórmula é autocontida | Baixo |
| Ajuste da taxa ao monitor | `retroarch.c`, `audio_driver_monitor_adjust_system_rates` (1308) e `driver_adjust_system_rates` (1374) | ~30 + 65 | configuração do vídeo | Sim (fórmula) | Baixo |
| Entrada de áudio do core | `audio/audio_driver.c`, `audio_driver_sample` (857) e `audio_driver_sample_batch` (900), `audio_driver_init_internal` (644) | ~95 + 210 | gravação, rewind, mixer, DSP | Sim, sem os extras (~60 linhas) | Baixo |
| Resampler | `libretro-common/audio/resampler/drivers/nearest_resampler.c` (84, **MIT**), `sinc_resampler.c` (1019, MIT), `audio_resampler.c` (189, MIT) | 84 a 1200 | só `libretro-common` | **Sim** | Baixo (nearest) a médio (sinc com NEON) |
| Conversão s16/float | `libretro-common/audio/conversion/s16_to_float.c` (205), `float_to_s16.c` (180), variantes `_neon` (MIT; o patch `00001` do Onion mexe no `float_to_s16.c`) | ~400 | nada | Sim, ou evitar: o `nearest` pode trabalhar direto em s16 | Baixo |
| Driver de áudio do Miyoo (OSS) | `src/audio/drivers/oss_miyoomini.c` (242), o usado hoje (`audio_driver = "oss"`, com `libpadsp.so` no `LD_PRELOAD` quando o comando vem do `runtime.sh`) | 242 | `audio_driver.h`, `RARCH_LOG`, `mi_ao.h` | **Sim**: troca o log e a struct do driver | Baixo |
| Driver de áudio MI_AO direto | `src/audio/drivers/audioio_miyoomini.c` (250) | 250 | `audio_driver.h`, `mi_ao.h`, `libmi_ao` | Sim | Baixo |
| Driver de vídeo MI_GFX | `src/gfx/drivers/miyoomini/gfx.c` (1044): `GFX_Init`, `GFX_CreateRGBSurface` (329), `GFX_FlipExec` (191), thread de flip (`GFX_FlipThread`, 71), overlay (`GFX_SetupOverlaySurface`, 1010) | 1044 | só SDL 1.2, `mi_sys`, `mi_gfx`, pthread | **Sim**, já é isolado | Baixo para copiar; médio para entender as cercas (`flipFence`) |
| Escaladores NEON | `src/gfx/drivers/miyoomini/scaler_neon.c` (1831) + `.h` (72) | 1900 | nada além de `stdint` | **Sim** | Baixo |
| Driver SDL do RA no Miyoo | `src/gfx/drivers/miyoomini/sdl_miyoomini_gfx.c` (1231): `sdl_miyoomini_set_output` (688, escolha da escala), `sdl_miyoomini_gfx_frame` (883), overlay (1141) | 1231 | menu, OSD, configuração, `runloop` | Não; só como referência da lógica | — |
| Joypad | `src/input/drivers_joypad/sdl_miyoomini_joypad.c` (414), `sdl_miyoomini_joypad_poll` (252) | 414 | estruturas de entrada do RA | Não precisa: o mapa (teclas SDL do Miyoo → RetroPad) cabe em 30 linhas | Trivial (feito no marco 1) |
| SRAM | `save.c`, `content_load_ram_file` (344), `content_save_ram_file` (449), `path_init_savefile_rtc` (529) | ~120 | `rzipstream`, `filestream` | Sim (a lógica é "grava o buffer inteiro") | Baixo |
| Estado com cabeçalho RASTATE | `tasks/task_save.c`, `content_write_serialized_state` (390), `content_load_rastate1` (829), `content_deserialize_state` (934), `content_auto_save_state` (1330) | ~250 | tarefas, undo, cheevos, replay | Sim, sem tarefas/undo (~80 linhas) | Baixo |
| Compressão RZIP | `libretro-common/streams/rzip_stream.c` (1065, MIT), `trans_stream_zlib.c` (338, MIT) | 1400 | `filestream`, `trans_stream` | Sim, mas é mais simples reescrever o formato (~80 linhas com zlib) | Baixo |
| Nomes e pastas | `runloop.c`, `runloop_path_set_basename` (8099), `runloop_path_set_redirect` (8178); `command.c`, `command_event_save_auto_state` (1367), `command_event_load_auto_state` (1468) | — | — | Regra simples (abaixo) | Trivial (feito no marco 1) |

Licenças: o que vem de `libretro-common/` (resampler, conversões, RZIP) é **MIT**, com cabeçalho próprio por arquivo; o resto do RA e os drivers do Onion são **GPL-3.0** (os arquivos do Onion levam o cabeçalho do RA). Código copiado leva comentário com arquivo de origem e commit do submódulo.

### Controle dinâmico de taxa (DRC), como o RA faz

Em `audio_driver_flush`, a cada lote de amostras:

```
avail     = driver.write_avail()          // bytes livres no buffer do driver
half      = buffer_size / 2
direction = (avail - half) / half          // -1 (cheio) .. +1 (vazio)
ratio     = ratio_orig * (1 + delta * direction)
```

com `delta = audio_rate_control_delta = 0.005` (`retroarch.cfg`, linha 32) e `ratio_orig = taxa_de_saída / taxa_de_entrada`. O buffer vazio acelera um pouco a produção de amostras, o cheio desacelera; o som nunca "estoura" nem fica mudo, e a variação de 0,5% não se ouve.

A taxa de entrada não é a do core: `driver_adjust_system_rates` (`retroarch.c:1374`) a corrige para o jogo andar no ritmo da tela. Com `video_refresh_rate = 60` e `audio_max_timing_skew = 0.05`, o GB/GBA (59,7275 q/s, 32768 Hz) vira `32768 × 60 / 59,7275 ≈ 32917 Hz`: **no RA do insertOS o jogo roda a 60,00 q/s, 0,46% mais rápido que o aparelho original**, e o som acompanha.

No Miyoo, o ritmo vem do **áudio**, não da tela: `video_vsync = "false"`, `audio_sync = "true"`, `audio_latency = "64"`, `audio_out_rate = "48000"`, `audio_resampler = "nearest"` (linhas 14–35 e 3092 do `retroarch.cfg`). A escrita no OSS bloqueia quando o buffer enche, e é isso que segura o laço em ~60 q/s. O `oss_miyoomini.c` abre `/dev/dsp` com fragmentos de 1 KiB (quantidade = `latência_ms × taxa × 4 / (1000 × 1024)`, ~12 fragmentos a 48 kHz e 64 ms), e `write_avail`/`buffer_size` vêm de `SNDCTL_DSP_GETOSPACE`. Sem o `audioserver` (o `libpadsp.so` do `LD_PRELOAD`), o OSS de fábrica só aceita 48, 32, 16 ou 8 kHz e precisa do `MI_AO_SetPubAttr`.

### Vídeo no aparelho (MI_GFX)

O `sdl_miyoomini_gfx_frame` faz duas etapas: um escalador por software (`scaler_neon.c`, NEON) amplia o quadro do core para perto do tamanho final numa superfície MI_GFX (`GFX_CreateRGBSurface`, memória física via `MI_SYS_MMA_Alloc`), e o `GFX_UpdateRect`/`GFX_FlipExec` faz um `MI_GFX_BitBlit` por hardware até o framebuffer, **girando 180°** (a tela do Miyoo é montada de cabeça para baixo; `stOpt.eRotate`). A troca de página (`FBIOPAN_DISPLAY`) acontece numa thread (`GFX_FlipThread`), em triplo buffer (`target_offset` volta a 0 em `res_y × 3`). O overlay (hoje o fundo desfocado estático) é outro `BitBlit` com alfa por cima, na mesma thread.

Para o insertMotor isso significa: no marco 1 o SDL basta (o SDL do Onion já gira a tela e o launcher funciona assim no aparelho); se a medição do marco 5 mostrar que o `SDL_Flip` de 640×480×32 bits pesa, o caminho é copiar `gfx.c` + `scaler_neon.c` (isolados, ~3000 linhas) e desenhar o jogo e o desfoque como duas superfícies MI_GFX, com o blit do hardware fazendo a ampliação suave do desfoque de graça.

### Saves e estados: nomes, pastas e formato

**Nome.** `runloop_path_set_basename` corta o caminho da ROM no último ponto: `Pokemon Red.gb` → `Pokemon Red`. **Pasta.** Com `sort_savefiles_enable = "true"` e `sort_savestates_enable = "true"` (linhas 3001 e 3003; `..._by_content_enable` falsos), `runloop_path_set_redirect` acrescenta o `library_name` do core: `Gambatte`, `gpSP`, `fake-08`. Resultado, igual ao que `pasta_saves`/`listar_saves` (`src/insertLauncher/biblioteca.c:173`) já procuram:

```
/mnt/SDCARD/Saves/CurrentProfile/saves/<library_name>/<jogo>.srm
/mnt/SDCARD/Saves/CurrentProfile/saves/<library_name>/<jogo>.rtc    (só Gambatte, se o cartucho tiver relógio)
/mnt/SDCARD/Saves/CurrentProfile/states/<library_name>/<jogo>.state.auto
```

O `.state.auto` é o `name.savestate` + `".auto"` (`command_event_save_auto_state`, `command.c:1367`). O marco 1 já calcula e mostra esses caminhos no log.

**`.srm`.** `save_file_compression = "false"` (linha 2958): o RA grava o buffer de `RETRO_MEMORY_SAVE_RAM` **inteiro e cru** (`filestream_write_file`, `save.c:449`; 128 KiB no gpSP). Na leitura usa sempre `rzipstream_read_file`, que aceita arquivo cru ou RZIP, e copia no máximo o tamanho do buffer (arquivo maior é truncado com aviso, `save.c:344`). O `.rtc` segue a mesma regra com `RETRO_MEMORY_RTC`. `block_sram_overwrite = "false"`.

**`.state.auto` (o ponto delicado).** No RA 1.22.2 o estado **tem cabeçalho próprio**, e no insertOS ainda vai **comprimido**:

1. `content_get_serialized_data` → `content_write_serialized_state` (`tasks/task_save.c:390`) monta o formato RASTATE:

   ```
   "RASTATE" + 0x01                         8 bytes, versão 1
   "MEM " + tamanho (u32 little-endian)     8 bytes
   dados do retro_serialize                 tamanho, completado com zeros até múltiplo de 8
   ["ACHV" + tamanho + dados]               só com conquistas ativas (HAVE_CHEEVOS=1 no build do Miyoo)
   ["RPLY" + tamanho + dados]               só gravando replay
   "END " + 0x00000000                      8 bytes
   ```

   O tamanho gravado no bloco `MEM ` é o **exato** do core (sem o alinhamento); o alinhamento é `CONTENT_ALIGN_SIZE(x) = (x + 7) & ~7`.
2. Com `savestate_file_compression = "true"` (linha 2965), `content_auto_save_state` (`task_save.c:1330`) grava por `intfstream_open_rzip_file`: formato **RZIP** (`rzip_stream.c`): cabeçalho de 20 bytes `#RZIPv` + `0x01` + `#`, tamanho do pedaço sem compressão (u32 LE, 131072) e tamanho total sem compressão (u64 LE); depois, por pedaço de 128 KiB, o tamanho comprimido (u32 LE) + um fluxo **zlib** (`deflateInit2` com `MAX_WBITS`, nível 6, `trans_stream_zlib.c:160`).
3. Na leitura (`task_load_handler`, `task_save.c:721`) o RA abre sempre por RZIP (aceita cru ou comprimido) e `content_deserialize_state` (`task_save.c:934`) aceita **os dois formatos**: se não começar por `RASTATE`, passa o arquivo inteiro ao `retro_unserialize` (formato antigo, só os dados do core); se começar, percorre os blocos e entrega o `MEM ` ao core, ignorando blocos desconhecidos até o `END `.

Como ficar compatível nos dois sentidos:

- **RA → motor (ler):** se o arquivo começar por `#RZIPv`, descomprimir os pedaços com zlib; se o resultado começar por `RASTATE`, achar o bloco `MEM ` e chamar `retro_unserialize(dados, tamanho_do_bloco)`; senão, `retro_unserialize` no arquivo inteiro. Pular `ACHV`/`RPLY` e qualquer bloco desconhecido.
- **Motor → RA (gravar):** escrever exatamente o formato acima (RASTATE v1 com só `MEM ` e `END `) e comprimir em RZIP com zlib nível 6 e pedaços de 128 KiB. Um RA 1.22.2 abre isso como abre os próprios estados. Gravar sem RZIP também funcionaria (o RA lê cru), mas manter igual evita diferença de tamanho no SD e facilita conferir byte a byte com os estados do RA.
- **Atenção:** RA antigo (antes do RASTATE) não leria esses estados; o RA do insertOS é o 1.22.2 do submódulo, então não é problema enquanto o submódulo não voltar de versão. O `retro_serialize` também precisa ser do **mesmo core** (mesmo binário) dos dois lados.
- Gravação segura: escrever em `<arquivo>.tmp` e renomear, como o launcher faz com os recentes. O RA não faz isso (grava direto); a mudança não afeta a compatibilidade.

## (c) O que o insertOS força hoje

**A cada jogo** (`runtime.sh`, `force_retroarch_cfg`, linha 488, via `script/patch_ra_cfg.sh`): `video_scale_integer = "true"`, `video_scale_integer_overscale = "false"`, `video_smooth = "false"`, `video_dingux_ipu_filter_type = "2"`, `aspect_ratio_index = "22"` (proporção do core), overlay do fundo desfocado (`/tmp/insert_fundo.cfg`) ou nenhum, e **todas as hotkeys desligadas** (`input_enable_hotkey_btn`, menu, FPS, rewind, fast-forward, carregar/salvar estado, slots, tela cheia = `"nul"`). `network_cmd_enable = "true"` (o keymon manda `QUIT`, `PAUSE` etc. pela rede: `src/common/utils/retroarch_cmd.c`).

**Opções de core** (`static/configs/Saves/CurrentProfile/config/`):

| Core | `.opt` (o que importa) | `.cfg` do core | Remapeamento (`config/remaps/<core>/<core>.rmp`) |
|---|---|---|---|
| gpSP | `gpsp_bios = "auto"`, `gpsp_boot_mode = "game"`, `gpsp_drc = "enabled"`, `gpsp_frameskip = "disabled"`, `gpsp_color_correction = "disabled"`, `gpsp_frame_mixing = "disabled"`, `gpsp_turbo_period = "4"`; `gpsp_save_method = "gpSP"` é chave antiga que nem o core do aparelho tem (ignorada) | `aspect_ratio_index = "22"`, `video_dingux_ipu_keep_aspect = "true"` | X, Y, L2, R2 = `-1` (desligados) |
| Gambatte | `gambatte_gb_colorization = "internal"`, `gambatte_gb_internal_palette = "PixelShift - Pack 1"`, `gambatte_gb_palette_pixelshift_1 = "PixelShift 23 - GB Kiosk 2"`, `gambatte_gb_bootloader = "enabled"`, `gambatte_mix_frames = "disabled"`, `gambatte_gbc_color_correction = "disabled"`, `gambatte_audio_resampler = "sinc"`, `gambatte_up_down_allowed = "disabled"`, link desligado | `video_dingux_ipu_keep_aspect = "true"` | X, Y, L, R, L2, R2 = `-1` (sem turbo) |
| fake-08 | sem `.opt` (padrões do core) | `audio_resampler_quality = "1"`, rewind (não usado), `video_vsync = "true"` | — |

O insertMotor lê o mesmo `.opt` e o mesmo `.rmp` (marco 1), então o jogo sai com a mesma paleta, sem turbo e com os mesmos botões desligados. Os `.cfg` por core são do RA e não se aplicam ao motor, que já faz escala inteira sem filtro por definição.

## (d) Plano dos marcos

| Marco | Entrega | Pronto quando | Riscos |
|---|---|---|---|
| **1. Esqueleto** (este PR) | `src/insertMotor/`: carrega o core, environment mínimo, opções do `.opt`, remapeamento do `.rmp`, vídeo SDL em escala inteira centralizada sem filtro, entrada 1:1, MENU/Esc sai, laço no ritmo do `timing.fps`, captura e medição | compila no PC e no ARM sem avisos, ASan limpo, capturas conferidas pixel a pixel | o SDL do aparelho pode ser mais lento que o MI_GFX direto (medir no marco 5) |
| **2. Áudio** | driver OSS do Onion (com e sem `audioserver`), resampler `nearest` do libretro-common, DRC com `delta = 0.005`, laço sincronizado pelo áudio (escrita bloqueante) como o RA, taxa corrigida para 60 q/s como o RA | som sem estalos por 30 min no aparelho; ocupação do buffer estável perto da metade | **o maior risco do projeto**: fragmentos do OSS, `audioserver`/`libpadsp` (o `oss_miyoomini.c` detecta pelo `__open`), latência; `SIGSTOP` da tela de atalhos com o buffer cheio; decidir se o gpSP ganha `SET_AUDIO_BUFFER_STATUS_CALLBACK` (frameskip) — com `gpsp_frameskip = "disabled"` não precisa |
| **3. Saves compatíveis + MENU** | `.srm`/`.rtc` crus nas pastas do RA (carrega no início, grava ao sair e de tempos em tempos se mudou); `.state.auto` RASTATE + RZIP (lê os dois formatos, grava igual ao RA); carrega o estado ao abrir, grava ao sair; MENU salva e volta à biblioteca; `SIGTERM` também salva | um estado gravado pelo RA abre no motor e vice-versa, nos três cores, conferido no aparelho; `.srm` byte a byte igual | zlib no toolchain (o RA do Miyoo usa `HAVE_BUILTINZLIB`; o motor pode linkar `-lz` do sysroot ou embutir); **o keymon só conhece o RA** (`check_isRetroArch` em `src/common/system/state.h`, `terminate_retroarch` em `src/keymon/menuButtonAction.h`): o motor seria `MODE_APPS` e o MENU não salvaria pelo keymon — precisa de um `check_isInsertMotor` que mande `SIGTERM`; energia cortada no meio da gravação (gravar em `.tmp` e renomear) |
| **4. Desfoque ao vivo** | a cada N quadros, o quadro reduzido a uma grade minúscula (ex. 8×6, média por área), escurecido (45% de preto, como o estático) e ampliado suave para 640×480 por trás do jogo em escala inteira | sem queda de quadro no GBA no aparelho | custo da ampliação suave por software a cada quadro: ampliar só quando a grade muda e desenhar só as bordas; no aparelho o `MI_GFX_BitBlit` com filtro pode ampliar de graça (precisa do `gfx.c`) |
| **5. Medição no aparelho** | mesmo jogo e trecho no RA e no motor: tempo por quadro (core, vídeo, flip), quadros perdidos, CPU, consumo, tempo de abertura | números lado a lado em `docs/motor/` | o gpSP com dynarec e o Gambatte cabem com folga no A7; o fake-08 é o mais pesado; o RA usa `sdl_miyoomini_set_cpugovernor(PERFORMANCE)` e o PICO-8 chama `cpufreq.sh` — o motor precisa do mesmo ajuste de CPU |
| **6. Troca por sistema** | `launch.sh` de cada sistema escolhe o motor ou o RA por um arquivo de configuração (ex. GB primeiro); RA continua instalado como reserva | trocar e destrocar sem perder progresso | MENU+A da biblioteca abre os ajustes do RA (não existem no motor); a tela de atalhos do keymon (`atalhos_jogo.h`) pausa o RA pela rede — no motor, `SIGSTOP`/`SIGCONT` e silenciar o áudio |

### Riscos principais

1. **Áudio (marco 2).** É a peça que mais influi na sensação de "console de verdade". O RA no Miyoo é sincronizado pelo áudio, não pela tela; copiar só o DRC sem o mesmo tamanho de buffer (`audio_latency = 64`, fragmentos de 1 KiB) e o mesmo bloqueio pode trazer estalos ou deriva. Mitigação: copiar `oss_miyoomini.c` quase inteiro, manter `nearest` e `delta = 0.005`, registrar a ocupação do buffer no `[perf]` e medir 30 min no aparelho.
2. **Estados com cabeçalho RASTATE + RZIP (marco 3).** O formato está mapeado acima e é pequeno, mas um erro de alinhamento ou de tamanho no bloco `MEM ` faz o RA recusar o estado (e o jogador perde o "voltar exatamente onde parou"). Mitigação: testes no PC lendo estados gravados por um RA 1.22.2 de PC com os mesmos cores, e conferência byte a byte do bloco `MEM ` antes de usar no aparelho; nunca sobrescrever um estado bom com um que o core não gerou (gravar `.tmp`, conferir tamanho, renomear).
3. **Mesmo binário de core.** Saves e estados só são intercambiáveis com o mesmo `.so`. O motor deve carregar `RetroArch/.retroarch/cores/*.so` do próprio SD, nunca uma cópia própria.
4. **Integração com o keymon e o runtime.** Hoje tudo que salva ao sair passa por comandos de rede do RA (`QUIT`, `PAUSE`). O motor precisa de um caminho equivalente por sinais (marco 3) antes de entrar no `launch.sh` (marco 6).
5. **Vídeo no aparelho.** Se o SDL do Onion for lento para 640×480×32 bits a cada quadro, o motor precisa do caminho MI_GFX (`gfx.c`, `scaler_neon.c`), que tem detalhes de memória física e cache (`MI_SYS_FlushInvCache`) fáceis de errar.

## Marco 1: o que foi feito e o que falta

Feito (`src/insertMotor/`, ver o comentário de `insertMotor.c` para as variáveis):

- `core.c`: `dlopen`/`dlsym` dos `retro_*`, confere `RETRO_API_VERSION`.
- `ambiente.c`: environment mínimo da tabela acima, opções v1/v2/legado com padrão e `.opt` do RA, pastas e nomes de `.srm`/`.state.auto` iguais aos do RA (só mostrados no log).
- `video.c`: escala inteira centralizada sem filtro (GB/GBC 3×, GBA 2×, PICO-8 3×), RGB565/0RGB1555 por tabela, XRGB8888 direto; bordas pretas.
- `entrada.c`: teclas SDL do Miyoo (`src/insertLauncher/keymap.h`, agora com `BTN_SELECT`) → RetroPad 1:1, `.rmp` do RA aplicado; MENU encerra. No PC, teclado e controle como o simulador (`simulador.h`, que ganhou SELECT = Back).
- `insertMotor.c`: laço no ritmo do `timing.fps` (sem correr para recuperar atraso), medição `[perf]` a cada 5 s, `INSERT_QUADROS`, `INSERT_CAPTURA`, `INSERT_SEM_LIMITE`, `INSERT_ROTEIRO`.
- `include/libretro/libretro.h`: cópia do `libretro-common/include/libretro.h` do RA do submódulo, com o cabeçalho MIT original (fora de `src/` para o clang-format do CI não mexer nele).

Falta para o aparelho (próximos marcos): áudio (callbacks hoje só contam amostras), saves e estados, ajuste de CPU (`cpufreq`/governor), integração com keymon e `launch.sh`, e decidir entre SDL e MI_GFX depois da medição.

### Teste no PC

Cores compilados para x86_64 a partir do código oficial, fora do repositório (`/tmp`): `libretro/gambatte-libretro` (`make -f Makefile.libretro`), `libretro/gpsp` (`make platform=unix`, interpretado no x86_64) e `jtothebell/fake-08` (`platform/libretro`). ROMs livres: `dmg-acid2` e `cgb-acid2` (Matt Currie, MIT), µCity e µCity Advance (Antonio Niño Díaz, GPL-3.0), `gba-tests` (Julian Smolka, MIT) e um cartucho PICO-8 escrito para o teste.

```sh
make -C src/insertMotor BUILD_DIR=/tmp/motor
SDL_VIDEODRIVER=dummy INSERT_SAVES=/tmp/saves INSERT_CAPTURA=/tmp/gb.bmp INSERT_QUADROS=120 \
    /tmp/motor/insertMotor /tmp/gambatte_libretro.so /tmp/dmg-acid2.gb
```

As capturas de `dmg-acid2` e `cgb-acid2` batem com as imagens de referência dos testes, e cada pixel do jogo é um bloco 3×3 (2×2 no GBA) de uma cor só, com as bordas pretas. No PC (i7-1355U, SDL `dummy`), sem limite de ritmo, o core mais a conversão levam ~0,12–0,14 ms por quadro nos três cores; no ritmo normal, 59,73 q/s no GB/GBA (548,6 amostras de áudio por quadro, 32768 Hz) e 60 q/s no PICO-8. O `arm.gba` dos `gba-tests` para no teste 225 no gpSP interpretado do x86_64 (limite do core, não do motor).

## Marco 2: áudio

> Escrito em 2026-10-08. O som sai pelo motor no PC (medido) e no aparelho (compila no toolchain; **só dá para ouvir e medir no Miyoo**).

### O que foi copiado, e de onde

Tudo do RA 1.22.2 do submódulo (`third-party/RetroArch-patch` em `f9e959f`, `submodules/RetroArch` em `69a4f0e`), com o comentário de origem no topo de cada arquivo.

| Peça | Origem | No motor | Mudou |
|---|---|---|---|
| Entrada do áudio do core | `audio/audio_driver.c`, `audio_driver_sample` (857) e `audio_driver_sample_batch` (900) | `audio.c`, `audio_amostra` e `audio_lote` | sem gravação, rewind, mixer, DSP, câmera lenta e fast-forward; amostras soltas juntam 512 antes de despejar, como o RA; lotes em pedaços de até 1024 quadros **e** no máximo 1/4 do buffer na saída (abaixo) |
| DRC | `audio/audio_driver.c`, `audio_driver_flush` (448), bloco "Readjust the audio input rate" (512) | `audio.c`, `despejar` | a fórmula é a mesma (`direction = (avail − half) / half`, `ratio = ratio_orig × (1 + 0,005 × direction)`); muda **quando** ela é lida (ritmo, abaixo) |
| Razão inicial | `audio/audio_driver.c`, `audio_driver_init_internal` (644, linha 783) | `audio_iniciar` | `razão = taxa de saída / taxa de entrada` |
| Taxa ajustada à tela | `retroarch.c`, `audio_driver_monitor_adjust_system_rates` (1308), chamado por `driver_adjust_system_rates` (1374) | `audio.c`, `taxa_ajustada` | só com os valores do insertOS (`video_refresh_rate = 60`, `video_swap_interval = 1`, sem BFI, `video_shader_subframes = 1`, `audio_max_timing_skew = 0.05`, sem VRR), contas em `float` como no original |
| Reamostrador `nearest` | `libretro-common/audio/resampler/drivers/nearest_resampler.c`, `resampler_nearest_process` (34), **MIT** | `reamostragem.c` (com a licença MIT do original) | trabalha direto em s16: o RA converte s16 → float (ganho 1) → nearest → s16, e como o nearest só copia quadros o resultado é igual; a fração continua em `float` para repetir/pular os mesmos quadros. A interface (`reamostrador_t`) aceita o `sinc` depois |
| Saída OSS do aparelho | `third-party/RetroArch-patch/src/audio/drivers/oss_miyoomini.c`: `oss_init` (56), `oss_write` (133), `oss_write_avail` (194), `oss_buffer_size` (208) | `saida_oss.c` (só com `MOTOR_MIYOO`, que o `Makefile` liga quando há `CROSS_COMPILE`; linka `-lmi_ao -lmi_sys -lmi_common` como o RA do Onion) | detecção do `audioserver` pelo `__open`, fragmentos de 1 KiB, `MI_AO_SetPubAttr` sem audioserver: iguais. Novo: `esperar` (abaixo) e a escrita repete em `EINTR` |
| Saída do PC | — | `saida_sdl.c`: SDL 1.2, buffer em anel de 64 ms (12 288 bytes, o mesmo dos 12 fragmentos do OSS), callback de 512 quadros | conta subruns e a ocupação vista pela callback |

**OSS e não MI_AO.** O `audioio_miyoomini.c` (MI_AO direto) tem o DRC olhando para um buffer (`MIAO_MAX_BUFSIZE`, 51 200 bytes) diferente do que segura a escrita (`bufsize`, a latência), com o próprio autor em dúvida ("not sure which is better value"), e espera com `sched_yield` em laço. O OSS é o caminho que o insertOS usa hoje em todos os jogos (`audio_driver = "oss"`, `libpadsp.so` no `LD_PRELOAD` do `runtime.sh`), passa pelo `audioserver` (o volume do sistema) e funciona sem ele. Por isso o motor usa o OSS. **Para o marco 6:** o `launch.sh` do motor precisa do mesmo `LD_PRELOAD=/mnt/SDCARD/miyoo/lib/libpadsp.so` do RA; sem ele, o motor abre o OSS direto (só 48/32/16/8 kHz, com `MI_AO_SetPubAttr`).

### Como o ritmo é dado

Como no RA do Miyoo (`audio_sync = true`, `video_vsync = false`), o laço não dorme por `timing.fps` enquanto há som: o `retro_run` bloqueia dentro das callbacks de áudio até o dispositivo consumir. A diferença está no ponto onde bloqueia:

- **RA:** a escrita bloqueante do OSS só volta com o buffer cheio. O DRC é lido logo depois de o core rodar um quadro, com o buffer quase cheio, então `direction` fica perto de −1 e a razão perto de −0,5%: pelo código, o RA no Miyoo roda os jogos uns 0,3–0,4% acima do alvo de 60 q/s (a medir no marco 5; o 60,00 q/s da seção (b) é o alvo da configuração).
- **Motor:** cada despejo espera o dispositivo baixar a ocupação até perto da **metade** do buffer, e só então lê a ocupação para o DRC, reamostra e escreve. O dispositivo consome em degraus (callback do SDL; fragmento do OSS) e o sono pode passar do ponto, então a ocupação lida fica um pouco abaixo de onde a espera termina; uma folga (`alvo_extra`, começa em meio bloco e se ajusta com ganho 0,02 por despejo, limitada a −1/8 e +1/4 do buffer) leva a média lida para a metade. Resultado: DRC em média 0,000%, o jogo anda exatamente na taxa de entrada (GB/GBA 60,00 q/s, PICO-8 60 q/s) e o DRC só corrige desvios (core lento, sono impreciso). A escrita continua bloqueante como segurança.
- **Lotes grandes:** o fake-08 entrega 735 quadros (33 ms) a cada dois `retro_run`, que a 48 kHz são metade do buffer. Com o pedaço máximo de 1/4 do buffer na saída, cada pedaço espera a sua vez e a ocupação não encosta no topo. No `retro_run` sem som, o laço usa o `timing.fps` (o quadro seguinte sai 1/60 s depois do anterior, não colado nele como no RA).
- **No aparelho**, `esperar` do OSS dorme `(ocupação − alvo) / taxa` com `nanosleep` e confere de novo pelo `SNDCTL_DSP_GETOSPACE`. O `audioio_miyoomini.c` cita 10 ms de precisão de sono no Miyoo: passar do ponto só baixa a ocupação lida, e a folga e o DRC compensam. Se o `GETOSPACE` falhar, a espera volta na hora e a escrita bloqueante segura o ritmo, como no RA.
- **Sem som** (`INSERT_SEM_AUDIO=1`, `INSERT_SEM_LIMITE=1`, dispositivo que não abre, core sem taxa): ritmo por `timing.fps`, como no marco 1.
- Nunca acelera para recuperar atraso: o DRC mexe no máximo 0,5% e sempre na direção de voltar à metade.

`INSERT_AUDIO_LATENCIA=ms` muda o buffer (padrão 64, como o `audio_latency` do RA) para testar no aparelho.

### Pausa (`SIGSTOP`)

A tela de atalhos (`src/keymon/atalhos_jogo.h`) para o processo com `SIGSTOP` e zera o volume; o modo de espera do keymon (`keymon.c`, `suspend`) para também o `audioserver`. No OSS o dispositivo esvazia o buffer enquanto o motor está parado. Ao voltar (`SIGCONT`, que o motor recebe por `sigaction` com `SA_RESTART`, ou mais de 250 ms sem despejo), o motor **completa o buffer com silêncio até a metade** em vez de deixar o core rodar quadros colados para encher de novo, e registra `[audio] voltou de uma pausa (SIGCONT): X ms de silencio`. A escrita do OSS repete em `EINTR`. No PC (SDL), a thread de áudio também para, então o anel volta como estava; o teste com 3 s de `SIGSTOP` no PICO-8 deu 720 quadros em 15 s (12 s rodando = 60 q/s, sem correr depois) e 23,6 ms de silêncio inserido no WAV na volta.

### Números (PC)

i7-1355U, PulseAudio (PipeWire) num sink nulo de 48 kHz (`PULSE_SINK`, para não tocar na caixa de som), SDL de vídeo `dummy`, 3600 quadros (60 s) por jogo, os três ao mesmo tempo. ROMs: µCity (GB, Gambatte), µCity Advance (GBA, gpSP interpretado no x86_64) e `som.p8` (um cartucho escrito para o teste, com duas `sfx` em laço: som contínuo, então qualquer trecho zerado é falha).

| | GB | GBA | PICO-8 |
|---|---|---|---|
| q/s efetivo (alvo) | 59,975 (60,000) | 60,024 (60,000) | 60,004 (60,000) |
| Entrada efetiva (alvo) | 32 911,0 Hz (32 917,5) | 32 926,4 Hz (32 917,5) | 22 051,5 Hz (22 050,0) |
| Saída tocada | 47 997,3 Hz | 48 010,7 Hz | 48 003,2 Hz |
| DRC médio (mín., máx.) | +0,000% (−0,162%, +0,241%) | +0,001% (−0,169%, +0,237%) | +0,001% (−0,164%, +0,229%) |
| Ocupação lida pelo DRC: média (mín., máx.) | 50,0% (25,9%, 66,2%) | 49,9% (26,3%, 66,9%) | 49,9% (27,1%, 66,4%) |
| Ocupação vista pelo dispositivo: média (mín., máx.) | 69,2% (42,6%, 91,1%) | 69,9% (42,9%, 91,5%) | 70,0% (43,8%, 91,2%) |
| Subruns / buffer vazio / bytes perdidos | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |
| WAV gravado / tempo do laço | 60,02 s / 60,0 s | 59,99 s / 60,0 s | 60,00 s / 60,0 s |
| Espera pelo áudio por quadro | 16,0 ms | 16,0 ms | 7,8 ms (metade dos quadros sem som) |
| Core+vídeo / CPU do processo por quadro | 0,25 / 0,78 ms | 0,27 / 0,79 ms | 0,26 / 0,78 ms |

A "ocupação vista pelo dispositivo" é lida na callback do SDL, antes de ela tirar dados: fica acima da metade porque o despejo escreve logo depois da espera. A análise dos WAV (`INSERT_AUDIO_WAV`, gravado na callback, então inclui o silêncio de um subrun se houvesse): nenhum salto entre amostras vizinhas acima de 4× o percentil 99,9; nenhum trecho zerado no GB e no PICO-8; no GBA, quatro trechos zerados (5 ms, 505 ms, 227 ms, 505 ms) **nos mesmos instantes** em três execuções diferentes (PulseAudio, ASan e SDL `dummy`) e com 0 subruns, ou seja, pausas da música do jogo.

ASan + UBSan (`-O1 -g -fsanitize=address,undefined`) nas mesmas execuções de 60 s, com PulseAudio e com o SDL `dummy`: sem erros. Com 480 quadros por callback o ASan pegou o driver `dummy` do SDL2 (por baixo do `sdl12-compat`) escrevendo além do próprio buffer; por isso a callback ficou em 512, potência de 2 como o SDL 1.2 pede.

O SDL `dummy` não serve para medir ritmo: ele dorme 10 ms inteiros por callback de 10,67 ms e consome ~5% rápido (50 500 Hz); o motor segue o dispositivo, e o jogo anda a 63,1 q/s (60 s de áudio em 57 s). Para medir no PC, use um dispositivo de verdade (ou um sink nulo do PulseAudio).

Sem limite (`INSERT_SEM_LIMITE=1`, GBA): 3427 q/s, 0,29 ms de CPU por quadro.

### O que só dá para conferir no aparelho

- Som sem estalos por 30 min nos três sistemas, com e sem `audioserver` (com e sem `libpadsp.so` no `LD_PRELOAD`).
- Precisão do `nanosleep` no kernel do Miyoo e o efeito na ocupação (a linha `[audio]` a cada 5 s mostra a média, o mínimo e o DRC; "buffer vazio" maior que 0 indica que a espera passou demais).
- Se o `SNDCTL_DSP_GETOSPACE` do `libpadsp` responde com o tamanho dos fragmentos pedidos (a linha `[audio] OSS: ... fragmentos` ao abrir).
- O comportamento depois da tela de atalhos e do modo de espera (`SIGSTOP` com o `audioserver` parado junto).
- CPU por quadro do gpSP (dynarec), do Gambatte e do fake-08 com o som ligado.

## Marco 3a: saves compatíveis com o RA

`src/insertMotor/saves.c` (+ `.h`). Ao abrir, depois do `retro_load_game`, o motor copia `.srm` e `.rtc` para a memória do core (arquivo maior que o buffer é truncado, como o RA) e carrega o `.state.auto`; ao sair (fim do laço), grava a SRAM e o estado. Toda gravação vai para `<arquivo>.tmp`, `fsync` e `rename`. O `libretro.h` não mudou; o motor passou a linkar `-lz` (o sysroot do Miyoo tem; o `insertServidor` já usa).

- **Leitura do estado:** RZIP (zlib por pedaço), RASTATE cru, ou o formato antigo (arquivo inteiro é do core). Procura o bloco `MEM ` e pula `ACHV`/`RPLY`/desconhecidos. Arquivo cortado ou lixo: o core recusa, o jogo abre do zero e o estado ruim é sobrescrito na saída (o RA também sobrescreve).
- **Gravação do estado:** RASTATE v1 só com `MEM ` e `END `, em RZIP nível 6, pedaços de 128 KiB (`compress2`).
- **Como o RA do insertOS:** `autosave_interval = 0`, então a SRAM só é gravada ao sair, igual ao RA. Energia cortada com o jogo aberto perde o progresso desde a abertura, nos dois.
- **Variáveis novas:** `INSERT_SEM_SAVES=1` (não lê nem grava; usar em medição) e `INSERT_SO_SAVES=1` (abre, carrega, grava de volta e sai sem rodar quadros; gancho de teste).

### Conferido no PC (RA 1.22.2 do apt, mGBA 0.10.5, o mesmo `library_name` `mGBA`)

| Teste | Resultado |
|---|---|
| RA grava `.srm` e `.state.auto`; motor carrega e regrava | `.srm` **idêntico byte a byte**; estado com os mesmos blocos (`MEM ` 528 448 bytes, `END `) e pedaço de 131 072 |
| Payload `MEM ` do estado regravado × o do RA | 12 bytes diferentes, todos nos primeiros 400 bytes (cabeçalho do mGBA). Duas execuções do próprio RA já diferem em 4 bytes (693, 694, 109537, 109538), então são carimbos de tempo/contadores |
| RA abre o estado gravado pelo motor | `Carregando automaticamente ponto de save ... succeeded`, 528 472 bytes |
| Estado em RASTATE cru, formato antigo (só o core), lixo, RZIP cortado | os dois primeiros carregam; os dois últimos são recusados sem travar |
| Corrida normal de 120 quadros em pasta vazia | cria `saves/mGBA/` e `states/mGBA/`; o `.state.auto` sai com **12 758 bytes, igual ao do RA** na mesma cena; nenhum `.tmp` sobra |
| ASan + UBSan nos casos acima | limpo |
| ARM (`make with-toolchain`) | compila sem avisos, com `-lz` |

**Não conferido:** Gambatte e fake-08 (não há ROM de GB nem de PICO-8 aqui; o `.rtc` do Gambatte só foi lido pelo caminho comum), e o tempo de gravar no Cortex-A7. O estado de 528 KiB do mGBA comprime em ~12 KiB no PC; o do gpSP no aparelho está por medir (ver o risco do áudio abaixo).

## Marco 3b: o keymon passa a conhecer o motor

- **Motor:** `SIGTERM` e `SIGINT` viram uma flag; o laço termina o quadro, sai e grava a SRAM e o estado como no MENU/Esc, com código de saída 0 (o `runtime.sh` trata `143` como saída normal e `>=128` como queda, então sair com 0 não dispara o aviso). Sem `SA_RESTART`, para a escrita bloqueante do áudio acordar.
- **keymon:** `check_isInsertMotor()` (`src/common/system/state.h`) acha o processo `insertMotor` e o conta como `MODE_GAME`, ao lado do RetroArch. `terminate_retroarch()` (usada pelo MENU no jogo, pelo desligar e pela troca de jogo) começa por `terminate_insertMotor()`: `SIGCONT` (a tela de atalhos pode tê-lo pausado), `SIGTERM`, espera até 3 s; se não sair, evento `motor_travado`, a flag `.forceKillRetroarch` e `SIGKILL`.
- **PC:** com o motor rodando (áudio SDL "dummy" e sem áudio) e também depois de `SIGSTOP`/`SIGCONT`, `SIGTERM` fez o motor sair com 0 em menos de 0,1 s com `.srm` e `.state.auto` gravados. O `keymon` compila na toolchain do Miyoo; o encadeamento todo só se vê no aparelho.
- **Fora do 3b (marco 6):** o motor ainda não é iniciado por nenhum `launch.sh`; a tela de atalhos continua pausando o RA pela rede (`retroarch_pause`), e o painel do menu rápido no jogo usa o RA. No motor isso vira `SIGSTOP`/`SIGCONT` e silenciar o áudio.

## Marco 6: troca por sistema

- **Escolha:** `static/build/.tmp_update/config/motor_cores.conf` lista os cores que abrem no insertMotor, um nome por linha, sem `_libretro` (`gambatte`, `gpsp`, `mgba`, `fake08`). O padrão é a lista **vazia**: tudo segue no RetroArch até alguém ligar um core à mão no cartão. Tirar o core da lista volta ao RA; saves e estados valem nos dois (marco 3a).
- **Lançamento:** `script/motor.sh` define `motor_se_ativo <core> <rom>`. Os `launch.sh` de GB, GBC, GBA e PICO-8 chamam a função logo antes da linha do RetroArch. Se o core está na lista, o binário `bin/insertMotor` existe e o `.so` do core existe, o processo vira o motor (`exec`) e o `launch.sh` termina ali; senão a função volta sem fazer nada. Match por linha inteira (`grep -qx`): `mgbax` não liga `mgba`. No GBA o nome é `${default_core}`, então o gpSP e o mGBA seguem a lógica de troca que o `launch.sh` já tinha.
- **Registro de uso:** o `registro_jogo` do `runtime.sh` continua achando o core pela linha `cores/..._libretro.so` do RA, que não mudou.
- **Build:** a raiz passou a compilar `src/insertMotor` para `build/.tmp_update/bin/insertMotor` junto com o launcher e o servidor.
- **keymon:** `jogo_pid()` (RetroArch, `ra32` ou `insertMotor`) vale na tela de atalhos (`atalhos_jogo.h`) e no menu rápido (`menu_rapido_jogo.h`), que pausam com `SIGSTOP` e voltam com `SIGCONT`. O `retroarch_pause()` por UDP que vem antes cai no vazio com o motor (ninguém escuta a porta 55355) e o `msleep` que o segue só atrasa a pausa. O motor trata mais de 250 ms sem despejo de áudio como pausa.
- **PC:** `motor.sh` com lista só de comentários volta ao RA; com `mgba` abre o motor (30 quadros, saída 0); `mgbax` e binário ausente voltam ao RA. As quatro `launch.sh` passam em `sh -n`; o `keymon` compila na toolchain sem avisos.
- **Fora do marco 6, ainda no RA:** o painel do menu rápido que mexe em opções do RA, o `retroarch_toggleMenu` e o ajuste de governor que o RA faz ao abrir. Antes de ligar o motor num sistema, conferir no aparelho o que o menu rápido e o MENU+A fazem com o motor. O GameSwitcher não conta: saiu do insertOS em 2026-10-07 (o `runtime.sh` não o abre mais), então `retroarch_save`/`retroarch_load`/`killall retroarch` do `gs_popMenu.h` e do `gs_overlay.h` não rodam.

### Falta para o marco 3 (o que sobrou)

- **Risco novo do áudio para o marco 3:** gravar o estado e a SRAM leva tempo (zlib nível 6 de um estado de centenas de KiB no A7); se for feito no laço, o buffer esvazia. Gravar fora do caminho do áudio, ou realinhar como na pausa (o motor já trata mais de 250 ms sem despejo como pausa).
