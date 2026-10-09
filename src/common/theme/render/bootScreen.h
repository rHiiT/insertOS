#ifndef THEME_RENDER_BOOTSCREEN_H__
#define THEME_RENDER_BOOTSCREEN_H__

#include "theme/resources.h"

#include "battery.h"
#include "header.h"

#define BOOTSCREEN_FONT "/mnt/SDCARD/.tmp_update/res/fonts/DepartureMono-Regular.otf"
#define BOOTSCREEN_ICONES "/mnt/SDCARD/.tmp_update/res/icones"

// Retangulo de canto cortado em 2 px, como a pilula do launcher.
static void _bootScreen_cortado(SDL_Surface *screen, int x, int y, int w, int h, Uint32 rgb)
{
    Uint32 c = SDL_MapRGB(screen->format, rgb >> 16, (rgb >> 8) & 0xFF, rgb & 0xFF);
    SDL_Rect a = {x + 2, y, w - 4, h};
    SDL_Rect b = {x, y + 2, w, h - 4};
    SDL_FillRect(screen, &a, c);
    SDL_FillRect(screen, &b, c);
}

// insertOS: bateria igual a do topo do launcher (desenhar_topo, tema escuro):
// pilula de contorno no canto superior direito, icone Lucide e numero em
// Departure Mono. Na tomada (500), so o icone de carregando. Devolve false
// sem o icone, e quem chama cai na bateria do tema.
static bool _bootScreen_bateria(SDL_Surface *screen, TTF_Font *font, int nivel, bool claro)
{
    // Cores do tema do launcher (tokens.h): escuro zinc-800/925, claro zinc-200/branco
    const Uint32 BORDA = claro ? 0xE4E4E7 : 0x27272A, SUPERFICIE = claro ? 0xFFFFFF : 0x0F0F11;
    bool carregando = nivel > 100;
    bool alerta = !carregando && nivel < 10; // BATERIA_ALERTA do launcher
    const char *nome = "battery-low";
    if (carregando)
        nome = "battery-charging";
    else if (alerta)
        nome = "battery-warning";
    else if (nivel >= 70)
        nome = "battery-full";
    else if (nivel >= 30)
        nome = "battery-medium";
    Uint32 cor_icone = claro ? 0x71717A : 0xA1A1AA; // zinc-500 ou zinc-400
    Uint32 cor_texto = claro ? 0x09090B : 0xFAFAFA; // zinc-950 ou zinc-50
    if (alerta)
        cor_icone = cor_texto = claro ? 0xDC2626 : 0xF87171; // vermelho-600 ou 400

    char caminho[STR_MAX];
    snprintf(caminho, sizeof(caminho), "%s/%s-24.png", BOOTSCREEN_ICONES, nome);
    SDL_Surface *icone = font && exists(caminho) ? IMG_Load(caminho) : NULL;
    if (!icone || icone->format->BytesPerPixel != 4) {
        if (icone)
            SDL_FreeSurface(icone);
        return false;
    }
    // Mascara branca pintada com a cor (o alfa fica)
    SDL_LockSurface(icone);
    for (int y = 0; y < icone->h; y++)
        for (int x = 0; x < icone->w; x++) {
            Uint8 *p = (Uint8 *)icone->pixels + y * icone->pitch + x * icone->format->BytesPerPixel;
            Uint8 r, g, b, a;
            SDL_GetRGBA(*(Uint32 *)p, icone->format, &r, &g, &b, &a);
            *(Uint32 *)p = SDL_MapRGBA(icone->format, cor_icone >> 16, (cor_icone >> 8) & 0xFF, cor_icone & 0xFF, a);
        }
    SDL_UnlockSurface(icone);

    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", nivel);
    SDL_Color c = {cor_texto >> 16, (cor_texto >> 8) & 0xFF, cor_texto & 0xFF};
    SDL_Surface *texto = carregando ? NULL : TTF_RenderUTF8_Solid(font, pct, c);

    // Medidas do launcher: MARGEM 12, TOPO_CY 26, PILULA_ALTURA 34,
    // PILULA_PADDING 12, PILULA_ESPACO 8, BORDA 2
    int w = 2 * 12 + icone->w + (texto ? 8 + texto->w : 0);
    int x = g_display.width - 12 - w, cy = 26;
    _bootScreen_cortado(screen, x, cy - 17, w, 34, BORDA);
    _bootScreen_cortado(screen, x + 2, cy - 15, w - 4, 30, SUPERFICIE);
    SDL_Rect ri = {x + 12, cy - icone->h / 2};
    SDL_BlitSurface(icone, NULL, screen, &ri);
    if (texto) {
        SDL_Rect rt = {x + 12 + icone->w + 8, cy - texto->h / 2};
        SDL_BlitSurface(texto, NULL, screen, &rt);
        SDL_FreeSurface(texto);
    }
    SDL_FreeSurface(icone);
    return true;
}

// fundo_proprio: imagem do tema claro do insertOS (NULL = a do tema, por
// background). claro escolhe as cores da bateria, da versao e da mensagem.
void theme_renderBootScreen(SDL_Surface *screen, ThemeImages background, SDL_Surface *fundo_proprio, bool claro, const char *version_str, const char *message_str, int battery_percentage)
{
    SDL_Surface *bg = fundo_proprio ? fundo_proprio : resource_getSurface(background);
    if (bg) {
        SDL_BlitSurface(bg, NULL, screen, NULL);
    }

    // insertOS: versao e mensagem na fonte e na cor do sistema (Departure
    // Mono 22 px, ZINC_400), nao nas do tema. Sem a fonte, cai na do tema.
    TTF_Font *font = exists(BOOTSCREEN_FONT) ? theme_loadFont(theme()->path, BOOTSCREEN_FONT, 22)
                                             : theme_loadFont(theme()->path, theme()->hint.font, 18 * g_scale);
    SDL_Color color = claro ? (SDL_Color){0x71, 0x71, 0x7A} : (SDL_Color){0xA1, 0xA1, 0xAA}; // zinc-500 ou 400

    if (strlen(version_str) > 0) {
        SDL_Surface *version = TTF_RenderUTF8_Blended(font, version_str, color);
        if (version) {
            SDL_Rect rect = {20.0 * g_scale, (450 * g_scale - version->h / 2)};
            SDL_BlitSurface(version, NULL, screen, &rect);
            SDL_FreeSurface(version);
        }
    }

    if (strlen(message_str) > 0) {
        SDL_Surface *message = TTF_RenderUTF8_Blended(font, message_str, color);
        if (message) {
            SDL_Rect rect = {620 * g_scale - message->w, 450 * g_scale - message->h / 2};
            SDL_BlitSurface(message, NULL, screen, &rect);
            SDL_FreeSurface(message);
        }
    }

    if (battery_percentage >= 0 && !_bootScreen_bateria(screen, font, battery_percentage, claro)) {
        theme_renderHeaderBattery(screen, battery_percentage);
    }
}

#endif // THEME_RENDER_BOOTSCREEN_H__