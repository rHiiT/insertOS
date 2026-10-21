#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "cartucho3d/cartucho3d.h"
#include "system/battery.h"
#include "system/settings.h"
#include "theme/config.h"
#include "theme/render/bootScreen.h"
#include "theme/resources.h"
#include "utils/file.h"
#include "utils/flags.h"
#include "utils/log.h"
#include "utils/sdl_direct_fb.h"

#define ESTADO_LAUNCHER "/mnt/SDCARD/.tmp_update/config/insertLauncher.state"

// Tema do launcher ("tema\tclaro" no estado dele); sem arquivo, escuro
static bool tema_claro(void)
{
    FILE *f = fopen(ESTADO_LAUNCHER, "r");
    char linha[STR_MAX];
    bool claro = false;
    while (f && fgets(linha, sizeof(linha), f))
        if (strncmp(linha, "tema\t", 5) == 0)
            claro = strncmp(linha + 5, "claro", 5) == 0;
    if (f)
        fclose(f);
    return claro;
}

// Imagem do insertOS dos recursos do sistema: <nome>_claro.png no tema claro.
// Sem fundo_sistema, so quando o fundo e o do sistema (um tema do Onion que
// troque a tela vale); com ele (telas sem equivalente no tema), tambem o escuro.
static SDL_Surface *carregar_fundo(const char *theme_path, const char *nome, bool claro, bool fundo_sistema)
{
    char caminho[STR_MAX * 2], extra[STR_MAX];
    snprintf(extra, sizeof(extra), "extra/%s", nome);
    if (!fundo_sistema && theme_getImagePath(theme_path, extra, caminho) != 0)
        return NULL;
    snprintf(caminho, sizeof(caminho), "%s%s%s.png", SYSTEM_RESOURCES, nome, claro ? "_claro" : "");
    return exists(caminho) ? IMG_Load(caminho) : NULL;
}

// ------------------------------------------------------- boot com o cartucho 3D
//
// "Boot" com o cartucho 3D: o fundo sem o cartucho (bootScreen_fundo.png, de
// tools/marca/gerar_marca.py) e, por cima, o cartucho sem capa girando como
// no centro da biblioteca. O runtime o chama em segundo plano; quem desenha
// em seguida (o launcher no primeiro quadro, ou o runtime antes de um jogo ou
// do desligar) manda SIGUSR1 ou SIGTERM pelo pid em BOOT_PID e espera ele
// sair. Por quadro so a area do cartucho vai para o framebuffer.

#define BOOT_PID "/tmp/boot_animado.pid"
#define BOOT_CX 320 // centro do cartucho da marca (gerar_marca.py: marca(im, 220))
#define BOOT_CY 176
#define BOOT_ALTURA 136       // px do cartucho de frente (o da marca tinha 128)
#define BOOT_SOMBRA 4         // SOMBRA_DESLOC do launcher na escala da marca
#define BOOT_VELOCIDADE 90.0  // graus por segundo, como GIRO_VELOCIDADE do launcher
#define BOOT_ACELERACAO 600.0 // ms para chegar na velocidade
#define BOOT_INCLINACAO 10.0  // balanco, como GIRO_INCLINACAO e GIRO_ROLAGEM
#define BOOT_ROLAGEM 6.0
#define BOOT_QUADRO_US 33000        // ~30 quadros por segundo
#define BOOT_TEMPO_MAX 30000        // ms: sem ninguem pedir, para de frente e sai
#define BOOT_SOMBRA_ESCURO 0x3F3F46 // zinc-700 e zinc-300: a sombra do tema do launcher
#define BOOT_SOMBRA_CLARO 0xD4D4D8

static volatile sig_atomic_t boot_parar;
static void boot_pedir_parada(int sinal)
{
    (void)sinal;
    boot_parar = 1;
}

