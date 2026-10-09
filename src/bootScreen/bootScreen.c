#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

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