// Prototipo do launcher do OrangeOS: carrossel horizontal de cartuchos.
//
// Escopo do prototipo: validar o visual e medir o desempenho no aparelho.
// Escaneia uma pasta unica de ROMs, separa GB/GBC/GBA/PICO-8 pela extensao,
// desenha os cartuchos com label gerado e, ao inserir, grava o comando do
// jogo e encerra (contrato do MainUI com o runtime.sh do Onion).
//
// Uso: orangeLauncher <pasta-roms> <pasta-res> <fonte.otf> [arquivo-cmd] [arquivo-estado] [lista-recentes]
//
// No aparelho, quem chama e o runtime.sh (launch_orange_launcher): o comando
// vai para /tmp/cmd_to_run.sh e o jogo entra no topo da lista de recentes
// do Onion, lida pelo GameSwitcher.

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>

#include "keymap.h"
#include "simulador.h"
#include "tokens.h"

#define MAX_JOGOS 2048
#define MAX_CAMINHO 512
#define MAX_NOME 128
#define JANELA_CACHE 7 // foco, 2 vizinhos visiveis e 2 de folga de cada lado

typedef enum { SIS_GB,
               SIS_GBC,
               SIS_GBA,
               SIS_PICO8,
               NUM_SISTEMAS } sistema_t;

typedef struct {
    const char *chave;
    const char *rotulo;
    const char *emu; // pasta do emulador no SD do Onion
    Uint32 cor;
} sistema_info_t;

static const sistema_info_t SISTEMAS[NUM_SISTEMAS] = {
    {"gb", "GB", "GB", COR_SYS_GB},
    {"gbc", "GBC", "GBC", COR_SYS_GBC},
    {"gba", "GBA", "GBA", COR_SYS_GBA},
    {"pico8", "PICO-8", "PICO", COR_SYS_PICO8},
};

typedef struct {
    char caminho[MAX_CAMINHO];
    char nome[MAX_NOME];
    sistema_t sistema;
} jogo_t;

typedef struct {
    SDL_Surface *foco, *foco_sombra, *vizinho;
    SDL_Rect label_foco, label_vizinho;
} molde_t;

typedef struct {
    int indice; // indice global em `jogos`, -1 se livre
    SDL_Surface *foco, *vizinho;
} cache_t;

static jogo_t jogos[MAX_JOGOS];
static int num_jogos;
// indices de `jogos` por sistema, em ordem alfabetica
static int pilha[NUM_SISTEMAS][MAX_JOGOS];
static int tam_pilha[NUM_SISTEMAS];
static int foco_pilha[NUM_SISTEMAS];

static molde_t moldes[NUM_SISTEMAS];
static cache_t cache[NUM_SISTEMAS][JANELA_CACHE];
static TTF_Font *fonte_body, *fonte_title, *fonte_display;
static SDL_Surface *video, *screen;

static const Uint32 PALETA_LABEL[] = {
    0xC83C2E,
    0xE89A1E,
    0x2E8B57,
    0x246BB8,
    0x7A3EA8,
    0xD95D8C,
    0x1E9A9A,
    0xEED89E,
};
#define NUM_PALETA_LABEL (sizeof(PALETA_LABEL) / sizeof(PALETA_LABEL[0]))

// ---------------------------------------------------------------- utilidades