static long long boot_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// Leva `reg` (a area `r` da tela) ao video: no aparelho, direto as paginas do
// framebuffer, girada como render(); no PC, pela tela inteira.
static void boot_apresentar(SDL_Surface *reg, SDL_Rect r)
{
    if (_render_direct_to_fb) {
        int paginas = g_display.vinfo.yres_virtual / g_display.vinfo.yres;
        for (int b = 0; b < paginas; b++)
            display_writeBuffer(b, &g_display, (uint32_t *)reg->pixels, (rect_t){r.x, r.y, r.w, r.h}, true, false);
    }
    else {
        SDL_BlitSurface(reg, NULL, screen, &r);
        render();
    }
}

// Desenha o cartucho na pose do angulo `a` sobre a area guardada do fundo.
static void boot_quadro(SDL_Surface *base, SDL_Surface *reg, SDL_Rect r, SDL_Surface *label, Uint32 sombra, double a)
{
    double rad = a * M_PI / 180;
    pose3d_t pose = {(float)a, (float)(BOOT_INCLINACAO * sin(rad)), (float)(BOOT_ROLAGEM * sin(2 * rad))};
    SDL_BlitSurface(base, &r, reg, NULL);
    int cx = BOOT_CX - r.x, cy = BOOT_CY - r.y;
    c3d_desenhar(reg, cx + BOOT_SOMBRA, cy + BOOT_SOMBRA, BOOT_ALTURA, pose, NULL, C3D_SOLIDO(sombra), NULL);
    c3d_desenhar(reg, cx, cy, BOOT_ALTURA, pose, label, 0, NULL);
    boot_apresentar(reg, r);
}

