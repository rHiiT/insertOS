// insertMotor: frontend libretro do insertOS (marcos 1 a 3: video, entrada, audio e saves).
//
// Carrega um core libretro (gpSP, Gambatte, fake-08) e roda a ROM em tela
// cheia, em escala inteira e sem filtro, com som. O ritmo vem do audio, como
// o RetroArch do insertOS (audio.c); sem audio, do timing.fps do core.
// Sem turbo, fast-forward, rewind, hotkeys ou menu: MENU (Esc no PC)
// encerra, e SIGTERM/SIGINT tambem (o keymon manda SIGTERM ao desligar e ao
// voltar a biblioteca: o motor termina o quadro, grava e sai). Ao abrir carrega a SRAM (.srm/.rtc) e o estado automatico
// (.state.auto) do RetroArch; ao sair grava os dois no mesmo formato
// (saves.c, docs/motor/levantamento.md).
//
// Uso: insertMotor <core.so> <rom>
//
// Variaveis (todas opcionais):
//   INSERT_SAVES=<pasta>     base dos saves/estados/opcoes (padrao /mnt/SDCARD/Saves/CurrentProfile)
//   INSERT_BIOS=<pasta>      pasta de sistema/BIOS do core (padrao /mnt/SDCARD/BIOS)
//   INSERT_SEM_SAVES=1       nao le nem grava SRAM e estado (medicao e testes)
//   INSERT_SEM_ESTADO=1      nao carrega o estado automatico ao abrir (a SRAM sim); grava ao sair
//   INSERT_SO_SAVES=1        abre o jogo, carrega os saves, grava de volta e sai sem rodar quadros
//   INSERT_QUADROS=N         encerra depois de N quadros (testes e medicao)
//   INSERT_CAPTURA=arq.bmp   salva a tela ao encerrar (com INSERT_QUADROS, padrao 300)
//   INSERT_SEM_LIMITE=1      nao espera o tempo do quadro (mede o maximo do core; sem som)
//   INSERT_SEM_AUDIO=1       sem som: ritmo pelo timing.fps do core
//   INSERT_AUDIO_WAV=arq.wav grava o que o dispositivo toca (s16 estereo, 48 kHz)
//   INSERT_AUDIO_LATENCIA=ms tamanho do buffer de audio (padrao 64, como o RA)
//   INSERT_ROTEIRO="R:30,_:10,a:5"  aperta botoes sem aparelho: <botao>:<quadros>
//                            segura o botao por N quadros e solta (_ so espera). Botoes
//                            como o roteiro do launcher: u d L R a b x y e t [ ] s (START), c (SELECT)
//   INSERT_MOTOR_DEBUG=1     mostra o log de debug do core
//   INSERT_ESCALA, INSERT_CONTROLE...: janela e controle no PC, como o
//   simulador do launcher (src/insertLauncher/simulador.h)

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <SDL/SDL.h>

#include "ambiente.h"
#include "audio.h"
#include "core.h"
#include "entrada.h"
#include "saves.h"
#include "simulador.h"
#include "video.h"

static core_t core;
static volatile sig_atomic_t terminar; // SIGTERM/SIGINT: sai no fim do quadro e grava

static void ao_terminar(int sinal)
{
    (void)sinal;
    terminar = 1;
}

static long long agora_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

// CPU do processo todo (todas as threads, inclusive a do audio do SDL).
static long long cpu_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void dormir_ate(long long alvo_us)
{
    long long falta = alvo_us - agora_us();
    if (falta <= 0)
        return;
    struct timespec t = {(time_t)(falta / 1000000), (long)(falta % 1000000) * 1000};
    while (nanosleep(&t, &t) == -1 && errno == EINTR)
        ;
}

// ------------------------------------------------------------- roteiro

static const char *roteiro;  // proximo passo de INSERT_ROTEIRO
static SDLKey roteiro_tecla; // botao segurado agora (SDLK_UNKNOWN: so esperando)
static long roteiro_falta;   // quadros ate soltar e ler o proximo passo

static SDLKey tecla_roteiro(char c)
{
    switch (c) {
    case 'u':
        return BTN_UP;
    case 'd':
        return BTN_DOWN;
    case 'L':
        return BTN_LEFT;
    case 'R':
        return BTN_RIGHT;
    case 'a':
        return BTN_A;
    case 'b':
        return BTN_B;
    case 'x':
        return BTN_X;
    case 'y':
        return BTN_Y;
    case 'e':
        return BTN_L1;
    case 't':
        return BTN_R1;
    case '[':
        return BTN_L2;
    case ']':
        return BTN_R2;
    case 's':
        return BTN_START;
    case 'c':
        return BTN_SELECT;
    default:
        return SDLK_UNKNOWN;
    }
}