static SDL_Color cor_sdl(Uint32 rgb)
{
    SDL_Color c = {(rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 0};
    return c;
}

static Uint32 mapear(SDL_Surface *s, Uint32 rgb)
{
    return SDL_MapRGBA(s->format, (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
}

static Uint32 crc32(const char *s)
{
    Uint32 crc = 0xFFFFFFFF;
    for (; *s; s++) {
        crc ^= (unsigned char)*s;
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

// Mesma regra da referencia em tools/preview.py: hash do nome escolhe a cor.
static Uint32 cor_label(const char *nome)
{
    return PALETA_LABEL[crc32(nome) % NUM_PALETA_LABEL];
}

static bool label_claro(Uint32 rgb)
{
    double c[3] = {((rgb >> 16) & 0xFF) / 255.0, ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0};
    for (int i = 0; i < 3; i++)
        c[i] = c[i] <= 0.04045 ? c[i] / 12.92 : pow((c[i] + 0.055) / 1.055, 2.4);
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2] > 0.18;
}

static double ease_out(double t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
static double ease_in(double t) { return t * t * t; }
static double ease_in_out(double t) { return t < 0.5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2; }

// ------------------------------------------------------------------- texto

static void texto(TTF_Font *f, const char *s, Uint32 rgb, int x, int y, bool centralizado)
{
    if (!*s)
        return;
    // Solid: sem antisserrilhado, casa com a fonte pixel e e o render mais barato
    SDL_Surface *t = TTF_RenderUTF8_Solid(f, s, cor_sdl(rgb));
    if (!t)
        return;
    SDL_Rect r = {centralizado ? x - t->w / 2 : x, y - t->h / 2, 0, 0};
    SDL_BlitSurface(t, NULL, screen, &r);
    SDL_FreeSurface(t);
}

static int largura_texto(TTF_Font *f, const char *s)
{
    int w = 0, h = 0;
    TTF_SizeUTF8(f, s, &w, &h);
    return w;
}

// Quebra `s` em ate `max` linhas de largura `w`; a ultima ganha reticencias.
static int quebrar(TTF_Font *f, const char *s, int w, char linhas[][MAX_NOME], int max)
{
    char copia[MAX_NOME];
    snprintf(copia, sizeof(copia), "%s", s);
    int n = 0;
    linhas[0][0] = '\0';
    for (char *p = strtok(copia, " "); p; p = strtok(NULL, " ")) {
        char teste[MAX_NOME * 2];
        snprintf(teste, sizeof(teste), "%s%s%s", linhas[n], linhas[n][0] ? " " : "", p);
        if (largura_texto(f, teste) <= w || !linhas[n][0]) {
            // cabe: `teste` nunca passa do tamanho de `copia` (MAX_NOME)
            size_t len = strnlen(teste, MAX_NOME - 1);
            memcpy(linhas[n], teste, len);
            linhas[n][len] = '\0';
            continue;
        }
        if (n + 1 == max) {
            size_t len = strlen(linhas[n]);
            while (len > 0 && largura_texto(f, linhas[n]) + largura_texto(f, "…") > w)
                linhas[n][--len] = '\0';
            strncat(linhas[n], "…", MAX_NOME - len - 1);
            return n + 1;
        }
        snprintf(linhas[++n], MAX_NOME, "%s", p);
    }
    return n + 1;
}

// -------------------------------------------------------------------- scan

static int sistema_por_extensao(const char *nome)
{
    size_t n = strlen(nome);
    // `.p8.png` e extensao dupla: `.png` sozinho nao e jogo
    if (n > 7 && strcasecmp(nome + n - 7, ".p8.png") == 0)
        return SIS_PICO8;
    const char *ext = strrchr(nome, '.');
    if (!ext)
        return -1;
    if (strcasecmp(ext, ".gb") == 0)
        return SIS_GB;
    if (strcasecmp(ext, ".gbc") == 0)
        return SIS_GBC;
    if (strcasecmp(ext, ".gba") == 0)
        return SIS_GBA;
    if (strcasecmp(ext, ".p8") == 0)
        return SIS_PICO8;
    return -1;
}

// Nome limpo provisorio: sem extensao, sem tags "(USA)" / "[!]", "_" vira espaco.
// A versao final deve usar o libgamename do Onion.
static void nome_limpo(const char *arquivo, char *saida)
{
    snprintf(saida, MAX_NOME, "%.*s", MAX_NOME - 1, arquivo); // nome longo e cortado de proposito
    char *p = strstr(saida, ".p8.png");
    if (!p)
        p = strrchr(saida, '.');
    if (p)
        *p = '\0';
    for (char *c = saida; *c; c++) {
        if (*c == '(' || *c == '[') {
            *c = '\0';
            break;
        }
        if (*c == '_')
            *c = ' ';
    }
    size_t n = strlen(saida);
    while (n > 0 && isspace((unsigned char)saida[n - 1]))
        saida[--n] = '\0';
}

static void escanear(const char *pasta, int profundidade)
{
    DIR *d = opendir(pasta);
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d)) && num_jogos < MAX_JOGOS) {
        if (e->d_name[0] == '.')
            continue;
        char caminho[MAX_CAMINHO];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        struct stat st;
        if (stat(caminho, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (profundidade > 0)
                escanear(caminho, profundidade - 1);
            continue;
        }
        int s = sistema_por_extensao(e->d_name);
        if (s < 0)
            continue;
        jogo_t *j = &jogos[num_jogos++];
        snprintf(j->caminho, sizeof(j->caminho), "%s", caminho);
        nome_limpo(e->d_name, j->nome);
        j->sistema = s;
    }
    closedir(d);
}

static int comparar_nome(const void *a, const void *b)
{
    return strcasecmp(jogos[*(const int *)a].nome, jogos[*(const int *)b].nome);
}

static void montar_pilhas(void)
{
    for (int i = 0; i < num_jogos; i++) {
        sistema_t s = jogos[i].sistema;
        pilha[s][tam_pilha[s]++] = i;
    }
    for (int s = 0; s < NUM_SISTEMAS; s++)
        qsort(pilha[s], tam_pilha[s], sizeof(int), comparar_nome);
}

// ------------------------------------------------------------------ estado

// Formato: primeira linha = chave do sistema; demais = "<chave>\t<caminho>"
// e "tema\t<escuro|claro>".
static int carregar_estado(const char *arquivo)
{
    int sistema = -1;
    FILE *f = arquivo ? fopen(arquivo, "r") : NULL;
    if (!f)
        return sistema;
    char linha[MAX_CAMINHO + 16];
    bool primeira = true;
    while (fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\n")] = '\0';
        char *tab = strchr(linha, '\t');
        if (tab && strncmp(linha, "tema\t", 5) == 0) {
            tema = strcmp(tab + 1, TEMA_CLARO.chave) == 0 ? &TEMA_CLARO : &TEMA_ESCURO;
            continue;
        }
        for (int s = 0; s < NUM_SISTEMAS; s++) {
            if (primeira && !tab && strcmp(linha, SISTEMAS[s].chave) == 0)
                sistema = s;
            if (!tab || strncmp(linha, SISTEMAS[s].chave, tab - linha) != 0 ||
                strlen(SISTEMAS[s].chave) != (size_t)(tab - linha))
                continue;
            for (int k = 0; k < tam_pilha[s]; k++)
                if (strcmp(jogos[pilha[s][k]].caminho, tab + 1) == 0)
                    foco_pilha[s] = k;
        }
        primeira = false;
    }
    fclose(f);
    return sistema;
}

static void salvar_estado(const char *arquivo, int sistema)
{
    FILE *f = arquivo ? fopen(arquivo, "w") : NULL;
    if (!f)
        return;
    fprintf(f, "%s\n", SISTEMAS[sistema].chave);
    fprintf(f, "tema\t%s\n", tema->chave);
    for (int s = 0; s < NUM_SISTEMAS; s++)
        if (tam_pilha[s] > 0)
            fprintf(f, "%s\t%s\n", SISTEMAS[s].chave, jogos[pilha[s][foco_pilha[s]]].caminho);
    fclose(f);
}

// ------------------------------------------------------------------ moldes

static SDL_Surface *carregar_png(const char *res, const char *nome)
{
    char caminho[MAX_CAMINHO];
    snprintf(caminho, sizeof(caminho), "%s/%s", res, nome);
    SDL_Surface *bruta = IMG_Load(caminho);
    if (!bruta) {
        fprintf(stderr, "erro: nao abriu %s\n", caminho);
        exit(1);
    }
    SDL_Surface *s = SDL_DisplayFormatAlpha(bruta);
    SDL_FreeSurface(bruta);
    return s;
}

static SDL_Surface *copiar(SDL_Surface *s)
{
    return SDL_ConvertSurface(s, s->format, s->flags);
}

// Mistura o RGB com `rgb` no `peso` dado (1 = cor solida), mantendo o alfa.
// Usado uma vez por cartucho, nunca por quadro: o resultado fica no cache.
static void tingir(SDL_Surface *s, Uint32 rgb, double peso)
{
    double r2 = (rgb >> 16) & 0xFF, g2 = (rgb >> 8) & 0xFF, b2 = rgb & 0xFF;
    SDL_LockSurface(s);
    for (int y = 0; y < s->h; y++) {
        Uint32 *px = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch);
        for (int x = 0; x < s->w; x++) {
            Uint8 r, g, b, a;
            SDL_GetRGBA(px[x], s->format, &r, &g, &b, &a);
            px[x] = SDL_MapRGBA(s->format, r + (r2 - r) * peso, g + (g2 - g) * peso, b + (b2 - b) * peso, a);
        }
    }
    SDL_UnlockSurface(s);
}

// Retangulos do label, iguais a res/cartuchos.json (gerado por tools/gerar_cartuchos.py).
static void carregar_moldes(const char *res)
{
    static const SDL_Rect LABEL_FOCO[NUM_SISTEMAS] = {
        {21, 33, 126, 120}, {21, 42, 126, 120}, {15, 30, 144, 72}, {12, 15, 129, 129}};
    static const SDL_Rect LABEL_VIZINHO[NUM_SISTEMAS] = {
        {14, 22, 84, 80}, {14, 28, 84, 80}, {10, 20, 96, 48}, {8, 10, 86, 86}};
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        char nome[64];
        snprintf(nome, sizeof(nome), "cartucho-%s.png", SISTEMAS[s].chave);
        moldes[s].foco = carregar_png(res, nome);
        snprintf(nome, sizeof(nome), "cartucho-%s-vizinho.png", SISTEMAS[s].chave);
        moldes[s].vizinho = carregar_png(res, nome);
        moldes[s].foco_sombra = NULL; // feita em aplicar_tema: depende da cor do tema
        moldes[s].label_foco = LABEL_FOCO[s];
        moldes[s].label_vizinho = LABEL_VIZINHO[s];
    }
}

static SDL_Surface *compor_foco(sistema_t s, const char *nome)
{
    molde_t *m = &moldes[s];
    SDL_Surface *c = copiar(m->foco);
    SDL_Rect lb = m->label_foco;
    Uint32 fundo = cor_label(nome);
    SDL_FillRect(c, &lb, mapear(c, fundo));
    Uint32 cor_texto = label_claro(fundo) ? COR_LABEL_TEXTO_ESCURO : COR_LABEL_TEXTO_CLARO;

    char linhas[6][MAX_NOME];
    int max = (lb.h - 12) / TIPO_BODY;
    int n = quebrar(fonte_body, nome, lb.w - 12, linhas, max > 6 ? 6 : max);
    int y = lb.y + (lb.h - n * TIPO_BODY) / 2 + TIPO_BODY / 2;
    for (int i = 0; i < n; i++, y += TIPO_BODY) {
        SDL_Surface *t = TTF_RenderUTF8_Solid(fonte_body, linhas[i], cor_sdl(cor_texto));
        if (!t)
            continue;
        SDL_Rect r = {lb.x + (lb.w - t->w) / 2, y - t->h / 2, 0, 0};
        SDL_BlitSurface(t, NULL, c, &r);
        SDL_FreeSurface(t);
    }
    return c;
}

static SDL_Surface *compor_vizinho(sistema_t s, const char *nome)
{
    molde_t *m = &moldes[s];
    SDL_Surface *c = copiar(m->vizinho);
    SDL_FillRect(c, &m->label_vizinho, mapear(c, cor_label(nome)));
    tingir(c, COR_FUNDO, VIZINHO_MISTURA);
    return c;
}

// Cache em janela: so os cartuchos perto do foco ficam em memoria.
static cache_t *obter(sistema_t s, int pos)
{
    int idx = pilha[s][pos];
    cache_t *livre = NULL;
    int pior = -1;
    for (int i = 0; i < JANELA_CACHE; i++) {
        cache_t *c = &cache[s][i];
        if (c->indice == idx)
            return c;
        int dist = c->indice < 0 ? 1 << 30 : abs(c->indice - idx);
        if (dist > pior) {
            pior = dist;
            livre = c;
        }
    }
    if (livre->foco)
        SDL_FreeSurface(livre->foco);
    if (livre->vizinho)
        SDL_FreeSurface(livre->vizinho);
    livre->indice = idx;
    livre->foco = compor_foco(s, jogos[idx].nome);
    livre->vizinho = compor_vizinho(s, jogos[idx].nome);
    return livre;
}

// ----------------------------------------------------------------- icones

// Icones do Lucide (res/icones, gerados por tools/gerar_icones.py): mascaras
// brancas pintadas com a cor do token na hora. A versao pintada fica guardada
// e so e refeita quando a cor muda (troca de tema).
typedef enum {
    IC_SOL,
    IC_LUA,
    IC_BATERIA_CHEIA,
    IC_BATERIA_MEDIA,
    IC_BATERIA_BAIXA,
    IC_BATERIA_ALERTA,
    IC_PASTA,
    NUM_ICONES
} icone_t;

static const char *ICONE_ARQUIVO[NUM_ICONES] = {
    "icones/sun-24.png",
    "icones/moon-24.png",
    "icones/battery-full-24.png",
    "icones/battery-medium-24.png",
    "icones/battery-low-24.png",
    "icones/battery-warning-24.png",
    "icones/folder-open-48.png",
};
static SDL_Surface *icone_mascara[NUM_ICONES], *icone_pintado[NUM_ICONES];
static Uint32 icone_cor[NUM_ICONES];

static void carregar_icones(const char *res)
{
    for (int i = 0; i < NUM_ICONES; i++)
        icone_mascara[i] = carregar_png(res, ICONE_ARQUIVO[i]);
}

static void desenhar_icone(icone_t i, int cx, int cy, Uint32 cor)
{
    if (!icone_pintado[i] || icone_cor[i] != cor) {
        if (icone_pintado[i])
            SDL_FreeSurface(icone_pintado[i]);
        icone_pintado[i] = copiar(icone_mascara[i]);
        tingir(icone_pintado[i], cor, 1);
        icone_cor[i] = cor;
    }
    SDL_Rect r = {cx - icone_pintado[i]->w / 2, cy - icone_pintado[i]->h / 2, 0, 0};
    SDL_BlitSurface(icone_pintado[i], NULL, screen, &r);
}

// --------------------------------------------------------------- bateria

// Nivel de 0 a 100, ou -1 sem informacao. No aparelho vem do batmon do Onion
// (/tmp/percBat). ORANGE_BATERIA aceita um numero (simulador) ou outro arquivo.
// Relido no maximo a cada BATERIA_RELEITURA ms: a barra e desenhada a cada quadro.
static int ler_bateria(void)
{
    static int nivel = -1;
    static Uint32 lido_em = 0;
    if (lido_em && SDL_GetTicks() - lido_em < BATERIA_RELEITURA)
        return nivel;
    lido_em = SDL_GetTicks() | 1;
    const char *fonte = getenv("ORANGE_BATERIA");
    if (fonte && isdigit((unsigned char)fonte[0])) {
        nivel = atoi(fonte);
        return nivel = nivel > 100 ? 100 : nivel;
    }
    FILE *f = fopen(fonte ? fonte : "/tmp/percBat", "r");
    nivel = -1;
    if (f) {
        if (fscanf(f, "%d", &nivel) != 1 || nivel < 0)
            nivel = -1;
        else if (nivel > 100)
            nivel = 100;
        fclose(f);
    }
    return nivel;
}

// Troca o tema e refaz o que guarda cor do tema: a sombra dos moldes e os
// cartuchos compostos no cache (os vizinhos se misturam com o fundo).
static void aplicar_tema(const tema_t *novo)
{
    tema = novo;
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        if (moldes[s].foco_sombra)
            SDL_FreeSurface(moldes[s].foco_sombra);
        moldes[s].foco_sombra = copiar(moldes[s].foco);
        tingir(moldes[s].foco_sombra, COR_SOMBRA, 1);
        for (int i = 0; i < JANELA_CACHE; i++) {
            cache_t *c = &cache[s][i];
            if (c->foco)
                SDL_FreeSurface(c->foco);
            if (c->vizinho)
                SDL_FreeSurface(c->vizinho);
            c->foco = c->vizinho = NULL;
            c->indice = -1;
        }
    }
}

