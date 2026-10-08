// insertMotor: frontend libretro do insertOS (marco 1, esqueleto).
//
// Carrega um core libretro (gpSP, Gambatte, fake-08) e roda a ROM em tela
// cheia, em escala inteira e sem filtro, no ritmo do core (timing.fps).
// Sem turbo, fast-forward, rewind, hotkeys ou menu: MENU (Esc no PC)
// encerra. Audio, saves e estados chegam nos proximos marcos
// (docs/motor/levantamento.md).
//
// Uso: insertMotor <core.so> <rom>
//
// Variaveis (todas opcionais):
//   INSERT_SAVES=<pasta>     base dos saves/estados/opcoes (padrao /mnt/SDCARD/Saves/CurrentProfile)
//   INSERT_BIOS=<pasta>      pasta de sistema/BIOS do core (padrao /mnt/SDCARD/BIOS)
//   INSERT_QUADROS=N         encerra depois de N quadros (testes e medicao)
//   INSERT_CAPTURA=arq.bmp   salva a tela ao encerrar (com INSERT_QUADROS, padrao 300)
//   INSERT_SEM_LIMITE=1      nao espera o tempo do quadro (mede o maximo do core)
//   INSERT_ROTEIRO="R:30,_:10,a:5"  aperta botoes sem aparelho: <botao>:<quadros>
//                            segura o botao por N quadros e solta (_ so espera). Botoes
//                            como o roteiro do launcher: u d L R a b x y e t [ ] s (START), c (SELECT)
//   INSERT_MOTOR_DEBUG=1     mostra o log de debug do core
//   INSERT_ESCALA, INSERT_CONTROLE...: janela e controle no PC, como o
//   simulador do launcher (src/insertLauncher/simulador.h)

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL/SDL.h>

#include "ambiente.h"
#include "core.h"
#include "entrada.h"
#include "simulador.h"
#include "video.h"

static core_t core;
static unsigned long long amostras_audio; // so contadas no marco 1

// Marco 1: o audio e descartado (o marco 2 traz o driver e o controle de taxa).
static void audio_amostra(int16_t esq, int16_t dir)
{
    (void)esq;
    (void)dir;
    amostras_audio++;
}

static size_t audio_lote(const int16_t *dados, size_t quadros)
{
    (void)dados;
    amostras_audio += quadros;
    return quadros;
}

static long long agora_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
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
// dentro dele), so a conversao, e a apresentacao (flip).
typedef struct {
    unsigned quadros;
    long long core_us, video_us, flip_us, pior_us, t0;
    unsigned long long audio0;
} medicao_t;