// O giro ate alguem pedir para parar (ou BOOT_TEMPO_MAX): sai na hora, no
// quadro em que estiver, porque quem pediu vai cobrir a tela inteira.
static void boot_animado(SDL_Surface *base, bool claro)
{
    FILE *f = fopen(BOOT_PID, "w");
    if (f) {
        fprintf(f, "%d\n", (int)getpid());
        fclose(f);
    }
    signal(SIGTERM, boot_pedir_parada);
    signal(SIGUSR1, boot_pedir_parada);
    signal(SIGINT, boot_pedir_parada);

    // O rebaixo do label vazio: uma cor so, esticada pela area do label
    SDL_Surface *label = SDL_CreateRGBSurface(SDL_SWSURFACE, 1, 1, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    SDL_FillRect(label, NULL, c3d_cor_sem_label());
    Uint32 sombra = claro ? BOOT_SOMBRA_CLARO : BOOT_SOMBRA_ESCURO;
    // Area que cabe o cartucho em qualquer pose, com a sombra
    int meio = BOOT_ALTURA * 4 / 5;
    SDL_Rect r = {BOOT_CX - meio, BOOT_CY - meio, 2 * meio + BOOT_SOMBRA, 2 * meio + BOOT_SOMBRA};
    SDL_Surface *reg = SDL_CreateRGBSurface(SDL_SWSURFACE, r.w, r.h, 32, screen->format->Rmask, screen->format->Gmask,
                                            screen->format->Bmask, 0);

    long long t0 = boot_ms();
    double v = BOOT_VELOCIDADE / 1000.0;
    while (!boot_parar) {
        long long t = boot_ms() - t0;
        if (t >= BOOT_TEMPO_MAX)
            break;
        double a = t < BOOT_ACELERACAO ? v * t * t / (2 * BOOT_ACELERACAO) : v * (t - BOOT_ACELERACAO / 2);
        long long antes = boot_ms();
        boot_quadro(base, reg, r, label, sombra, a);
        long long gasto = (boot_ms() - antes) * 1000;
        if (gasto < BOOT_QUADRO_US)
            usleep(BOOT_QUADRO_US - gasto);
    }
    if (!boot_parar) // ninguem pediu: termina de frente
        boot_quadro(base, reg, r, label, sombra, 0);

    SDL_FreeSurface(reg);
    SDL_FreeSurface(label);
    remove(BOOT_PID);
}

int main(int argc, char *argv[])
{
    // Boot : Loading screen
    // End_Save : Ending screen with save
    // End : Ending screen without save
    // Loading : jogo abrindo fora da biblioteca (insertOS)
    // Saving : jogo salvando ao voltar para a biblioteca (insertOS)
    // ErroArquivo : jogo nao esta no cartao (insertOS)
    // ErroJogo : jogo fechou sozinho; argv[2] = "Codigo do erro: N" (insertOS)

    init(INIT_PNG);

    if (argc > 1 && strcmp(argv[1], "clear") == 0) {
        SDL_FillRect(screen, NULL, 0);
        render();
        return EXIT_SUCCESS;
    }

    char theme_path[STR_MAX];
    theme_getPath(theme_path);

    ThemeImages background = BOOT_SCREEN;
    const char *nome_fundo = "bootScreen";
    bool fundo_sistema = false;
    bool show_battery = false;
    bool show_version = true;

    if (argc > 1 && strcmp(argv[1], "End_Save") == 0) {
        background = SCREEN_OFF_SAVE;
        nome_fundo = "Screen_Off_Save";
        show_battery = true;
    }
    else if (argc > 1 && strcmp(argv[1], "End") == 0) {
        background = SCREEN_OFF;
        nome_fundo = "Screen_Off";
        show_battery = true;
    }
    else if (argc > 1 && strcmp(argv[1], "Loading") == 0) {
        background = SCREEN_LOADING;
        nome_fundo = "Screen_Loading";
        show_version = false;
    }
    else if (argc > 1 && strcmp(argv[1], "Saving") == 0) {
        background = SCREEN_SAVING;
        nome_fundo = "Screen_Saving";
        show_version = false;
    }
    else if (argc > 1 && (strcmp(argv[1], "ErroArquivo") == 0 || strcmp(argv[1], "ErroJogo") == 0)) {
        nome_fundo = strcmp(argv[1], "ErroArquivo") == 0 ? "Erro_Arquivo" : "Erro_Jogo";
        fundo_sistema = true; // imagens so do sistema, sem equivalente no tema do Onion
        show_version = false;
    }
    else if (argc > 1 && strcmp(argv[1], "lowBat") == 0) {
        background = LOW_BAT;
        nome_fundo = "lowBat";
        if (!background) {
            show_battery = true;
        }
        show_version = false;
    }

    char message_str[STR_MAX] = "";
    if (argc > 2) {
        strncpy(message_str, argv[2], STR_MAX - 1);
    }

    TTF_Init();

    char version_str[STR_MAX] = "";
    if (show_version) {
        char *version = file_read("/mnt/SDCARD/.tmp_update/onionVersion/version.txt");
        if (strlen(version) > 0) {
            strncpy(version_str, version, STR_MAX - 1);
        }
        free(version);
    }

    bool claro = tema_claro();

    // Boot com o cartucho 3D: precisa da textura do modelo e do fundo sem o
    // cartucho; faltando um deles, fica a imagem parada de sempre.
    SDL_Surface *fundo_3d = background == BOOT_SCREEN && c3d_carregar(SYSTEM_RESOURCES)
                                ? carregar_fundo(theme_path, "bootScreen_fundo", claro, true)
                                : NULL;
    if (fundo_3d) {
        theme_renderBootScreen(screen, background, fundo_3d, claro, version_str, message_str, -1);
        SDL_FreeSurface(fundo_3d);
        SDL_Surface *base = SDL_ConvertSurface(screen, screen->format, SDL_SWSURFACE);
        render(); // o fundo na tela inteira (todas as paginas); depois, so a area do cartucho
        boot_animado(base, claro);
        SDL_FreeSurface(base);
        resources_free();
        TTF_Quit();
        deinit();
        return EXIT_SUCCESS;
    }

    SDL_Surface *fundo = claro || fundo_sistema ? carregar_fundo(theme_path, nome_fundo, claro, fundo_sistema) : NULL;
    theme_renderBootScreen(screen, background, fundo, claro, version_str, message_str,
                           show_battery ? battery_getPercentage() : -1);
    if (fundo)
        SDL_FreeSurface(fundo);

    // Blit twice, to clear the video buffer
    render();
    render();

    resources_free();

#ifndef PLATFORM_MIYOOMINI
    sleep(4); // for debugging purposes
#endif

    TTF_Quit();

    deinit();

    return EXIT_SUCCESS;
}