// ------------------------------------------------------------------ render

static void blit_centro(SDL_Surface *s, int cx, int cy)
{
    SDL_Rect r = {cx - s->w / 2, cy - s->h / 2, 0, 0};
    SDL_BlitSurface(s, NULL, screen, &r);
}

static int proximo_sistema(int atual, int dir)
{
    for (int k = 1; k <= NUM_SISTEMAS; k++) {
        int s = (atual + dir * k + NUM_SISTEMAS * 2) % NUM_SISTEMAS;
        if (tam_pilha[s] > 0)
            return s;
    }
    return atual;
}

static void desenhar_abas(int sistema)
{
    SDL_Rect barra = {0, 0, 640, BARRA_TOPO};
    SDL_FillRect(screen, &barra, mapear(screen, COR_SUPERFICIE));
    SDL_Rect borda = {0, BARRA_TOPO - BORDA, 640, BORDA};
    SDL_FillRect(screen, &borda, mapear(screen, COR_BORDA));
    texto(fonte_body, "L1", COR_TEXTO_DESABILITADO, ESPACO_4, BARRA_TOPO / 2, false);
    int x_r1 = 640 - ESPACO_4 - largura_texto(fonte_body, "R1");
    texto(fonte_body, "R1", COR_TEXTO_DESABILITADO, x_r1, BARRA_TOPO / 2, false);

    // Bateria: icone + numero; abaixo do limite, cor de perigo (nunca so a cor)
    int nivel = ler_bateria();
    if (nivel >= 0) {
        char pct[16];
        snprintf(pct, sizeof(pct), "%d%%", nivel);
        bool alerta = nivel < BATERIA_ALERTA;
        Uint32 cor = alerta ? COR_PERIGO : COR_TEXTO_SECUNDARIO;
        int x_pct = x_r1 - ESPACO_4 - largura_texto(fonte_body, pct);
        texto(fonte_body, pct, cor, x_pct, BARRA_TOPO / 2, false);
        icone_t ic = alerta ? IC_BATERIA_ALERTA : nivel >= 70 ? IC_BATERIA_CHEIA
                                              : nivel >= 30   ? IC_BATERIA_MEDIA
                                                              : IC_BATERIA_BAIXA;
        desenhar_icone(ic, x_pct - ESPACO_1 - 12, BARRA_TOPO / 2, cor);
    }
    // Abas centralizadas: soma a largura das visiveis (sistema sem jogos some)
    int total = 0, visiveis = 0;
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        if (tam_pilha[s] == 0)
            continue;
        total += largura_texto(fonte_body, SISTEMAS[s].rotulo);
        visiveis++;
    }
    total += (visiveis - 1) * ESPACO_8;
    int x = (640 - total) / 2;
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        if (tam_pilha[s] == 0)
            continue;
        int w = largura_texto(fonte_body, SISTEMAS[s].rotulo);
        texto(fonte_body, SISTEMAS[s].rotulo, s == sistema ? COR_TEXTO : COR_TEXTO_SECUNDARIO, x, BARRA_TOPO / 2,
              false);
        if (s == sistema) {
            SDL_Rect sub = {x - ESPACO_1, BARRA_TOPO - 4, w + ESPACO_2, 4};
            SDL_FillRect(screen, &sub, mapear(screen, SISTEMAS[s].cor));
        }
        x += w + ESPACO_8;
    }
}