static void empurrar_tecla(SDLKey k, bool apertada)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = apertada ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = apertada ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.sym = k;
    SDL_PushEvent(&e);
}

// Chamado uma vez por quadro, antes de ler os eventos.
static void avancar_roteiro(void)
{
    if (roteiro_falta > 0 && --roteiro_falta > 0)
        return;
    if (roteiro_tecla != SDLK_UNKNOWN) {
        empurrar_tecla(roteiro_tecla, false);
        roteiro_tecla = SDLK_UNKNOWN;
    }
    if (!roteiro || !*roteiro)
        return;
    char c = *roteiro;
    long n = 0;
    if (roteiro[1] == ':')
        n = strtol(roteiro + 2, NULL, 10);
    roteiro = strchr(roteiro, ',');
    roteiro = roteiro ? roteiro + 1 : NULL;
    roteiro_falta = n > 0 ? n : 1;
    roteiro_tecla = c == '_' ? SDLK_UNKNOWN : tecla_roteiro(c);
    if (roteiro_tecla != SDLK_UNKNOWN)
        empurrar_tecla(roteiro_tecla, true);
}

// ---------------------------------------------------------------- arquivo

static void *ler_arquivo(const char *caminho, size_t *tam)
{
    FILE *f = fopen(caminho, "rb");
    if (!f)
        return NULL;
    void *buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long n = ftell(f);
        if (n >= 0 && fseek(f, 0, SEEK_SET) == 0 && (buf = malloc(n > 0 ? (size_t)n : 1))) {
            if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
                free(buf);
                buf = NULL;
            }
            else
                *tam = (size_t)n;
        }
    }
    fclose(f);
    return buf;
}

// Medicao por janela de 5 s: tempo do retro_run (com a conversao do video
// e o audio dentro dele, menos a espera pelo dispositivo), so a conversao,
// a apresentacao (flip), a espera pelo audio e a CPU do processo.
typedef struct {
    unsigned quadros;
    long long core_us, video_us, flip_us, espera_us, pior_us, t0, cpu0;
    unsigned long long audio0;
} medicao_t;

static void medicao_zerar(medicao_t *m)
{
    memset(m, 0, sizeof(*m));
    m->t0 = agora_us();
    m->cpu0 = cpu_us();
    m->audio0 = audio_quadros_core();
}

static long long t_inicio;

// "+1234 ms etapa": onde o tempo de abertura do jogo vai
static void marca(const char *etapa)
{
    fprintf(stderr, "[motor] +%lld ms %s\n", (agora_us() - t_inicio) / 1000, etapa);
}

// tela -> video: no aparelho passa por tela_hw (ver o comentario em main)
static void apresentar(SDL_Surface *tela, SDL_Surface *tela_hw, SDL_Surface *janela)
{
    if (sim_escala > 1)
        sim_ampliar(tela, janela);
    else if (tela_hw) {
        SDL_BlitSurface(tela, NULL, tela_hw, NULL);
        SDL_BlitSurface(tela_hw, NULL, janela, NULL);
    }
    else
        SDL_BlitSurface(tela, NULL, janela, NULL);
    SDL_Flip(janela);
}