static void relatar(medicao_t *m, bool final)
{
    if (!m->quadros)
        return;
    double seg = (agora_us() - m->t0) / 1e6;
    fprintf(stderr,
            "[perf]%s %u quadros em %.1f s (%.2f q/s): core+video %.3f ms, so video %.3f ms, flip %.3f ms, pior "
            "quadro %.3f ms; audio %.1f amostras/quadro\n",
            final ? " final:" : "", m->quadros, seg, m->quadros / seg, m->core_us / 1000.0 / m->quadros,
            m->video_us / 1000.0 / m->quadros, m->flip_us / 1000.0 / m->quadros, m->pior_us / 1000.0,
            (double)(amostras_audio - m->audio0) / m->quadros);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "uso: %s <core.so> <rom>\n", argv[0]);
        return 2;
    }
    const char *caminho_core = argv[1], *rom = argv[2];

    if (!core_abrir(&core, caminho_core))
        return 1;
    struct retro_system_info info;
    memset(&info, 0, sizeof(info));
    core.get_system_info(&info);
    fprintf(stderr, "[motor] core %s %s\n", info.library_name, info.library_version);

    ambiente_iniciar(info.library_name ? info.library_name : "core", rom);
    entrada_iniciar(amb.base, amb.core, amb.jogo);
    fprintf(stderr, "[motor] save: %s\n[motor] estado: %s (gravados a partir do marco 3)\n", amb.arquivo_srm,
            amb.arquivo_estado);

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
    core.get_system_av_info(&amb.av);
    core.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    double fps = amb.av.timing.fps > 1 ? amb.av.timing.fps : 60.0;
    fprintf(stderr, "[motor] %ux%u, %.4f q/s, audio %.0f Hz\n", amb.av.geometry.base_width,
            amb.av.geometry.base_height, fps, amb.av.timing.sample_rate);

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
    sim_iniciar();
    SDL_ShowCursor(SDL_DISABLE);
    SDL_WM_SetCaption("insertMotor", NULL);
    SDL_Surface *janela = SDL_SetVideoMode(TELA_L * sim_escala, TELA_A * sim_escala, 32, SDL_HWSURFACE);
    if (!janela) {
        fprintf(stderr, "[motor] SDL_SetVideoMode: %s\n", SDL_GetError());
        return 1;
    }
    // Com a janela ampliada (PC), o jogo vai para uma superficie 640x480 no
    // mesmo formato e sim_ampliar copia para a janela; senao, direto nela.
    SDL_Surface *tela = janela;
    if (sim_escala > 1)
        tela = SDL_CreateRGBSurface(SDL_SWSURFACE, TELA_L, TELA_A, 32, janela->format->Rmask, janela->format->Gmask,
                                    janela->format->Bmask, 0);
    video_iniciar(tela);

    const char *env_quadros = getenv("INSERT_QUADROS");
    const char *captura = getenv("INSERT_CAPTURA");
    long limite_quadros = env_quadros ? atol(env_quadros) : captura ? 300
                                                                    : 0;
    roteiro = getenv("INSERT_ROTEIRO");
    bool sem_limite = getenv("INSERT_SEM_LIMITE") != NULL;

    long long periodo = (long long)(1000000.0 / fps + 0.5);
    long long proximo = agora_us();
    long total = 0;
    medicao_t m = {0, 0, 0, 0, 0, agora_us(), 0};
    medicao_t geral = m;
    bool sair = false;

    while (!sair) {
        SDL_Event ev;
        sim_repetir();
        avancar_roteiro();
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                sair = true;
            if (sim_traduzir(&ev))
                continue;
            if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) &&
                entrada_tecla(ev.key.keysym.sym, ev.type == SDL_KEYDOWN))
                sair = true; // MENU: no marco 3 salva antes de voltar a biblioteca
        }
        if (sair)
            break;

        long long t0 = agora_us();
        core.run();
        long long t1 = agora_us();
        long long v = video_tempo_us();
        if (amb.av_mudou) { // o core trocou geometria/ritmo durante o jogo
            amb.av_mudou = false;
            if (amb.av.timing.fps > 1)
                periodo = (long long)(1000000.0 / amb.av.timing.fps + 0.5);
        }
        if (video_quadro_novo()) {
            if (sim_escala > 1)
                sim_ampliar(tela, janela);
            SDL_Flip(janela);
        }
        long long t2 = agora_us();

        medicao_t *ms[2] = {&m, &geral};
        for (int i = 0; i < 2; i++) {
            ms[i]->quadros++;
            ms[i]->core_us += t1 - t0;
            ms[i]->video_us += v;
            ms[i]->flip_us += t2 - t1;
            if (t2 - t0 > ms[i]->pior_us)
                ms[i]->pior_us = t2 - t0;
        }
        if (t2 - m.t0 >= 5000000) {
            relatar(&m, false);
            m = (medicao_t){0, 0, 0, 0, 0, t2, amostras_audio};
        }

        if (limite_quadros && ++total >= limite_quadros)
            break;
        // Ritmo do core: um quadro a cada 1/fps. Atrasado mais de 3 quadros
        // (core lento, aparelho ocupado), recomeca a contagem em vez de
        // correr para recuperar: sem "fast-forward" involuntario.
        if (!sem_limite) {
            proximo += periodo;
            if (agora_us() - proximo > 3 * periodo)
                proximo = agora_us();
            dormir_ate(proximo);
        }
    }
    relatar(&geral, true);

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