// Tecla na legenda: acao principal preenchida, secundaria so com contorno.
// Devolve o x logo depois do texto.
static int legenda_botao(int x, int cy, const char *tecla, const char *rotulo, bool principal)
{
    SDL_Rect b = {x, cy - 12, 24, 24};
    SDL_FillRect(screen, &b, mapear(screen, principal ? COR_ACAO : COR_TEXTO_SECUNDARIO));
    if (!principal) {
        SDL_Rect miolo = {b.x + BORDA, b.y + BORDA, 24 - 2 * BORDA, 24 - 2 * BORDA};
        SDL_FillRect(screen, &miolo, mapear(screen, COR_SUPERFICIE));
    }
    texto(fonte_body, tecla, principal ? COR_ACAO_TEXTO : COR_TEXTO_SECUNDARIO, x + 12, cy, true);
    texto(fonte_body, rotulo, COR_TEXTO, x + 24 + ESPACO_2, cy, false);
    return x + 24 + ESPACO_2 + largura_texto(fonte_body, rotulo);
}

static void desenhar_legenda(void)
{
    SDL_Rect barra = {0, 480 - BARRA_BASE, 640, BARRA_BASE};
    SDL_FillRect(screen, &barra, mapear(screen, COR_SUPERFICIE));
    SDL_Rect borda = {0, 480 - BARRA_BASE, 640, BORDA};
    SDL_FillRect(screen, &borda, mapear(screen, COR_BORDA));
    int cy = 480 - BARRA_BASE / 2;
    legenda_botao(ESPACO_4, cy, "A", "Jogar", true);
    int x_ajustes = 640 - ESPACO_4 - largura_texto(fonte_body, "Ajustes") - ESPACO_2 - 24;
    legenda_botao(x_ajustes, cy, "X", "Ajustes", false);
}