static void relatar(medicao_t *m, bool final)
{
    if (!m->quadros)
        return;
    double seg = (agora_us() - m->t0) / 1e6;
    double q = m->quadros;
    fprintf(stderr,
            "[perf]%s %u quadros em %.1f s (%.3f q/s): core+video %.3f ms, so video %.3f ms, flip %.3f ms, pior "
            "quadro %.3f ms, espera do audio %.3f ms, CPU %.3f ms por quadro; audio %.1f amostras/quadro\n",
            final ? " final:" : "", m->quadros, seg, q / seg, m->core_us / 1000.0 / q, m->video_us / 1000.0 / q,
            m->flip_us / 1000.0 / q, m->pior_us / 1000.0, m->espera_us / 1000.0 / q, (cpu_us() - m->cpu0) / 1000.0 / q,
            (double)(audio_quadros_core() - m->audio0) / q);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "uso: %s <core.so> <rom>\n", argv[0]);
        return 2;
    }
    const char *caminho_core = argv[1], *rom = argv[2];

    t_inicio = agora_us();
    // Video primeiro: o fundo do launcher aparece na hora, enquanto o core e a
    // ROM carregam (no aparelho, o gpSP leva mais de um segundo), em vez do
    // painel CARREGANDO do runtime.sh.
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
    sim_iniciar();
    SDL_ShowCursor(SDL_DISABLE);
    SDL_WM_SetCaption("insertMotor", NULL);
    SDL_Surface *janela = SDL_SetVideoMode(TELA_L * sim_escala, TELA_A * sim_escala, 32, SDL_HWSURFACE);
    if (!janela) {
        fprintf(stderr, "[motor] SDL_SetVideoMode: %s\n", SDL_GetError());
        return 1;
    }
    // O jogo e desenhado numa superficie de software 640x480 no formato da
    // janela. No PC com janela ampliada, sim_ampliar copia para ela. No
    // aparelho, o SDL do Miyoo gira a tela 180 graus na copia entre duas
    // superficies de hardware (MI_GFX): escrever direto no video deixava a
    // imagem de cabeca para baixo; por isso a tela pronta passa por tela_hw
    // antes do video (a mesma passagem do apresentar do insertLauncher).
    SDL_Surface *tela = SDL_CreateRGBSurface(SDL_SWSURFACE, TELA_L, TELA_A, 32, janela->format->Rmask,
                                             janela->format->Gmask, janela->format->Bmask, 0);
    SDL_Surface *tela_hw = NULL;
    if (sim_escala == 1)
        tela_hw = SDL_CreateRGBSurface(SDL_HWSURFACE, TELA_L, TELA_A, 32, 0, 0, 0, 0);
    video_iniciar(tela);
    // Pasta do launcher (INSERT_FUNDO, ou /tmp): insert_cheia liga a tela cheia
    // e insert_fundo.raw e o fundo das bordas
    const char *pasta_fundo = getenv("INSERT_FUNDO") ? getenv("INSERT_FUNDO") : "/tmp";
    char caminho[512];
    snprintf(caminho, sizeof(caminho), "%s/insert_cheia", pasta_fundo);
    video_modo(access(caminho, F_OK) == 0);
    snprintf(caminho, sizeof(caminho), "%s/insert_fundo.raw", pasta_fundo);
    video_fundo(caminho);
    video_limpar();
    apresentar(tela, tela_hw, janela);
    marca("video aberto");

    if (!core_abrir(&core, caminho_core))
        return 1;
    marca("core carregado");
    struct retro_system_info info;
    memset(&info, 0, sizeof(info));
    core.get_system_info(&info);
    fprintf(stderr, "[motor] core %s %s\n", info.library_name, info.library_version);

    ambiente_iniciar(info.library_name ? info.library_name : "core", rom);
    entrada_iniciar(amb.base, amb.core, amb.jogo);
    fprintf(stderr, "[motor] save: %s\n[motor] estado: %s\n", amb.arquivo_srm, amb.arquivo_estado);

    // Ordem do RA: environment antes do retro_init (os cores registram as
    // opcoes ali), depois os callbacks de video, audio e entrada.
    core.set_environment(ambiente_cb);
    core.set_video_refresh(video_refresh);
    core.set_audio_sample(audio_amostra);
    core.set_audio_sample_batch(audio_lote);
    core.set_input_poll(entrada_poll);
    core.set_input_state(entrada_estado);
    core.init();

    struct retro_game_info jogo = {rom, NULL, 0, NULL};
    void *dados_rom = NULL;
    if (!info.need_fullpath) {
        dados_rom = ler_arquivo(rom, &jogo.size);
        if (!dados_rom) {
            fprintf(stderr, "[motor] nao abriu a ROM %s\n", rom);
            return 1;
        }
        jogo.data = dados_rom;
    }
    if (!core.load_game(&jogo)) {
        fprintf(stderr, "[motor] o core recusou a ROM %s\n", rom);
        core.deinit();
        free(dados_rom);
        return 1;
    }
    marca("jogo carregado");
    core.get_system_av_info(&amb.av);
    core.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);

    // Como o RA: a SRAM entra ao carregar o jogo e o estado automatico logo depois.
    bool com_saves = !getenv("INSERT_SEM_SAVES");
    if (com_saves) {
        saves_carregar_sram(&core);
        if (getenv("INSERT_SEM_ESTADO")) // Ajustes > Ao abrir o jogo > Do inicio
            fprintf(stderr, "[motor] INSERT_SEM_ESTADO: abre sem carregar o estado\n");
        else
            saves_carregar_estado(&core, amb.arquivo_estado);
    }
    if (getenv("INSERT_SO_SAVES")) {
        bool ok = com_saves && saves_gravar_sram(&core) && saves_gravar_estado(&core, amb.arquivo_estado);
        core.unload_game();
        core.deinit();
        core_fechar(&core);
        ambiente_liberar();
        free(dados_rom);
        return ok ? 0 : 1;
    }
    double fps = amb.av.timing.fps > 1 ? amb.av.timing.fps : 60.0;
    fprintf(stderr, "[motor] %ux%u, %.4f q/s, audio %.0f Hz\n", amb.av.geometry.base_width,
            amb.av.geometry.base_height, fps, amb.av.timing.sample_rate);

    const char *env_quadros = getenv("INSERT_QUADROS");
    const char *captura = getenv("INSERT_CAPTURA");
    long limite_quadros = env_quadros ? atol(env_quadros) : captura ? 300
                                                                    : 0;
    roteiro = getenv("INSERT_ROTEIRO");
    bool sem_limite = getenv("INSERT_SEM_LIMITE") != NULL;

    // Som: abre depois do video (o SDL do PC precisa do SDL_Init) e antes do
    // primeiro quadro. Sem som, o ritmo volta a ser o timing.fps.
    if (sem_limite)
        fprintf(stderr, "[motor] INSERT_SEM_LIMITE: sem som\n");
    else if (getenv("INSERT_SEM_AUDIO"))
        fprintf(stderr, "[motor] INSERT_SEM_AUDIO: sem som, ritmo pelo timing.fps\n");
    else if (!audio_iniciar(amb.av.timing.sample_rate, fps))
        fprintf(stderr, "[motor] sem dispositivo de audio: ritmo pelo timing.fps\n");

    long long periodo = (long long)(1000000.0 / fps + 0.5);
    long long proximo = agora_us();
    long total = 0;
    medicao_t m, geral;
    medicao_zerar(&m);
    geral = m;
    bool sair = false;
    bool primeiro_quadro = false;

    // Sem SA_RESTART: a escrita bloqueante no audio acorda e o laco ve a flag.
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = ao_terminar;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    while (!sair && !terminar) {
        SDL_Event ev;
        sim_repetir();
        avancar_roteiro();
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                sair = true;
            if (sim_traduzir(&ev))
                continue;
            if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) &&
                entrada_tecla(ev.key.keysym.sym, ev.type == SDL_KEYDOWN)) {
#ifndef MOTOR_MIYOO
                sair = true; // PC: MENU (Esc) encerra e grava
#endif
                // Aparelho: o keymon trata o MENU ao soltar (MENU+A abre o menu rapido, MENU
                // sozinho manda SIGTERM). Sair aqui matava o combo e corria com o keymon.
            }
        }
        if (sair)
            break;

        long long t0 = agora_us();
        core.run(); // com som, bloqueia nas callbacks de audio: e o ritmo
        long long t1 = agora_us();
        long long v = video_tempo_us();
        long long espera = audio_espera_us();
        bool com_som = audio_teve_som();
        if (amb.av_mudou) { // o core trocou geometria/ritmo durante o jogo
            amb.av_mudou = false;
            if (amb.av.timing.fps > 1) {
                periodo = (long long)(1000000.0 / amb.av.timing.fps + 0.5);
                audio_ajustar(amb.av.timing.sample_rate, amb.av.timing.fps);
            }
        }
        if (video_quadro_novo()) {
            if (!primeiro_quadro) {
                primeiro_quadro = true;
                marca("primeiro quadro");
            }
            apresentar(tela, tela_hw, janela);
        }
        long long t2 = agora_us();

        medicao_t *ms[2] = {&m, &geral};
        for (int i = 0; i < 2; i++) {
            ms[i]->quadros++;
            ms[i]->core_us += t1 - t0 - espera;
            ms[i]->video_us += v;
            ms[i]->flip_us += t2 - t1;
            ms[i]->espera_us += espera;
            if (t2 - t0 - espera > ms[i]->pior_us)
                ms[i]->pior_us = t2 - t0 - espera;
        }
        if (t2 - m.t0 >= 5000000) {
            relatar(&m, false);
            audio_relatar(false);
            medicao_zerar(&m);
        }

        if (terminar)
            break;
        if (limite_quadros && ++total >= limite_quadros)
            break;
        // Com som, o quadro ja esperou o dispositivo dentro do retro_run.
        // Sem som (ou num quadro em que o core nao mandou audio), um quadro a
        // cada 1/fps. Atrasado mais de 3 quadros (core lento, aparelho
        // ocupado, SIGSTOP), recomeca a contagem em vez de correr para
        // recuperar: sem "fast-forward" involuntario.
        if (audio_ativo() && com_som)
            proximo = agora_us();
        else if (!sem_limite) {
            proximo += periodo;
            if (agora_us() - proximo > 3 * periodo)
                proximo = agora_us();
            dormir_ate(proximo);
        }
    }
    relatar(&geral, true);
    audio_relatar(true);
    audio_encerrar();

    // O RA grava a SRAM ao descarregar o jogo e o estado automatico ao sair.
    if (com_saves) {
        saves_gravar_sram(&core);
        saves_gravar_estado(&core, amb.arquivo_estado);
    }

    if (captura) {
        if (SDL_SaveBMP(janela, captura) == 0)
            fprintf(stderr, "[motor] captura em %s\n", captura);
        else
            fprintf(stderr, "[motor] captura falhou: %s\n", SDL_GetError());
    }

    core.unload_game();
    core.deinit();
    core_fechar(&core);
    ambiente_liberar();
    free(dados_rom);
    if (tela != janela)
        SDL_FreeSurface(tela);
    SDL_Quit();
    return 0;
}