// `pos` e a posicao animada (fracionaria) do carrossel; `dx`/`dy` deslocam
// a pilha inteira na troca de sistema e na insercao.
static void desenhar_pilha(int s, double pos, int dx, int dy_foco)
{
    int foco = (int)floor(pos + 0.5);
    for (int k = foco - 2; k <= foco + 2; k++) {
        if (k < 0 || k >= tam_pilha[s])
            continue;
        int cx = 320 + (int)((k - pos) * CARROSSEL_PASSO) + dx;
        if (cx < -200 || cx > 840)
            continue;
        cache_t *c = obter(s, k);
        if (k == foco) {
            SDL_Rect sombra = {cx - c->foco->w / 2 + SOMBRA_DESLOC, CARTUCHO_CY - c->foco->h / 2 + SOMBRA_DESLOC + dy_foco,
                               0, 0};
            SDL_BlitSurface(moldes[s].foco_sombra, NULL, screen, &sombra);
            blit_centro(c->foco, cx, CARTUCHO_CY + dy_foco);
        }
        else
            blit_centro(c->vizinho, cx, CARTUCHO_CY);
    }
}

static void desenhar_titulo(int s, int dx)
{
    if (tam_pilha[s] == 0)
        return;
    char linhas[2][MAX_NOME];
    int n = quebrar(fonte_title, jogos[pilha[s][foco_pilha[s]]].nome, 640 - 2 * ESPACO_4, linhas, 2);
    int y = TITULO_Y;
    for (int i = 0; i < n; i++, y += TITULO_ENTRELINHA)
        texto(fonte_title, linhas[i], COR_TEXTO, 320 + dx, y, true);
    char contagem[32];
    snprintf(contagem, sizeof(contagem), "%d / %d", foco_pilha[s] + 1, tam_pilha[s]);
    texto(fonte_body, contagem, COR_TEXTO_SECUNDARIO, 320 + dx, y + 4, true);
}

static void desenhar_vazio(void)
{
    SDL_FillRect(screen, NULL, mapear(screen, COR_FUNDO));
    desenhar_icone(IC_PASTA, 320, 170, COR_TEXTO_SECUNDARIO);
    texto(fonte_body, "Copie seus jogos para a pasta", COR_TEXTO, 320, 230, true);
    texto(fonte_body, "Roms do cartão SD e reinicie.", COR_TEXTO, 320, 260, true);
}

// Ajustes: lista de itens com valor; por enquanto so o tema.
typedef enum { AJ_TEMA,
               NUM_AJUSTES } ajuste_t;
static const char *AJUSTES_ROTULO[NUM_AJUSTES] = {"Tema"};

static void desenhar_ajustes(int selecionado)
{
    SDL_FillRect(screen, NULL, mapear(screen, COR_FUNDO));
    SDL_Rect barra = {0, 0, 640, BARRA_TOPO};
    SDL_FillRect(screen, &barra, mapear(screen, COR_SUPERFICIE));
    SDL_Rect borda = {0, BARRA_TOPO - BORDA, 640, BORDA};
    SDL_FillRect(screen, &borda, mapear(screen, COR_BORDA));
    texto(fonte_body, "Ajustes", COR_TEXTO, 320, BARRA_TOPO / 2, true);

    for (int i = 0; i < NUM_AJUSTES; i++) {
        int y = BARRA_TOPO + ESPACO_4 + i * AJUSTES_LINHA;
        int cy = y + AJUSTES_LINHA / 2;
        if (i == selecionado) {
            SDL_Rect linha = {ESPACO_4, y, 640 - 2 * ESPACO_4, AJUSTES_LINHA};
            SDL_FillRect(screen, &linha, mapear(screen, COR_DESTAQUE));
        }
        desenhar_icone(tema == &TEMA_ESCURO ? IC_LUA : IC_SOL, ESPACO_8 + 12, cy, COR_TEXTO);
        texto(fonte_body, AJUSTES_ROTULO[i], COR_TEXTO, ESPACO_8 + 24 + ESPACO_2, cy, false);
        char valor[64];
        snprintf(valor, sizeof(valor), "< %s >", tema->rotulo);
        texto(fonte_body, valor, i == selecionado ? COR_TEXTO : COR_TEXTO_SECUNDARIO,
              640 - ESPACO_8 - largura_texto(fonte_body, valor), cy, false);
    }

    SDL_Rect base = {0, 480 - BARRA_BASE, 640, BARRA_BASE};
    SDL_FillRect(screen, &base, mapear(screen, COR_SUPERFICIE));
    SDL_Rect borda_base = {0, 480 - BARRA_BASE, 640, BORDA};
    SDL_FillRect(screen, &borda_base, mapear(screen, COR_BORDA));
    int cy = 480 - BARRA_BASE / 2;
    legenda_botao(ESPACO_4, cy, "A", "Alterar", true);
    int x_voltar = 640 - ESPACO_4 - largura_texto(fonte_body, "Voltar") - ESPACO_2 - 24;
    legenda_botao(x_voltar, cy, "B", "Voltar", false);
}

static void apresentar(void)
{
    if (sim_escala > 1)
        sim_ampliar(screen, video);
    else
        SDL_BlitSurface(screen, NULL, video, NULL);
    SDL_Flip(video);
}

// --------------------------------------------------------------- recentes

// Escreve `s` como string JSON (com aspas) em `out`, de tamanho `n`.
static void json_string(char *out, size_t n, const char *s)
{
    size_t k = 0;
    out[k++] = '"';
    for (; *s && k + 8 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            out[k++] = '\\';
            out[k++] = c;
        }
        else if (c < 0x20)
            k += snprintf(out + k, n - k, "\\u%04x", c);
        else
            out[k++] = c;
    }
    out[k++] = '"';
    out[k] = '\0';
}

// A lista do Onion tem um JSON por linha, o mais recente primeiro
// (remove_last_recent_entry.sh apaga a linha 1). Grava num temporario e
// renomeia, para nao deixar a lista pela metade se a energia cair.
static void registrar_recente(const char *arquivo, const char *nome, const char *rom, const char *launch)
{
    if (!arquivo)
        return;
    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", arquivo);
    FILE *out = fopen(tmp, "w");
    if (!out)
        return;
    // `j_rom` tambem e a agulha da deduplicacao: escapado como na linha e
    // entre aspas, para "Tetris.gb" nao casar com "Tetris.gbc".
    char j_nome[MAX_NOME * 2 + 8], j_rom[MAX_CAMINHO * 2 + 8], j_launch[MAX_CAMINHO * 2 + 8];
    json_string(j_nome, sizeof(j_nome), nome);
    json_string(j_rom, sizeof(j_rom), rom);
    json_string(j_launch, sizeof(j_launch), launch);
    fprintf(out, "{\"label\":%s,\"rompath\":%s,\"imgpath\":\"\",\"launch\":%s,\"type\":5}\n", j_nome, j_rom, j_launch);
    const char *agulha = j_rom;
    FILE *in = fopen(arquivo, "r");
    if (in) {
        char linha[MAX_CAMINHO * 4];
        while (fgets(linha, sizeof(linha), in))
            if (!strstr(linha, agulha)) // o jogo sobe para o topo em vez de duplicar
                fputs(linha, out);
        fclose(in);
    }
    fclose(out);
    rename(tmp, arquivo);
}

// -------------------------------------------------------------------- main

typedef enum { ANIM_NENHUMA,
               ANIM_CARROSSEL,
               ANIM_SISTEMA,
               ANIM_INSERIR } anim_t;

// Modo de verificacao sem aparelho: ORANGE_ROTEIRO="RRtl" injeta botoes
// (L/R direcional, e/t L1/R1, [/] L2/R2, a A, b B, x X, u/d cima/baixo, M/m MENU apertado/solto) um por vez, esperando cada
// animacao terminar; ORANGE_CAPTURA=arquivo.bmp salva a tela final e encerra.
static SDLKey tecla_roteiro(char c)
{
    switch (c) {
    case 'L':
        return BTN_LEFT;
    case 'R':
        return BTN_RIGHT;
    case 'e':
        return BTN_L1;
    case 't':
        return BTN_R1;
    case '[':
        return BTN_L2;
    case ']':
        return BTN_R2;
    case 'a':
        return BTN_A;
    case 'b':
        return BTN_B;
    case 'x':
        return BTN_X;
    case 'u':
        return BTN_UP;
    case 'd':
        return BTN_DOWN;
    default:
        return SDLK_UNKNOWN;
    }
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "uso: %s <pasta-roms> <pasta-res> <fonte.otf> [arquivo-cmd] [arquivo-estado] [lista-recentes]\n",
                argv[0]);
        return 2;
    }
    const char *arq_cmd = argc > 4 ? argv[4] : NULL;
    const char *arq_estado = argc > 5 ? argv[5] : NULL;
    const char *arq_recentes = argc > 6 ? argv[6] : NULL;
    Uint32 t_inicio = SDL_GetTicks();

    SDL_Init(SDL_INIT_VIDEO);
    sim_iniciar();
    SDL_ShowCursor(SDL_DISABLE);
    SDL_EnableKeyRepeat(300, 50);
    TTF_Init();
    SDL_WM_SetCaption("OrangeOS", NULL);
    video = SDL_SetVideoMode(640 * sim_escala, 480 * sim_escala, 32, SDL_HWSURFACE);
    if (sim_escala > 1) // mesmo formato de pixel da janela: a ampliacao copia direto
        screen = SDL_CreateRGBSurface(SDL_SWSURFACE, 640, 480, 32, video->format->Rmask, video->format->Gmask,
                                      video->format->Bmask, 0);
    else
        screen = SDL_CreateRGBSurface(SDL_HWSURFACE, 640, 480, 32, 0, 0, 0, 0);

    fonte_body = TTF_OpenFont(argv[3], TIPO_BODY);
    fonte_title = TTF_OpenFont(argv[3], TIPO_TITLE);
    fonte_display = TTF_OpenFont(argv[3], TIPO_DISPLAY);
    if (!fonte_body || !fonte_title || !fonte_display) {
        fprintf(stderr, "erro: fonte %s\n", argv[3]);
        return 1;
    }
    for (int s = 0; s < NUM_SISTEMAS; s++)
        for (int i = 0; i < JANELA_CACHE; i++)
            cache[s][i].indice = -1;

    escanear(argv[1], 2);
    montar_pilhas();
    carregar_moldes(argv[2]);
    carregar_icones(argv[2]);

    int sistema = carregar_estado(arq_estado);
    aplicar_tema(tema); // o estado pode ter trazido o tema claro
    if (sistema < 0 || tam_pilha[sistema] == 0)
        sistema = proximo_sistema(NUM_SISTEMAS - 1, 1);
    bool vazio = num_jogos == 0;

    anim_t anim = ANIM_NENHUMA;
    Uint32 anim_t0 = 0, anim_dur = 0, letra_ate = 0;
    // A letra do salto precisa de um quadro final sem ela antes do launcher
    // dormir; sem isso o ultimo quadro (com a letra) ficava na tela.
    bool letra_na_tela = false;
    double pos_de = foco_pilha[sistema], pos = pos_de;
    int sistema_de = sistema, dir_sistema = 0;
    char letra[8] = "";
    bool sair = false, inserido = false, primeiro_quadro = true;
    // MENU segurado: os botoes viram atalhos do sistema (brilho e screenshot
    // ficam com o keymon) e nao mexem no carrossel. MENU + A abre o RetroArch.
    bool menu_apertado = false, abrir_retroarch = false;
    // X abre os Ajustes por cima da biblioteca; B ou X fecham.
    bool em_ajustes = false;
    int ajuste_sel = 0;

    // medicao de desempenho
    Uint32 quadros = 0, soma_ms = 0, pior_ms = 0, t_relatorio = SDL_GetTicks();

    const char *roteiro = getenv("ORANGE_ROTEIRO");
    const char *captura = getenv("ORANGE_CAPTURA");

    while (!sair) {
        SDL_Event ev;
        bool ocioso = anim == ANIM_NENHUMA && !letra_na_tela && !primeiro_quadro && !sim_repetir();
        if (ocioso && roteiro && *roteiro) {
            SDL_Event e = {0};
            char c = *roteiro++;
            e.type = c == 'm' ? SDL_KEYUP : SDL_KEYDOWN;
            e.key.keysym.sym = c == 'M' || c == 'm' ? BTN_MENU : tecla_roteiro(c);
            SDL_PushEvent(&e);
        }
        else if (ocioso && captura) {
            SDL_SaveBMP(video, captura); // o que a janela mostra, ja ampliado
            break;
        }
        // Parado, o launcher dorme ate o proximo botao: CPU livre e menos bateria.
        if (ocioso ? SDL_WaitEvent(&ev) : SDL_PollEvent(&ev)) {
            do {
                if (ev.type == SDL_QUIT)
                    sair = true;
                if (sim_traduzir(&ev))
                    continue;
                if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && ev.key.keysym.sym == BTN_MENU) {
                    menu_apertado = ev.type == SDL_KEYDOWN;
                    continue;
                }
                if (ev.type != SDL_KEYDOWN)
                    continue;
                SDLKey k = ev.key.keysym.sym;
                if (menu_apertado) {
                    if (k == BTN_A && anim == ANIM_NENHUMA) {
                        abrir_retroarch = true;
                        sair = true;
                    }
                    continue;
                }
                if (em_ajustes) {
                    if (k == BTN_B || k == BTN_X)
                        em_ajustes = false;
                    else if (k == BTN_UP && ajuste_sel > 0)
                        ajuste_sel--;
                    else if (k == BTN_DOWN && ajuste_sel < NUM_AJUSTES - 1)
                        ajuste_sel++;
                    else if ((k == BTN_LEFT || k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_TEMA)
                        aplicar_tema(tema == &TEMA_ESCURO ? &TEMA_CLARO : &TEMA_ESCURO);
                    continue;
                }
                if (k == BTN_X && anim == ANIM_NENHUMA) {
                    em_ajustes = true;
                    ajuste_sel = 0;
                    continue;
                }
                if (vazio)
                    continue;
                if (anim == ANIM_INSERIR) {
                    if (k == BTN_B) { // cancela
                        anim = ANIM_NENHUMA;
                    }
                    else if (k == BTN_A) { // pula para o fim
                        anim_dur = 0;
                    }
                    continue;
                }
                int n = tam_pilha[sistema];
                if ((k == BTN_LEFT && foco_pilha[sistema] > 0) || (k == BTN_RIGHT && foco_pilha[sistema] < n - 1)) {
                    // Repeticao de tecla durante a animacao: corte seco, sem acumular atraso.
                    bool repetindo = anim == ANIM_CARROSSEL;
                    pos_de = repetindo ? foco_pilha[sistema] : pos;
                    foco_pilha[sistema] += k == BTN_LEFT ? -1 : 1;
                    anim = ANIM_CARROSSEL;
                    anim_t0 = SDL_GetTicks();
                    anim_dur = repetindo ? MOVIMENTO_FAST / 2 : MOVIMENTO_FAST;
                }
                else if (k == BTN_L1 || k == BTN_R1) {
                    int novo = proximo_sistema(sistema, k == BTN_L1 ? -1 : 1);
                    if (novo != sistema) {
                        sistema_de = sistema;
                        sistema = novo;
                        dir_sistema = k == BTN_L1 ? -1 : 1;
                        pos = foco_pilha[sistema];
                        anim = ANIM_SISTEMA;
                        anim_t0 = SDL_GetTicks();
                        anim_dur = MOVIMENTO_BASE;
                    }
                }
                else if (k == BTN_L2 || k == BTN_R2) {
                    int dir = k == BTN_L2 ? -1 : 1, atual = foco_pilha[sistema];
                    char ini = toupper((unsigned char)jogos[pilha[sistema][atual]].nome[0]);
                    int alvo = atual;
                    for (int i = atual + dir; i >= 0 && i < n; i += dir) {
                        char c = toupper((unsigned char)jogos[pilha[sistema][i]].nome[0]);
                        if (c != ini) {
                            alvo = i;
                            // indo para tras, para no primeiro jogo da letra anterior
                            while (dir < 0 && alvo > 0 &&
                                   toupper((unsigned char)jogos[pilha[sistema][alvo - 1]].nome[0]) == c)
                                alvo--;
                            break;
                        }
                    }
                    foco_pilha[sistema] = alvo;
                    pos = alvo;
                    snprintf(letra, sizeof(letra), "%c", toupper((unsigned char)jogos[pilha[sistema][alvo]].nome[0]));
                    letra_ate = SDL_GetTicks() + LETRA_DURACAO;
                    letra_na_tela = true;
                }
                else if (k == BTN_A) {
                    anim = ANIM_INSERIR;
                    anim_t0 = SDL_GetTicks();
                    anim_dur = MOVIMENTO_INSERT;
                }
            } while (SDL_PollEvent(&ev));
        }

        Uint32 t_quadro = SDL_GetTicks();
        double prog = anim_dur ? (double)(t_quadro - anim_t0) / anim_dur : 1;
        if (prog > 1)
            prog = 1;

        if (em_ajustes) {
            desenhar_ajustes(ajuste_sel);
        }
        else if (vazio) {
            desenhar_vazio();
        }
        else {
            SDL_FillRect(screen, NULL, mapear(screen, COR_FUNDO));
            if (anim == ANIM_CARROSSEL)
                pos = pos_de + (foco_pilha[sistema] - pos_de) * ease_out(prog);
            else if (anim != ANIM_SISTEMA)
                pos = foco_pilha[sistema];

            if (anim == ANIM_SISTEMA) {
                int dx = (int)(640 * ease_in_out(prog)) * dir_sistema;
                desenhar_pilha(sistema_de, foco_pilha[sistema_de], -dx, 0);
                desenhar_pilha(sistema, pos, dir_sistema * 640 - dx, 0);
                desenhar_titulo(sistema_de, -dx);
                desenhar_titulo(sistema, dir_sistema * 640 - dx);
            }
            else if (anim == ANIM_INSERIR) {
                // antecipacao: sobe 8 px no primeiro quinto, depois desce para fora da tela
                int dy = prog < 0.2 ? -(int)(8 * ease_out(prog / 0.2))
                                    : -8 + (int)((480 - CARTUCHO_CY + 8 + 120) * ease_in((prog - 0.2) / 0.8));
                desenhar_pilha(sistema, pos, 0, dy);
            }
            else {
                desenhar_pilha(sistema, pos, 0, 0);
                desenhar_titulo(sistema, 0);
            }
            desenhar_abas(sistema);
            desenhar_legenda();
            letra_na_tela = SDL_GetTicks() < letra_ate;
            if (letra_na_tela) {
                // fundo escuro: a letra branca sobre o texto do label ficava ilegivel
                SDL_Rect fundo = {320 - LETRA_FUNDO / 2, CARTUCHO_CY - LETRA_FUNDO / 2, LETRA_FUNDO, LETRA_FUNDO};
                SDL_FillRect(screen, &fundo, mapear(screen, COR_SUPERFICIE));
                texto(fonte_display, letra, COR_TEXTO, 320, CARTUCHO_CY, true);
            }
        }
        apresentar();

        if (primeiro_quadro) {
            fprintf(stderr, "[perf] primeiro quadro: %u ms desde o inicio, %d jogos\n", SDL_GetTicks() - t_inicio,
                    num_jogos);
            primeiro_quadro = false;
        }

        if (anim != ANIM_NENHUMA && prog >= 1) {
            if (anim == ANIM_INSERIR) {
                inserido = true;
                sair = true;
            }
            anim = ANIM_NENHUMA;
        }

        Uint32 ms = SDL_GetTicks() - t_quadro;
        quadros++;
        soma_ms += ms;
        if (ms > pior_ms)
            pior_ms = ms;
        if (SDL_GetTicks() - t_relatorio >= 2000 && quadros > 1) {
            fprintf(stderr, "[perf] %u quadros, render medio %.1f ms, pior %u ms\n", quadros, (double)soma_ms / quadros,
                    pior_ms);
            quadros = soma_ms = pior_ms = 0;
            t_relatorio = SDL_GetTicks();
        }
        // ritmo de ~60 qps enquanto algo se move na tela (animacao, letra do salto
        // ou direcional do controle segurado no simulador)
        if ((anim != ANIM_NENHUMA || SDL_GetTicks() < letra_ate || sim_direcao != SDLK_UNKNOWN) && ms < 16)
            SDL_Delay(16 - ms);
    }

    // Salva mesmo sem jogos: o tema escolhido antes de copiar as ROMs persiste
    salvar_estado(arq_estado, sistema);

    if (abrir_retroarch) {
        // RetroArch sem jogo abre direto no menu de ajustes. Mesmo comando do
        // startup_app=2 do runtime.sh, que roda a partir de /mnt/SDCARD/RetroArch.
        FILE *f = arq_cmd ? fopen(arq_cmd, "w") : NULL;
        if (f) {
            fputs("LD_PRELOAD=/mnt/SDCARD/miyoo/app/../lib/libpadsp.so ./retroarch -v\n", f);
            fclose(f);
        }
        printf("retroarch\n");
    }

    if (inserido) {
        jogo_t *j = &jogos[pilha[sistema][foco_pilha[sistema]]];
        char launch[MAX_CAMINHO];
        snprintf(launch, sizeof(launch), "/mnt/SDCARD/Emu/%s/launch.sh", SISTEMAS[sistema].emu);
        // Mesmo formato do GameSwitcher (gs_history.h): o runtime.sh extrai
        // o launch.sh e a ROM pelas aspas.
        char cmd[MAX_CAMINHO * 2 + 96];
        snprintf(cmd, sizeof(cmd), "LD_PRELOAD=/mnt/SDCARD/miyoo/app/../lib/libpadsp.so \"%s\" \"%s\"\n", launch,
                 j->caminho);
        FILE *f = arq_cmd ? fopen(arq_cmd, "w") : NULL;
        if (f) {
            fputs(cmd, f);
            fclose(f);
        }
        registrar_recente(arq_recentes, j->nome, j->caminho, launch);
        printf("%s", cmd);
    }

    TTF_Quit();
    SDL_Quit();
    return 0;
}
