// Prototipo do launcher do insertOS: carrossel horizontal de cartuchos.
//
// Escopo do prototipo: validar o visual e medir o desempenho no aparelho.
// Escaneia uma pasta unica de ROMs, separa GB/GBC/GBA pela extensao,
// desenha os cartuchos com a capa no label e, ao inserir, grava o comando do
// jogo e encerra (contrato do MainUI com o runtime.sh do Onion).
//
// Uso: insertLauncher <pasta-roms> <pasta-res> <fonte.otf> [arquivo-cmd] [arquivo-estado] [lista-recentes]
//
// No aparelho, quem chama e o runtime.sh (launch_insert_launcher): o comando
// vai para /tmp/cmd_to_run.sh e o jogo entra no topo da lista de recentes
// do Onion, lida pelo GameSwitcher.

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>

#include "armazenamento.h"
#include "atalhos.h"
#include "biblioteca.h"
#include "capturas.h"
#include "cartucho3d/cartucho3d.h"
#include "controles_jogo.h"
#include "entrada_hw.h"
#include "fb.h"
#include "interface.h"
#include "jogo_info.h"
#include "keymap.h"
#include "menu_rapido.h"
#include "qrcodegen.h"
#include "registro_launcher.h"
#include "remapear.h"
#include "sgdb.h"
#include "simulador.h"
#include "som.h"
#include "tokens.h"
#include "wifi.h"

#define JANELA_CACHE 7 // foco, 2 vizinhos visiveis e 2 de folga de cada lado

// Vizinhos desbotam em direcao a borda da tela: uma versao para cada lado.
typedef enum { LADO_ESQ,
               LADO_DIR,
               NUM_LADOS } lado_t;

typedef struct {
    int indice; // indice global em `jogos`, -1 se livre
    int pos;    // posicao na pilha (carrossel) da ultima vez que foi pedido
    SDL_Surface *foco, *vizinho[NUM_LADOS];
    SDL_Surface *label3d; // cartucho 3D: o label de `foco`, sem copia (ver label_do_foco)
} cache_t;

jogo_t jogos[MAX_JOGOS];
int num_jogos;
// indices de `jogos` por sistema, em ordem alfabetica
static int pilha[NUM_SISTEMAS][MAX_JOGOS];
static int tam_pilha[NUM_SISTEMAS];
static int foco_pilha[NUM_SISTEMAS];

// O cartucho de todos os sistemas: o modelo 3D (cartucho3d.c), girando no
// centro da biblioteca. O molde e ele de frente; as superficies sao as mesmas
// para todos os sistemas (quem as libera e ninguem: vivem ate o fim).
molde_t moldes[NUM_SISTEMAS];

int cartucho_cy(sistema_t s)
{
    (void)s;
    return CARTUCHO_CY;
}
int nome_cy(sistema_t s)
{
    (void)s;
    return NOME_CY;
}

static cache_t cache[NUM_SISTEMAS][JANELA_CACHE];
TTF_Font *fonte_body, *fonte_display;
SDL_Surface *screen;
static SDL_Surface *video;
static SDL_Surface *tela_hw;       // so no aparelho: ver apresentar
const tema_t *tema = &TEMA_ESCURO; // escuro e o padrao
static SDL_Surface *fundo_grade;   // fundo do tema com a grade de pontos, feito em aplicar_tema
// Imagem do jogo: pixel perfect (escala inteira, padrao) ou tela cheia (maior
// tamanho que cabe sem distorcer). Ver gerar_fundo_jogo.
bool imagem_cheia = false;
static bool sons_ligados = true; // Ajustes > Sons; guardado no estado (linha "sons")
// Opcoes > Jogar do inicio: so este jogo abre sem carregar o ponto salvo. Vale
// ate o cartucho entrar (gerar_fundo_jogo cria /tmp/insert_sem_retomar).
static bool jogar_do_inicio = false;

// ---------------------------------------------------------------- utilidades

// O bootScreen "Boot" gira o cartucho em segundo plano (pid em BOOT_PID) e
// escreve direto no framebuffer: ele precisa sair antes do primeiro quadro do
// launcher. SIGUSR1 o faz sair na hora; espera ate 300 ms.
#define BOOT_PID "/tmp/boot_animado.pid"
static void parar_boot_animado(void)
{
    FILE *f = fopen(BOOT_PID, "r");
    int pid = 0;
    if (!f)
        return;
    if (fscanf(f, "%d", &pid) != 1)
        pid = 0;
    fclose(f);
    // so se o pid ainda for o bootScreen (um arquivo velho apontaria para outro processo)
    char caminho[32], nome[32] = "";
    snprintf(caminho, sizeof(caminho), "/proc/%d/comm", pid);
    f = pid > 1 ? fopen(caminho, "r") : NULL;
    if (f) {
        if (!fgets(nome, sizeof(nome), f))
            nome[0] = '\0';
        fclose(f);
    }
    if (strncmp(nome, "bootScreen", 10) != 0 || kill(pid, SIGUSR1) != 0)
        return;
    for (int i = 0; i < 60 && kill(pid, 0) == 0; i++)
        SDL_Delay(5);
    registro_evento(REG_LAUNCHER, "boot_animado_parado", "saiu=%d", kill(pid, 0) != 0);
}

SDL_Color cor_sdl(Uint32 rgb)
{
    SDL_Color c = {(rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 0};
    return c;
}

Uint32 mapear(SDL_Surface *s, Uint32 rgb)
{
    return SDL_MapRGBA(s->format, (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
}

double ease_out(double t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
static double ease_in(double t) { return t * t * t; }
static double ease_in_out(double t) { return t < 0.5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2; }

// Conteudo de um arquivo pequeno (status, versao); "" se nao abrir.
void ler_arquivo(const char *arquivo, char *saida, size_t n)
{
    FILE *f = fopen(arquivo, "r");
    size_t k = f ? fread(saida, 1, n - 1, f) : 0;
    saida[k] = '\0';
    if (f)
        fclose(f);
}

// ------------------------------------------------------------------- texto

static Uint32 texto_ms_acum;      // soma do tempo gasto em texto() no quadro (registro de navegacao)
static Uint32 apresentar_ms_acum; // idem, em apresentar()

void texto(TTF_Font *f, const char *s, Uint32 rgb, int x, int y, bool centralizado)
{
    if (!*s)
        return;
    Uint32 t_texto = SDL_GetTicks();
    // Solid: sem antisserrilhado, casa com a fonte pixel e e o render mais barato
    SDL_Surface *t = TTF_RenderUTF8_Solid(f, s, cor_sdl(rgb));
    if (!t)
        return;
    SDL_Rect r = {centralizado ? x - t->w / 2 : x, y - t->h / 2, 0, 0};
    SDL_BlitSurface(t, NULL, screen, &r);
    SDL_FreeSurface(t);
    texto_ms_acum += SDL_GetTicks() - t_texto;
}

int largura_texto(TTF_Font *f, const char *s)
{
    int w = 0, h = 0;
    TTF_SizeUTF8(f, s, &w, &h);
    return w;
}

// Quebra `s` em ate `max` linhas de largura `w`; a ultima ganha reticencias.
int quebrar(TTF_Font *f, const char *s, int w, char linhas[][MAX_NOME], int max)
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

// --------------------------------------------------------------- pilhas

static int comparar_nome(const void *a, const void *b)
{
    return strcasecmp(jogos[*(const int *)a].nome, jogos[*(const int *)b].nome);
}

// Pilhas so com os jogos visiveis: o oculto continua em `jogos` (capa,
// nome e saves seguem valendo) mas sai do carrossel.
static void montar_pilhas(void)
{
    for (int i = 0; i < num_jogos; i++) {
        sistema_t s = jogos[i].sistema;
        if (!jogos[i].oculto)
            pilha[s][tam_pilha[s]++] = i;
    }
    for (int s = 0; s < NUM_SISTEMAS; s++)
        qsort(pilha[s], tam_pilha[s], sizeof(int), comparar_nome);
}

// Jogos no carrossel (sem os ocultos)
static int visiveis(void)
{
    int n = 0;
    for (int s = 0; s < NUM_SISTEMAS; s++)
        n += tam_pilha[s];
    return n;
}

// ------------------------------------------------------------------ estado

// Formato: primeira linha = chave do sistema; demais = "<chave>\t<caminho>"
// "tema\t<escuro|claro>" e "imagem\t<pixel|cheia>".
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
        if (tab && strncmp(linha, "sons\t", 5) == 0) {
            sons_ligados = strcmp(tab + 1, "desligados") != 0;
            continue;
        }
        if (tab && strncmp(linha, "imagem\t", 7) == 0) {
            imagem_cheia = strcmp(tab + 1, "cheia") == 0 || strcmp(tab + 1, "borrada") == 0; // "borrada": estado da build de teste
            continue;
        }
        // estado antigo: as linhas somem ao salvar ("cartucho_<sistema>" era o
        // modelo de cartucho de cada sistema, antes de o 3D ser o unico)
        if (tab && (strncmp(linha, "bordas\t", 7) == 0 || strncmp(linha, "cartucho_", 9) == 0))
            continue;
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

// Som de cada botao, em qualquer tela: direcional e L2/R2 movem, A confirma, B volta, L1/R1 trocam
// de pilha. X e Y nao tem som proprio: quem abre ou fecha tela toca "abrir" ou "voltar" (som_da_tela).
// Tudo e so um pedido de prioridade baixa: o resultado da acao (tela, aviso, erro...) toma o lugar.
static void som_da_tecla(SDLKey k)
{
    switch (k) {
    case BTN_UP:
    case BTN_DOWN:
    case BTN_LEFT:
    case BTN_RIGHT:
    case BTN_L2:
    case BTN_R2:
        som_marcar(SOM_MOVER, SOM_PRIO_TECLA);
        break;
    case BTN_A:
        som_marcar(SOM_CONFIRMAR, SOM_PRIO_TECLA);
        break;
    case BTN_B:
        som_marcar(SOM_VOLTAR, SOM_PRIO_TECLA);
        break;
    case BTN_L1:
    case BTN_R1:
        som_marcar(SOM_SISTEMA, SOM_PRIO_TECLA);
        break;
    default:
        break;
    }
}

// Profundidade da tela: a biblioteca e 0, os paineis (Ajustes, Opcoes, atalhos) 1, o resto 2
static int tela_profundidade(const char *tela)
{
    if (strcmp(tela, "biblioteca") == 0 || strcmp(tela, "vazio") == 0)
        return 0;
    if (strcmp(tela, "ajustes") == 0 || strcmp(tela, "opcoes") == 0 || strcmp(tela, "atalhos") == 0)
        return 1;
    return 2;
}

// A tela desenhada neste quadro (todo reg_tela do laco passa por aqui). Quando ela muda, toca o som
// da mudanca: telas que pedem confirmacao tocam o aviso, as outras "abrir" ao aprofundar e "voltar"
// ao subir. A primeira tela (a biblioteca ao abrir) nao toca.
static void tela_agora(const char *tela)
{
    static const char *anterior;
    if (anterior && anterior != tela && strcmp(anterior, tela) != 0) {
        if (strstr(tela, "apagar") || strcmp(tela, "jogar_do_inicio") == 0)
            som_marcar(SOM_AVISO, SOM_PRIO_RESULTADO);
        else
            som_marcar(tela_profundidade(tela) > tela_profundidade(anterior) ? SOM_ABRIR : SOM_VOLTAR, SOM_PRIO_TELA);
    }
    anterior = tela;
    reg_tela(tela);
}

static void salvar_estado(const char *arquivo, int sistema)
{
    FILE *f = arquivo ? fopen(arquivo, "w") : NULL;
    if (!f)
        return;
    fprintf(f, "%s\n", SISTEMAS[sistema].chave);
    fprintf(f, "tema\t%s\n", tema->chave);
    fprintf(f, "imagem\t%s\n", imagem_cheia ? "cheia" : "pixel");
    fprintf(f, "sons\t%s\n", sons_ligados ? "ligados" : "desligados");
    for (int s = 0; s < NUM_SISTEMAS; s++)
        if (tam_pilha[s] > 0)
            fprintf(f, "%s\t%s\n", SISTEMAS[s].chave, jogos[pilha[s][foco_pilha[s]]].caminho);
    fclose(f);
}

// ------------------------------------------------------------------ moldes

// ARGB 8888 em software: mesmo layout da tela (mascaras padrao do SDL), entao
// a copia com alfa usa o caminho rapido do SDL.
static SDL_PixelFormat *formato_argb(void)
{
    static SDL_Surface *modelo;
    if (!modelo)
        modelo = SDL_CreateRGBSurface(SDL_SWSURFACE, 1, 1, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
    return modelo->format;
}

// Superficie de software de verdade. No SDL 1.2, criar com SDL_SRCALPHA (ou
// SDL_SRCCOLORKEY) nas flags, com a janela em SDL_HWSURFACE, faz o SDL trocar
// por SDL_HWSURFACE sozinho, mesmo pedindo SDL_SWSURFACE. No Miyoo a copia
// para essa superficie passa pelo acelerador (MI_GFX), que gira 180 graus:
// icones e cartuchos saiam de cabeca para baixo. Por isso as flags levam so
// SDL_SWSURFACE e o alfa por pixel e ligado depois, com SDL_SetAlpha.
static SDL_Surface *superficie_sw(int w, int h, const SDL_PixelFormat *f)
{
    SDL_Surface *s = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, f->BitsPerPixel, f->Rmask, f->Gmask, f->Bmask, f->Amask);
    if (s && f->Amask)
        SDL_SetAlpha(s, SDL_SRCALPHA, SDL_ALPHA_OPAQUE);
    return s;
}

static Uint32 ler_pixel(const SDL_Surface *s, int x, int y)
{
    const Uint8 *p = (const Uint8 *)s->pixels + y * s->pitch + x * s->format->BytesPerPixel;
    switch (s->format->BytesPerPixel) {
    case 1:
        return *p;
    case 2:
        return *(const Uint16 *)p;
    case 3:
        return SDL_BYTEORDER == SDL_BIG_ENDIAN ? (Uint32)p[0] << 16 | p[1] << 8 | p[2]
                                               : (Uint32)p[2] << 16 | p[1] << 8 | p[0];
    default:
        return *(const Uint32 *)p;
    }
}

SDL_Surface *carregar_png(const char *res, const char *nome)
{
    char caminho[MAX_CAMINHO];
    snprintf(caminho, sizeof(caminho), "%s/%s", res, nome);
    SDL_Surface *bruta = IMG_Load(caminho);
    if (!bruta) {
        fprintf(stderr, "erro: nao abriu %s\n", caminho);
        reg_imagem_falhou(caminho, IMG_GetError());
        exit(1);
    }
    // ARGB em software, convertido pixel a pixel: nenhuma copia do SDL entre
    // superficies (ver superficie_sw). A cor transparente (PNG com paleta)
    // vira alfa 0.
    SDL_Surface *s = superficie_sw(bruta->w, bruta->h, formato_argb());
    bool chave = bruta->flags & SDL_SRCCOLORKEY;
    SDL_LockSurface(bruta);
    for (int y = 0; y < bruta->h; y++) {
        Uint32 *d = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch);
        for (int x = 0; x < bruta->w; x++) {
            Uint32 p = ler_pixel(bruta, x, y);
            Uint8 r, g, b, a;
            SDL_GetRGBA(p, bruta->format, &r, &g, &b, &a);
            if (chave && p == bruta->format->colorkey)
                a = 0;
            d[x] = (Uint32)a << 24 | (Uint32)r << 16 | (Uint32)g << 8 | b;
        }
    }
    SDL_UnlockSurface(bruta);
    SDL_FreeSurface(bruta);
    return s;
}

SDL_Surface *copiar(SDL_Surface *s)
{
    // Mesmo formato, linha a linha, em software (ver superficie_sw).
    SDL_Surface *c = superficie_sw(s->w, s->h, s->format);
    if (!c)
        return NULL;
    SDL_LockSurface(s);
    for (int y = 0; y < s->h; y++)
        memcpy((Uint8 *)c->pixels + y * c->pitch, (Uint8 *)s->pixels + y * s->pitch,
               (size_t)s->w * s->format->BytesPerPixel);
    SDL_UnlockSurface(s);
    return c;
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

// Mistura com `rgb` crescendo em direcao a um lado: o vizinho desbota rumo a
// borda da tela, como no Socket. Tambem feito uma vez e guardado no cache.
static void tingir_degrade(SDL_Surface *s, Uint32 rgb, lado_t lado)
{
    double r2 = (rgb >> 16) & 0xFF, g2 = (rgb >> 8) & 0xFF, b2 = rgb & 0xFF;
    SDL_LockSurface(s);
    for (int x = 0; x < s->w; x++) {
        double k = (double)x / (s->w - 1);
        if (lado == LADO_ESQ)
            k = 1 - k;
        double peso = VIZINHO_MISTURA_MIN + (VIZINHO_MISTURA_MAX - VIZINHO_MISTURA_MIN) * k;
        for (int y = 0; y < s->h; y++) {
            Uint32 *px = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch) + x;
            Uint8 r, g, b, a;
            SDL_GetRGBA(*px, s->format, &r, &g, &b, &a);
            *px = SDL_MapRGBA(s->format, r + (r2 - r) * peso, g + (g2 - g) * peso, b + (b2 - b) * peso, a);
        }
    }
    SDL_UnlockSurface(s);
}

// ------------------------------------------------------------------ capas
//
// O label do cartucho pode vir de duas fontes. AUTO usa a melhor disponivel:
// a imagem do cartao (pasta Imgs, como o scraper do Onion grava) e, sem ela,
// o label vazio.

SDL_Surface *superficie_32(int w, int h)
{
    return SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
}

// Formato 32 bits XRGB usado nas conversoes de capa (criado uma vez).
SDL_PixelFormat *formato_32(void)
{
    static SDL_Surface *modelo;
    if (!modelo)
        modelo = superficie_32(1, 1);
    return modelo->format;
}

static bool capa_disponivel(const jogo_t *j, capa_t c)
{
    char img[MAX_CAMINHO * 2];
    switch (c) {
    case CAPA_AUTO:
    case CAPA_GERADA:
        return true;
    case CAPA_CARTAO:
        caminho_imagem(j->caminho, img, sizeof(img));
        return existe(img);
    default:
        return false;
    }
}

// Capa que o cartucho mostra: em AUTO, a melhor disponivel (registro de uso)
static const char *capa_usada(const jogo_t *j)
{
    if (j->capa != CAPA_AUTO)
        return CAPA_CHAVE[j->capa];
    if (capa_disponivel(j, CAPA_CARTAO))
        return CAPA_CHAVE[CAPA_CARTAO];
    return CAPA_CHAVE[CAPA_GERADA];
}

// Imagem da capa escolhida (ou da melhor disponivel, em AUTO); NULL = sem capa.
static SDL_Surface *carregar_capa(const jogo_t *j, capa_t c)
{
    char img[MAX_CAMINHO * 2];
    if (c == CAPA_CARTAO || c == CAPA_AUTO) {
        caminho_imagem(j->caminho, img, sizeof(img));
        if (existe(img)) {
            SDL_Surface *s = IMG_Load(img);
            if (!s)
                reg_imagem_falhou(img, IMG_GetError());
            return s;
        }
    }
    return NULL;
}

// Recorta para preencher w x h (sem faixas) e reduz pela media dos pixels de
// cada area; ampliar usa o vizinho mais proximo. A janela do recorte anda pela
// sobra da imagem: fx e fy de 0 a 100 (50, o centro). Feito uma vez por
// cartucho no cache, nunca por quadro.
SDL_Surface *escalar_preencher_pos(SDL_Surface *orig, int w, int h, int fx, int fy)
{
    SDL_Surface *src = SDL_ConvertSurface(orig, formato_32(), SDL_SWSURFACE);
    double escala = fmax((double)w / src->w, (double)h / src->h);
    double area_w = w / escala, area_h = h / escala; // area da origem que vira o destino
    double x0 = (src->w - area_w) * fx / 100.0, y0 = (src->h - area_h) * fy / 100.0;
    SDL_Surface *dst = superficie_32(w, h);
    SDL_LockSurface(src);
    SDL_LockSurface(dst);
    for (int y = 0; y < h; y++) {
        int sy0 = (int)(y0 + y / escala), sy1 = (int)(y0 + (y + 1) / escala);
        if (sy1 <= sy0)
            sy1 = sy0 + 1;
        Uint32 *d = (Uint32 *)((Uint8 *)dst->pixels + y * dst->pitch);
        for (int x = 0; x < w; x++) {
            int sx0 = (int)(x0 + x / escala), sx1 = (int)(x0 + (x + 1) / escala);
            if (sx1 <= sx0)
                sx1 = sx0 + 1;
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int sy = sy0; sy < sy1 && sy < src->h; sy++) {
                Uint32 *p = (Uint32 *)((Uint8 *)src->pixels + sy * src->pitch);
                for (int sx = sx0; sx < sx1 && sx < src->w; sx++, n++) {
                    r += (p[sx] >> 16) & 0xFF;
                    g += (p[sx] >> 8) & 0xFF;
                    b += p[sx] & 0xFF;
                }
            }
            d[x] = n ? ((r / n) << 16) | ((g / n) << 8) | (b / n) : 0;
        }
    }
    SDL_UnlockSurface(dst);
    SDL_UnlockSurface(src);
    SDL_FreeSurface(src);
    return dst;
}

SDL_Surface *escalar_preencher(SDL_Surface *orig, int w, int h)
{
    return escalar_preencher_pos(orig, w, h, POSICAO_CENTRO, POSICAO_CENTRO);
}

// Cola a capa (escalada para o retangulo, na posicao fx/fy) dentro do label do molde.
static void colar_capa(SDL_Surface *cartucho, SDL_Rect lb, SDL_Surface *capa, int fx, int fy)
{
    SDL_Surface *s = escalar_preencher_pos(capa, lb.w, lb.h, fx, fy);
    SDL_BlitSurface(s, NULL, cartucho, &lb);
    SDL_FreeSurface(s);
}

// Molde do cartucho 3D: o modelo de frente, numa superficie transparente do
// tamanho dele. De frente, a face do label fica num plano so: o label projetado
// e um retangulo exato, e a capa se cola nele como nos moldes de PNG.
static SDL_Surface *render_3d_frente(int altura, SDL_Rect *label)
{
    // folga: a frente fica um pouco mais perto da camera que o centro
    int w = c3d_largura(altura) + altura / 16, h = altura + altura / 16;
    SDL_Surface *s = superficie_sw(w, h, formato_argb());
    SDL_FillRect(s, NULL, 0);
    pose3d_t frente = {0, 0, 0};
    c3d_desenhar(s, w / 2, h / 2, altura, frente, NULL, 0, label);
    return s;
}

// Sem a textura do modelo nao ha cartucho: o launcher para, como faltando
// qualquer imagem de res/.
static void carregar_moldes(const char *res)
{
    if (!c3d_carregar(res)) {
        fprintf(stderr, "erro: nao abriu %s/cartucho-3d.png\n", res);
        reg_imagem_falhou("cartucho-3d.png", IMG_GetError());
        exit(1);
    }
    molde_t m;
    m.foco = render_3d_frente(CARTUCHO_3D_ALTURA, &m.label_foco);
    m.vizinho = render_3d_frente(CARTUCHO_3D_ALTURA / 2, &m.label_vizinho);
    m.foco_sombra = NULL; // feita em aplicar_tema: depende da cor do tema
    for (int s = 0; s < NUM_SISTEMAS; s++)
        moldes[s] = m;
}

// Cartucho em foco com a capa colada no label, na posicao fx/fy. Sem capa, o
// rebaixo do label fica vazio: o plastico, sem adesivo nem texto.
SDL_Surface *compor_foco(sistema_t s, SDL_Surface *capa, int fx, int fy)
{
    molde_t *m = &moldes[s];
    SDL_Surface *c = copiar(m->foco);
    if (capa)
        colar_capa(c, m->label_foco, capa, fx, fy);
    else
        SDL_FillRect(c, &m->label_foco, mapear(c, c3d_cor_sem_label()));
    return c;
}

static SDL_Surface *compor_vizinho(sistema_t s, SDL_Surface *capa, int fx, int fy, lado_t lado)
{
    molde_t *m = &moldes[s];
    SDL_Surface *c = copiar(m->vizinho);
    if (capa)
        colar_capa(c, m->label_vizinho, capa, fx, fy);
    else
        SDL_FillRect(c, &m->label_vizinho, mapear(c, c3d_cor_sem_label()));
    tingir_degrade(c, COR_FUNDO, lado);
    return c;
}

static void liberar_cache(cache_t *c)
{
    if (c->label3d) // aponta para os pixels de `foco`: sai antes dele
        SDL_FreeSurface(c->label3d);
    if (c->foco)
        SDL_FreeSurface(c->foco);
    for (int l = 0; l < NUM_LADOS; l++)
        if (c->vizinho[l])
            SDL_FreeSurface(c->vizinho[l]);
    memset(c, 0, sizeof(*c));
    c->indice = -1;
}

// Cache em janela: so os cartuchos perto do foco ficam em memoria. Cheio, sai
// o mais longe no carrossel. A distancia e pela posicao na pilha (ordem
// alfabetica), nao pelo indice em `jogos` (ordem em que o cartao foi lido):
// com mais jogos que JANELA_CACHE, medir pelo indice descartava os vizinhos
// da tela e cada passo do carrossel recompunha 2 ou 3 cartuchos (~40 ms cada).
static cache_t *obter(sistema_t s, int pos)
{
    int idx = pilha[s][pos];
    cache_t *livre = NULL;
    int pior = -1;
    for (int i = 0; i < JANELA_CACHE; i++) {
        cache_t *c = &cache[s][i];
        if (c->indice == idx) {
            c->pos = pos; // a pilha muda ao apagar ou ocultar um jogo
            return c;
        }
        int dist = c->indice < 0 ? 1 << 30 : abs(c->pos - pos);
        if (dist > pior) {
            pior = dist;
            livre = c;
        }
    }
    Uint32 t_falta = SDL_GetTicks();
    liberar_cache(livre);
    livre->indice = idx;
    livre->pos = pos;
    // a capa e lida do disco uma vez e serve ao foco e aos dois vizinhos
    SDL_Surface *capa = carregar_capa(&jogos[idx], jogos[idx].capa);
    livre->foco = compor_foco(s, capa, jogos[idx].capa_x, jogos[idx].capa_y);
    for (int l = 0; l < NUM_LADOS; l++)
        livre->vizinho[l] = compor_vizinho(s, capa, jogos[idx].capa_x, jogos[idx].capa_y, l);
    if (capa)
        SDL_FreeSurface(capa);
    reg_nav_cache(SDL_GetTicks() - t_falta);
    return livre;
}

// ----------------------------------------------------------------- icones

// Icones do Lucide (res/icones, gerados por tools/gerar_icones.py): mascaras
// brancas pintadas com a cor do token na hora. A versao pintada fica guardada
// e so e refeita quando a cor muda (troca de tema).

static const char *ICONE_ARQUIVO[NUM_ICONES] = {
    "icones/sun-24.png",
    "icones/moon-24.png",
    "icones/battery-full-24.png",
    "icones/battery-medium-24.png",
    "icones/battery-low-24.png",
    "icones/battery-warning-24.png",
    "icones/folder-open-48.png",
    "icones/smartphone-24.png",
    "icones/wifi-24.png",
    "icones/circle-check-24.png",
    "icones/frame-24.png",
    "icones/gamepad-2-24.png",
    "icones/info-24.png",
    "icones/wifi-off-24.png",
    "icones/wifi-zero-24.png",
    "icones/wifi-low-24.png",
    "icones/wifi-high-24.png",
    "icones/lock-24.png",
    "icones/image-down-24.png",
    "icones/gauge-24.png",
    "icones/volume-2-24.png",
    "icones/battery-charging-24.png",
};
static SDL_Surface *icone_mascara[NUM_ICONES], *icone_pintado[NUM_ICONES];
static Uint32 icone_cor[NUM_ICONES];

static void carregar_icones(const char *res)
{
    for (int i = 0; i < NUM_ICONES; i++)
        icone_mascara[i] = carregar_png(res, ICONE_ARQUIVO[i]);
}

// Uma vez por abertura: onde o SDL pos cada superficie. `promove` diz se
// pedir SDL_SWSURFACE | SDL_SRCALPHA ainda da SDL_HWSURFACE (o defeito que
// superficie_sw evita); `molde` e `icone`, se as imagens ficaram em software.
static void registrar_superficies(void)
{
    SDL_Surface *t = SDL_CreateRGBSurface(SDL_SWSURFACE | SDL_SRCALPHA, 1, 1, 32, 0x00FF0000, 0x0000FF00,
                                          0x000000FF, 0xFF000000);
    registro_evento(REG_LAUNCHER, "superficies", "video_hw=%d tela_hw=%d promove=%d molde_hw=%d icone_hw=%d",
                    (video->flags & SDL_HWSURFACE) != 0, tela_hw && (tela_hw->flags & SDL_HWSURFACE) != 0,
                    t && (t->flags & SDL_HWSURFACE) != 0, (moldes[0].foco->flags & SDL_HWSURFACE) != 0,
                    (icone_mascara[0]->flags & SDL_HWSURFACE) != 0);
    if (t)
        SDL_FreeSurface(t);
}

void desenhar_icone(icone_t i, int cx, int cy, Uint32 cor)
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
// (/tmp/percBat). INSERT_BATERIA aceita um numero (simulador) ou outro arquivo.
// Relido no maximo a cada BATERIA_RELEITURA ms: a barra e desenhada a cada quadro.
int ler_bateria(void)
{
    static int nivel = -1;
    static Uint32 lido_em = 0;
    if (lido_em && SDL_GetTicks() - lido_em < BATERIA_RELEITURA)
        return nivel;
    lido_em = SDL_GetTicks() | 1;
    const char *fonte = getenv("INSERT_BATERIA");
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

// Fundo com a grade de pontos (cor da borda), desenhado uma vez: a cada
// quadro so se copia esta superficie.
static void fazer_fundo_grade(void)
{
    if (fundo_grade)
        SDL_FreeSurface(fundo_grade);
    fundo_grade = SDL_ConvertSurface(screen, screen->format, SDL_SWSURFACE);
    SDL_FillRect(fundo_grade, NULL, mapear(fundo_grade, COR_FUNDO));
    for (int y = GRADE_PASSO / 2; y < 480; y += GRADE_PASSO)
        for (int x = GRADE_PASSO / 2; x < 640; x += GRADE_PASSO) {
            SDL_Rect p = {x, y, GRADE_PONTO, GRADE_PONTO};
            SDL_FillRect(fundo_grade, &p, mapear(fundo_grade, COR_BORDA));
        }
}

// Troca o tema e refaz o que guarda cor do tema: a sombra dos moldes, os
// cartuchos compostos no cache (os vizinhos desbotam para o fundo) e o fundo.
static void aplicar_tema(const tema_t *novo)
{
    tema = novo;
    // o molde e o mesmo em todos os sistemas: uma sombra serve a todos
    if (moldes[0].foco_sombra)
        SDL_FreeSurface(moldes[0].foco_sombra);
    SDL_Surface *sombra = copiar(moldes[0].foco);
    tingir(sombra, COR_SOMBRA, 1);
    for (int s = 0; s < NUM_SISTEMAS; s++)
        moldes[s].foco_sombra = sombra;
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        for (int i = 0; i < JANELA_CACHE; i++)
            liberar_cache(&cache[s][i]);
    }

    fazer_fundo_grade();
}

// O celular (Conectar celular > Ajustes) muda o tema e a imagem direto no
// estado: o launcher grava o seu ao abrir a tela e rele estas duas linhas ao
// fechar, sem mexer no foco das pilhas.
static void reler_aparencia(const char *arquivo)
{
    FILE *f = arquivo ? fopen(arquivo, "r") : NULL;
    if (!f)
        return;
    const tema_t *novo = tema;
    char linha[MAX_CAMINHO + 16];
    while (fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\n")] = '\0';
        if (strncmp(linha, "imagem\t", 7) == 0)
            imagem_cheia = strcmp(linha + 7, "cheia") == 0 || strcmp(linha + 7, "borrada") == 0;
        else if (strncmp(linha, "tema\t", 5) == 0)
            novo = strcmp(linha + 5, TEMA_CLARO.chave) == 0 ? &TEMA_CLARO : &TEMA_ESCURO;
    }
    fclose(f);
    if (novo != tema)
        aplicar_tema(novo);
}

// ------------------------------------------------------------------ render

// -------------------------------------------------------------- componentes
//
// Visual v2 (docs/ui/tokens.md): nada de barras; tudo flutua em pilulas de
// canto cortado. Pilula de contorno para informacao, preenchida para a acao
// principal. Botoes ABXY em circulo; gatilhos L/R em retangulo cortado.

void retangulo_cortado(int x, int y, int w, int h, Uint32 cor)
{
    Uint32 c = mapear(screen, cor);
    SDL_Rect a = {x + CANTO, y, w - 2 * CANTO, h};
    SDL_Rect b = {x, y + CANTO, w, h - 2 * CANTO};
    SDL_FillRect(screen, &a, c);
    SDL_FillRect(screen, &b, c);
}

// `cheia`: cor de preenchimento (COR_ACAO na acao principal, COR_PERIGO na
// destrutiva) ou 0 para pilula de contorno.
void pilula(int x, int y, int w, int h, Uint32 cheia)
{
    if (cheia) {
        retangulo_cortado(x, y, w, h, cheia);
        return;
    }
    retangulo_cortado(x, y, w, h, COR_BORDA);
    retangulo_cortado(x + BORDA, y + BORDA, w - 2 * BORDA, h - 2 * BORDA, COR_SUPERFICIE);
}

// Faixa do item selecionado em lista: miolo COR_DESTAQUE com contorno COR_FOCO.
// So o miolo dava 1,1:1 (claro) e 1,3:1 (escuro) contra o fundo; o contorno
// garante os 3:1 de indicador de foco (WCAG 1.4.11) nos dois temas.
void faixa_foco(int x, int y, int w, int h)
{
    retangulo_cortado(x, y, w, h, COR_FOCO);
    retangulo_cortado(x + BORDA, y + BORDA, w - 2 * BORDA, h - 2 * BORDA, COR_DESTAQUE);
}

// Circulo de pixel (sem suavizacao) de diametro BOTAO_TAM, linha a linha.
void botao_redondo(int x, int cy, const char *letra, Uint32 fundo, Uint32 frente)
{
    double r = BOTAO_TAM / 2.0;
    int y0 = cy - BOTAO_TAM / 2;
    for (int i = 0; i < BOTAO_TAM; i++) {
        double dy = i + 0.5 - r;
        int meia = (int)(sqrt(r * r - dy * dy) + 0.5);
        SDL_Rect linha = {x + (int)r - meia, y0 + i, 2 * meia, 1};
        SDL_FillRect(screen, &linha, mapear(screen, fundo));
    }
    texto(fonte_body, letra, frente, x + BOTAO_TAM / 2, cy, true);
}

void gatilho(int x, int cy, const char *letra, Uint32 fundo, Uint32 frente)
{
    retangulo_cortado(x, cy - BOTAO_TAM / 2, BOTAO_TAM, BOTAO_TAM, fundo);
    texto(fonte_body, letra, frente, x + BOTAO_TAM / 2, cy, true);
}

static int largura_item(const item_t *it)
{
    if (it->tipo == IT_BOTAO || it->tipo == IT_GATILHO)
        return BOTAO_TAM;
    if (it->tipo == IT_ICONE)
        return icone_mascara[it->icone]->w;
    return largura_texto(fonte_body, it->texto);
}

// Pilula com uma fileira de itens. `x` e a borda esquerda, o centro ou a
// borda direita, conforme a ancora. Dentro da pilula preenchida, botoes e
// texto invertem as cores (o fundo da pilula vira a letra).
void chip(int x, int cy, ancora_t ancora, Uint32 cheia, const item_t *itens, int n)
{
    int w = 2 * PILULA_PADDING + (n - 1) * PILULA_ESPACO;
    for (int i = 0; i < n; i++)
        w += largura_item(&itens[i]);
    if (ancora == ANCORA_CENTRO)
        x -= w / 2;
    else if (ancora == ANCORA_DIR)
        x -= w;
    pilula(x, cy - PILULA_ALTURA / 2, w, PILULA_ALTURA, cheia);

    Uint32 cor_texto = cheia ? COR_ACAO_TEXTO : COR_TEXTO;
    Uint32 botao_fundo = cheia ? COR_ACAO_TEXTO : COR_ACAO, botao_frente = cheia ? cheia : COR_ACAO_TEXTO;
    int cx = x + PILULA_PADDING;
    for (int i = 0; i < n; i++) {
        const item_t *it = &itens[i];
        switch (it->tipo) {
        case IT_BOTAO:
            botao_redondo(cx, cy, it->texto, botao_fundo, botao_frente);
            break;
        case IT_GATILHO:
            gatilho(cx, cy, it->texto, botao_fundo, botao_frente);
            break;
        case IT_ICONE:
            desenhar_icone(it->icone, cx + icone_mascara[it->icone]->w / 2, cy,
                           it->cor ? it->cor : COR_TEXTO_SECUNDARIO);
            break;
        default:
            texto(fonte_body, it->texto, it->cor ? it->cor : cor_texto, cx, cy, false);
        }
        cx += largura_item(it) + PILULA_ESPACO;
    }
}

// ------------------------------------------------------------------- telas

void blit_centro(SDL_Surface *s, int cx, int cy)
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

void desenhar_fundo(void) { SDL_BlitSurface(fundo_grade, NULL, screen, NULL); }

// Fuso do console: o config/.tz do Onion, TZ POSIX ("UTC+03:00"), que o NTP
// e a pagina do celular gravam (o runtime.sh o passa aos jogos, mas nao ao
// launcher). Relido a cada 10 s: muda com o Conectar celular aberto. Sem o
// arquivo (simulador), fica o TZ do ambiente.
#define ARQ_FUSO "/mnt/SDCARD/.tmp_update/config/.tz"
static void aplicar_fuso(void)
{
    static time_t lido;
    static char atual[32];
    time_t agora = time(NULL);
    if (lido && agora >= lido && agora - lido < 10)
        return;
    lido = agora;
    char tz[32] = "";
    FILE *f = fopen(ARQ_FUSO, "r");
    if (!f)
        return;
    if (fgets(tz, sizeof(tz), f))
        tz[strcspn(tz, "\r\n")] = '\0';
    fclose(f);
    if (!*tz || strcmp(tz, atual) == 0)
        return;
    snprintf(atual, sizeof(atual), "%s", tz);
    setenv("TZ", tz, 1);
    tzset();
}

// Hora local "HH:MM". INSERT_RELOGIO fixa um valor (capturas de teste).
static void hora_atual(char *saida, size_t n)
{
    const char *fixo = getenv("INSERT_RELOGIO");
    if (fixo) {
        snprintf(saida, n, "%s", fixo);
        return;
    }
    aplicar_fuso();
    time_t agora = time(NULL);
    strftime(saida, n, "%H:%M", localtime(&agora));
}

// Topo: relogio | centro (sistema com L/R, ou titulo da tela) | bateria.
// `posicao` ("3/12", so na biblioteca) vai na pilula do sistema, entre os gatilhos.
void desenhar_topo(const char *centro, const char *posicao)
{
    char hora[8];
    hora_atual(hora, sizeof(hora));
    item_t relogio[] = {{IT_TEXTO, hora, 0, 0}};
    chip(MARGEM, TOPO_CY, ANCORA_ESQ, 0, relogio, 1);

    if (centro) {
        item_t sis[] = {{IT_GATILHO, "L", 0, 0},
                        {IT_TEXTO, centro, 0, 0},
                        {IT_TEXTO, posicao, 0, COR_TEXTO_SECUNDARIO},
                        {IT_GATILHO, "R", 0, 0}};
        if (posicao && !posicao[0]) { // so os botoes L/R ao lado do titulo (o contador mora na base)
            item_t so_botoes[] = {sis[0], sis[1], sis[3]};
            chip(320, TOPO_CY, ANCORA_CENTRO, 0, so_botoes, 3);
        }
        else if (posicao)
            chip(320, TOPO_CY, ANCORA_CENTRO, 0, sis, 4);
        else
            chip(320, TOPO_CY, ANCORA_CENTRO, 0, &sis[1], 1);
    }

    // Bateria: icone + numero; abaixo do limite, cor de perigo (nunca so a cor)
    int nivel = ler_bateria();
    if (nivel >= 0) {
        char pct[16];
        snprintf(pct, sizeof(pct), "%d%%", nivel);
        bool alerta = nivel < BATERIA_ALERTA;
        icone_t ic = alerta ? IC_BATERIA_ALERTA : nivel >= 70 ? IC_BATERIA_CHEIA
                                              : nivel >= 30   ? IC_BATERIA_MEDIA
                                                              : IC_BATERIA_BAIXA;
        Uint32 cor = alerta ? COR_PERIGO : 0;
        item_t bat[] = {{IT_ICONE, NULL, ic, cor}, {IT_TEXTO, pct, 0, cor}};
        chip(640 - MARGEM, TOPO_CY, ANCORA_DIR, 0, bat, 2);
    }
}

// Acoes no canto inferior: primeira a esquerda, segunda a direita.
void desenhar_acoes(const char *botao_esq, const char *rotulo_esq, Uint32 cheia_esq, const char *botao_dir,
                    const char *rotulo_dir)
{
    item_t esq[] = {{IT_BOTAO, botao_esq, 0, 0}, {IT_TEXTO, rotulo_esq, 0, 0}};
    chip(MARGEM, BASE_CY, ANCORA_ESQ, cheia_esq, esq, 2);
    if (botao_dir) {
        item_t dir[] = {{IT_BOTAO, botao_dir, 0, 0}, {IT_TEXTO, rotulo_dir, 0, 0}};
        chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, dir, 2);
    }
}

// ------------------------------------------------------------ giro do 3D
//
// So o cartucho do centro gira. A volta comeca de frente (igual ao cartucho
// guardado no cache) e acelera; GIRO_TEMPO ms sem botao, ela freia ate fechar
// a volta e parar de frente, e o launcher volta a dormir. Um botao durante o
// freio retoma do angulo em que esta; trocar de jogo ou de sistema recomeca de
// frente. Ao inserir, giro_alinhar fecha a volta mais depressa.

static Uint32 giro_t0, giro_botao; // inicio da volta atual e ultimo botao
static double giro_base;           // angulo de onde a volta atual partiu
static bool giro_parado = true;
static bool giro_freando;
static Uint32 giro_freio_t0, giro_freio_dur;
static double giro_freio_a0, giro_freio_alvo;

static double giro_livre(Uint32 t) // angulo girado t ms depois de partir parado
{
    double v = GIRO_VELOCIDADE / 1000.0;
    if (t < GIRO_ACELERACAO)
        return v * t * t / (2.0 * GIRO_ACELERACAO);
    return v * (t - GIRO_ACELERACAO / 2.0);
}

// Freia de a0 ate `alvo` (uma volta inteira) em `dur` ms, desacelerando por igual.
static void giro_frear(double a0, double alvo, Uint32 dur)
{
    giro_freando = true;
    giro_freio_t0 = SDL_GetTicks();
    giro_freio_a0 = a0;
    giro_freio_alvo = alvo;
    giro_freio_dur = dur ? dur : 1;
}

// Angulo agora; falso se esta parado de frente.
static bool giro_angulo(double *a)
{
    if (giro_parado)
        return false;
    Uint32 agora = SDL_GetTicks();
    if (!giro_freando && agora - giro_botao >= GIRO_TEMPO) {
        // no ritmo da volta: a velocidade cai a zero na proxima volta inteira
        // (pelo menos um quarto adiante)
        double a0 = giro_base + giro_livre(agora - giro_t0);
        double alvo = ceil((a0 + 90) / 360) * 360;
        giro_frear(a0, alvo, (Uint32)(2 * (alvo - a0) / (GIRO_VELOCIDADE / 1000.0)));
    }
    if (giro_freando) {
        double x = (double)(agora - giro_freio_t0) / giro_freio_dur;
        if (x >= 1) {
            giro_parado = true;
            giro_freando = false;
            return false;
        }
        *a = giro_freio_a0 + (giro_freio_alvo - giro_freio_a0) * (1 - (1 - x) * (1 - x));
        return true;
    }
    *a = giro_base + giro_livre(agora - giro_t0);
    return true;
}

// Parte de `base` graus, do repouso.
static void giro_partir(double base)
{
    giro_t0 = giro_botao = SDL_GetTicks();
    giro_base = base;
    giro_parado = giro_freando = false;
}

static void giro_recomecar(void) { giro_partir(0); }

// Botao que nao troca o jogo: adia a parada, ou volta a girar do angulo atual.
static void giro_botao_apertado(void)
{
    double a = 0;
    if (giro_parado)
        giro_partir(0);
    else if (giro_freando) {
        giro_angulo(&a);
        giro_partir(fmod(a, 360));
    }
    else
        giro_botao = SDL_GetTicks();
}

// Ao inserir: fecha a volta e para de frente. Devolve quantos ms leva (0: ja de frente).
static Uint32 giro_alinhar(void)
{
    double a;
    if (getenv("INSERT_GIRO") || !giro_angulo(&a))
        return 0;
    double alvo = ceil(a / 360) * 360;
    if (alvo - a < 1) {
        giro_parado = true;
        return 0;
    }
    Uint32 dur = GIRO_ALINHAR_MIN + (Uint32)((alvo - a) * GIRO_ALINHAR_GRAU);
    giro_frear(a, alvo, dur);
    return dur;
}

// Pose do cartucho do centro agora; falso se esta parado de frente.
// INSERT_GIRO fixa um angulo (capturas de teste) e nunca anima.
static bool giro_pose(pose3d_t *pose)
{
    const char *fixo = getenv("INSERT_GIRO");
    double a;
    if (fixo)
        a = atof(fixo);
    else if (!giro_angulo(&a))
        return false;
    // o balanco depende do angulo: zera de frente, entao a volta comeca e
    // termina igual ao cartucho parado
    double r = a * M_PI / 180;
    pose->giro = (float)a;
    pose->inclinacao = (float)(GIRO_INCLINACAO * sin(r));
    pose->rolagem = (float)(GIRO_ROLAGEM * sin(2 * r));
    return true;
}

// O label do cartucho composto, como superficie que aponta para os pixels de
// `foco` (sem copia): o 3D ao vivo o estica sobre a face do label.
static SDL_Surface *label_do_foco(cache_t *c, const molde_t *m)
{
    if (!c->label3d) {
        SDL_Rect lb = m->label_foco;
        SDL_PixelFormat *f = c->foco->format;
        c->label3d = SDL_CreateRGBSurfaceFrom((Uint8 *)c->foco->pixels + lb.y * c->foco->pitch + lb.x * 4, lb.w,
                                              lb.h, 32, c->foco->pitch, f->Rmask, f->Gmask, f->Bmask, f->Amask);
    }
    return c->label3d;
}

// `pos` e a posicao animada (fracionaria) do carrossel; `dx`/`dy` deslocam
// a pilha inteira na troca de sistema e na insercao.
static void desenhar_pilha(int s, double pos, int dx, int dy_foco, const pose3d_t *giro)
{
    int foco = (int)floor(pos + 0.5);
    // Parada, a pilha mostra o foco e um vizinho de cada lado; o segundo so
    // entra quando o carrossel anda. Na troca de sistema (dx != 0) a pilha
    // inteira desliza: com o segundo vizinho, o do sistema que sai cruzava a
    // tela e ficava no ultimo quadro da animacao.
    int alcance = dx ? 1 : 2;
    for (int k = foco - alcance; k <= foco + alcance; k++) {
        if (k < 0 || k >= tam_pilha[s])
            continue;
        int cx = 320 + (int)((k - pos) * CARROSSEL_PASSO) + dx;
        if (cx < -200 || cx > 840)
            continue;
        cache_t *c = obter(s, k);
        if (k == foco && giro) { // girando: desenhado ao vivo
            int cy = cartucho_cy(s) + dy_foco;
            c3d_desenhar(screen, cx + SOMBRA_DESLOC, cy + SOMBRA_DESLOC, CARTUCHO_3D_ALTURA, *giro, NULL,
                         C3D_SOLIDO(COR_SOMBRA), NULL);
            c3d_desenhar(screen, cx, cy, CARTUCHO_3D_ALTURA, *giro, label_do_foco(c, &moldes[s]), 0, NULL);
        }
        else if (k == foco) {
            SDL_Rect sombra = {cx - c->foco->w / 2 + SOMBRA_DESLOC,
                               cartucho_cy(s) - c->foco->h / 2 + SOMBRA_DESLOC + dy_foco, 0, 0};
            SDL_BlitSurface(moldes[s].foco_sombra, NULL, screen, &sombra);
            blit_centro(c->foco, cx, cartucho_cy(s) + dy_foco);
        }
        else
            blit_centro(c->vizinho[k < foco ? LADO_ESQ : LADO_DIR], cx, cartucho_cy(s));
    }
}

// Nome do jogo em foco: pilula preenchida com o A (a acao principal e jogar).
// Nome longo vira uma linha com reticencias.
static void desenhar_nome(int s, int dx)
{
    if (tam_pilha[s] == 0)
        return;
    char linha[1][MAX_NOME];
    int max = 640 - 2 * MARGEM - 2 * PILULA_PADDING - BOTAO_TAM - PILULA_ESPACO;
    quebrar(fonte_body, jogos[pilha[s][foco_pilha[s]]].nome, max, linha, 1);
    item_t nome[] = {{IT_BOTAO, "A", 0, 0}, {IT_TEXTO, linha[0], 0, 0}};
    chip(320 + dx, nome_cy(s), ANCORA_CENTRO, COR_ACAO, nome, 2);
}

static void desenhar_vazio(void)
{
    desenhar_fundo();
    desenhar_topo(NULL, NULL);
    desenhar_icone(IC_PASTA, 320, 170, COR_TEXTO_SECUNDARIO);
    if (num_jogos > 0) { // ha jogos no cartao, todos ocultos
        texto(fonte_body, "Todos os jogos estão ocultos.", COR_TEXTO, 320, 230, true);
        texto(fonte_body, "Mostre de novo pelo celular,", COR_TEXTO_SECUNDARIO, 320, 270, true);
        texto(fonte_body, "no painel de cada jogo.", COR_TEXTO_SECUNDARIO, 320, 300, true);
    }
    else {
        texto(fonte_body, "Nenhum jogo no cartão.", COR_TEXTO, 320, 230, true);
        texto(fonte_body, "Envie pelo celular ou copie", COR_TEXTO_SECUNDARIO, 320, 270, true);
        texto(fonte_body, "para a pasta Roms do cartão.", COR_TEXTO_SECUNDARIO, 320, 300, true);
    }
    desenhar_acoes("X", "Ajustes", 0, "A", "Conectar celular");
}

// Ajustes: lista de itens. Tema e imagem trocam na hora; os demais abrem uma tela.
typedef enum { AJ_TEMA,
               AJ_IMAGEM,
               AJ_SONS,
               AJ_WIFI,
               AJ_CONECTAR,
               AJ_CAPAS,
               AJ_CONTROLES,
               AJ_ARMAZENAMENTO,
               AJ_SOBRE,
               NUM_AJUSTES } ajuste_t;
static const char *AJUSTES_ROTULO[NUM_AJUSTES] = {"Tema", "Imagem do jogo", "Sons", "Wi-Fi", "Conectar celular",
                                                  "Buscar capas", "Controles", "Armazenamento", "Sobre"};
static const icone_t AJUSTES_ICONE[NUM_AJUSTES] = {IC_LUA, IC_BORDAS, IC_VOLUME, IC_WIFI, IC_CELULAR,
                                                   IC_CAPAS, IC_CONTROLE, IC_DESEMPENHO, IC_SOBRE};

// O que o item faz, numa linha de ajuda sob o item selecionado. "Imagem do
// jogo" com o valor "Pixel perfect" sozinho nao explicava.
// Uma linha so (ate 40 caracteres): com 6 itens, uma ajuda de 2 linhas
// empurrava o ultimo para baixo das acoes.
static const char *ajuste_ajuda(ajuste_t i)
{
    switch (i) {
    case AJ_TEMA:
        return "Cores da interface: escuro ou claro.";
    case AJ_IMAGEM:
        return imagem_cheia ? "Amplia ao máximo, sem distorcer."
                            : "Escala inteira: pixels nítidos.";
    case AJ_SONS:
        return "Sons ao navegar e inserir cartuchos.";
    case AJ_WIFI:
        return "Internet para buscar capas no console.";
    case AJ_CONECTAR:
        return "Envie jogos e capas pelo celular.";
    case AJ_CAPAS:
        return "Busca no SteamGridDB os jogos sem capa.";
    case AJ_ARMAZENAMENTO:
        return "Espaço de cada jogo, saves e capturas.";
    case AJ_CONTROLES:
        return "Botões e atalhos do console.";
    default:
        return "Versão e espaço livre no cartão.";
    }
}

static void desenhar_ajustes(int selecionado)
{
    desenhar_fundo();
    desenhar_topo("Ajustes", NULL);

    int y = AJUSTES_TOPO;
    for (int i = 0; i < NUM_AJUSTES; i++) {
        int cy = y + AJUSTES_ITEM / 2;
        if (i == selecionado)
            faixa_foco(MARGEM, y, 640 - 2 * MARGEM, AJUSTES_ITEM);
        int x = MARGEM + PILULA_PADDING, x_rotulo = x + 24 + ESPACO_2;
        icone_t ic = i == AJ_TEMA && tema != &TEMA_ESCURO ? IC_SOL : AJUSTES_ICONE[i];
        desenhar_icone(ic, x + 12, cy, COR_TEXTO);
        texto(fonte_body, AJUSTES_ROTULO[i], COR_TEXTO, x_rotulo, cy, false);
        char valor[64];
        if (i == AJ_IMAGEM)
            snprintf(valor, sizeof(valor), "< %s >", imagem_cheia ? "Tela cheia" : "Pixel perfect");
        else if (i == AJ_TEMA)
            snprintf(valor, sizeof(valor), "< %s >", tema->rotulo);
        else if (i == AJ_SONS)
            snprintf(valor, sizeof(valor), "< %s >", sons_ligados ? "Ligados" : "Desligados");
        else if (i == AJ_WIFI) {
            char resumo[48];
            wifi_resumo(resumo, sizeof(resumo));
            snprintf(valor, sizeof(valor), "%s >", resumo);
        }
        else
            snprintf(valor, sizeof(valor), ">"); // abre uma tela
        texto(fonte_body, valor, i == selecionado ? COR_TEXTO : COR_TEXTO_SECUNDARIO,
              640 - MARGEM - PILULA_PADDING - largura_texto(fonte_body, valor), cy, false);
        y += AJUSTES_ITEM + ESPACO_1;

        // Ajuda sob o item selecionado, alinhada ao rotulo; empurra os de baixo
        if (i == selecionado) {
            char linhas[2][MAX_NOME];
            int n = quebrar(fonte_body, ajuste_ajuda(i), 640 - MARGEM - PILULA_PADDING - x_rotulo, linhas, 2);
            for (int k = 0; k < n; k++)
                texto(fonte_body, linhas[k], COR_TEXTO_SECUNDARIO, x_rotulo, y + k * AJUDA_LINHA + AJUDA_LINHA / 2 - ESPACO_1,
                      false);
            y += n * AJUDA_LINHA + ESPACO_2;
        }
    }
    bool abre = selecionado != AJ_TEMA && selecionado != AJ_IMAGEM && selecionado != AJ_SONS;
    desenhar_acoes("A", abre ? "Abrir" : "Alterar", COR_ACAO, "B", "Voltar");
}

// ------------------------------------------------------------- controles
//
// Tabela de atalhos (docs/ux/atalhos.md): o que nada na interface ensina,
// como L2/R2, MENU + A e os atalhos do sistema. Cada linha tem as teclas
// numa string: "(A)" e botao redondo, "+" liga uma combinacao e o resto e
// tecla com nome (L1, MENU, POWER).

static const atalho_t ATALHOS_BIBLIOTECA[] = {
    {NULL, "Na biblioteca"},
    {"L1 R1", "Sistema"},
    {"L2 R2", "Letra"},
    {"(A)", "Jogar"},
    {"(X)", "Ajustes"},
    {"(Y)", "Opções"},
};
static const atalho_t ATALHOS_SISTEMA[] = {
    {NULL, "Sistema"},
    {"MENU + (A)", "Menu rápido"},
    {"MENU + ↑↓", "Brilho"},
    {"MENU + R1", "Screenshot"},
    {"VOL±", "Volume"},
    {"POWER", "Toque: suspende"},
    {"POWER", "Segure: desliga"},
    {"MENU", "Segure: atalhos"},
};
static const atalho_t ATALHOS_JOGO[] = {
    {NULL, "No jogo"},
    {"MENU", "Salva e volta"},
};

// Varias tabelas empilhadas numa coluna, com as acoes alinhadas entre elas.
typedef struct {
    const atalho_t *at;
    int n;
} secao_t;
#define NUM_ATALHOS(a) ((int)(sizeof(a) / sizeof(a[0])))

// Desenha (ou so mede, com `desenhar` falso) as teclas de um atalho a partir de `x`.
int teclas_atalho(const char *teclas, int x, int cy, bool desenhar)
{
    char copia[32];
    snprintf(copia, sizeof(copia), "%s", teclas);
    int x0 = x;
    for (char *p = strtok(copia, " "); p; p = strtok(NULL, " ")) {
        int w;
        if (p[0] == '(') { // botao redondo: "(A)"
            char letra[2] = {p[1], '\0'};
            w = BOTAO_TAM;
            if (desenhar)
                botao_redondo(x, cy, letra, COR_ACAO, COR_ACAO_TEXTO);
        }
        else if (strcmp(p, "+") == 0) {
            w = largura_texto(fonte_body, p);
            if (desenhar)
                texto(fonte_body, p, COR_TEXTO_SECUNDARIO, x, cy, false);
        }
        else {
            w = largura_texto(fonte_body, p) + 2 * TECLA_FOLGA;
            if (w < BOTAO_TAM)
                w = BOTAO_TAM;
            if (desenhar) {
                retangulo_cortado(x, cy - BOTAO_TAM / 2, w, BOTAO_TAM, COR_ACAO);
                texto(fonte_body, p, COR_ACAO_TEXTO, x + w / 2, cy, true);
            }
        }
        x += w + ESPACO_1;
    }
    return x - x0 - ESPACO_1;
}

// Uma coluna da tabela: titulos em cor secundaria, acoes alinhadas depois
// da maior fileira de teclas da coluna. `x` negativo centraliza a coluna.
static void coluna_secoes(const secao_t *sec, int ns, int x)
{
    int x_acao = 0, w_acao = 0;
    for (int s = 0; s < ns; s++)
        for (int i = 0; i < sec[s].n; i++) {
            const atalho_t *a = &sec[s].at[i];
            if (a->teclas && teclas_atalho(a->teclas, 0, 0, false) > x_acao)
                x_acao = teclas_atalho(a->teclas, 0, 0, false);
            if (a->teclas && largura_texto(fonte_body, a->acao) > w_acao)
                w_acao = largura_texto(fonte_body, a->acao);
        }
    x_acao += ESPACO_2;
    if (x < 0)
        x = (640 - x_acao - w_acao) / 2;
    x_acao += x;
    int cy = CONTROLES_TOPO + CONTROLES_LINHA / 2;
    for (int s = 0; s < ns; s++)
        for (int i = 0; i < sec[s].n; i++, cy += CONTROLES_LINHA) {
            const atalho_t *a = &sec[s].at[i];
            if (!a->teclas) {
                if (s > 0 || i > 0)
                    cy += ESPACO_2; // respiro antes de uma secao nova
                texto(fonte_body, a->acao, COR_TEXTO_SECUNDARIO, x, cy, false);
                continue;
            }
            teclas_atalho(a->teclas, x, cy, true);
            texto(fonte_body, a->acao, COR_TEXTO, x_acao, cy, false);
        }
}

// Uma lista so (mapa de cada sistema, controles_jogo.c)
void coluna_atalhos(const atalho_t *at, int n, int x)
{
    const secao_t sec = {at, n};
    coluna_secoes(&sec, 1, x);
}

// Tabela de atalhos, entre o topo e as acoes. Completa (biblioteca, sistema e
// jogo, em duas colunas) nos Controles e na tela do MENU segurado; so o que
// vale no jogo, numa coluna central, na imagem que o keymon mostra no jogo.
void desenhar_tabela_atalhos(bool no_jogo)
{
    if (no_jogo) {
        const secao_t col[] = {{ATALHOS_JOGO, NUM_ATALHOS(ATALHOS_JOGO)}, {ATALHOS_SISTEMA, NUM_ATALHOS(ATALHOS_SISTEMA)}};
        coluna_secoes(col, 2, -1);
        return;
    }
    const secao_t col1[] = {{ATALHOS_BIBLIOTECA, NUM_ATALHOS(ATALHOS_BIBLIOTECA)}};
    const secao_t col2[] = {{ATALHOS_SISTEMA, NUM_ATALHOS(ATALHOS_SISTEMA)}, {ATALHOS_JOGO, NUM_ATALHOS(ATALHOS_JOGO)}};
    coluna_secoes(col1, 1, CONTROLES_COL1_X);
    coluna_secoes(col2, 2, CONTROLES_COL2_X);
}

// Paginas: 0 sao os atalhos; 1 em diante, o mapa de cada sistema (o mesmo
// que aparece ao inserir o cartucho). L1/R1 ou o direcional trocam.
#define CONTROLES_PAGINAS (1 + NUM_SISTEMAS)

static void desenhar_controles(int pagina)
{
    desenhar_fundo();
    desenhar_topo("Controles", pagina ? SISTEMAS[pagina - 1].rotulo : "Atalhos");
    if (pagina) {
        remapear_desenhar(pagina - 1);
        desenhar_acoes("X", "Padrão", 0, "B", "Voltar");
    }
    else {
        desenhar_tabela_atalhos(false);
        desenhar_acoes("B", "Voltar", 0, NULL, NULL);
    }
}

// ----------------------------------------------------------------- sobre

#define ARQ_VERSAO "/mnt/SDCARD/.tmp_update/onionVersion/version.txt"

static char sobre_versao[32], sobre_espaco[64];

// "12,3 GB" (decimal, como na etiqueta do cartao) ou "850 MB".
static void formatar_tamanho(unsigned long long bytes, char *saida, size_t n)
{
    if (bytes >= 1000000000ULL) {
        unsigned long long dec = (bytes + 50000000ULL) / 100000000ULL; // decimos de GB
        snprintf(saida, n, "%llu,%llu GB", dec / 10, dec % 10);
    }
    else
        snprintf(saida, n, "%llu MB", (bytes + 500000ULL) / 1000000ULL);
}

// Le versao e espaco livre ao abrir a tela (nao a cada quadro). Versao:
// INSERT_VERSAO (simulador), o version.txt do cartao ou "dev". A base de
// origem (base.txt, gravado pelo build) fica so no diagnostico.
static void sobre_ler(const char *roms)
{
    const char *env = getenv("INSERT_VERSAO");
    sobre_versao[0] = '\0';
    if (env)
        snprintf(sobre_versao, sizeof(sobre_versao), "%s", env);
    else
        ler_arquivo(ARQ_VERSAO, sobre_versao, sizeof(sobre_versao));
    sobre_versao[strcspn(sobre_versao, "\r\n")] = '\0';
    if (!sobre_versao[0])
        snprintf(sobre_versao, sizeof(sobre_versao), "dev");

    struct statvfs fs;
    if (statvfs(roms, &fs) == 0) {
        char livre[24], total[24];
        formatar_tamanho((unsigned long long)fs.f_bavail * fs.f_frsize, livre, sizeof(livre));
        formatar_tamanho((unsigned long long)fs.f_blocks * fs.f_frsize, total, sizeof(total));
        snprintf(sobre_espaco, sizeof(sobre_espaco), "%s de %s", livre, total);
    }
    else
        snprintf(sobre_espaco, sizeof(sobre_espaco), "indisponível");
}

static void desenhar_sobre(void)
{
    desenhar_fundo();
    desenhar_topo("Sobre", NULL);
    const char *rotulos[] = {"Versão", "Espaço livre"};
    const char *valores[] = {sobre_versao, sobre_espaco};
    for (int i = 0; i < 2; i++) {
        int cy = AJUSTES_TOPO + i * (AJUSTES_LINHA + ESPACO_2) + AJUSTES_LINHA / 2;
        texto(fonte_body, rotulos[i], COR_TEXTO_SECUNDARIO, MARGEM + PILULA_PADDING, cy, false);
        texto(fonte_body, valores[i], COR_TEXTO, 640 - MARGEM - PILULA_PADDING - largura_texto(fonte_body, valores[i]),
              cy, false);
    }
    desenhar_acoes("B", "Voltar", 0, NULL, NULL);
}

void apresentar(void)
{
    Uint32 t_apresentar = SDL_GetTicks();
    if (sim_escala > 1)
        sim_ampliar(screen, video);
    else if (tela_hw) {
        SDL_BlitSurface(screen, NULL, tela_hw, NULL);
        SDL_BlitSurface(tela_hw, NULL, video, NULL);
    }
    else
        SDL_BlitSurface(screen, NULL, video, NULL);
    SDL_Flip(video);
    apresentar_ms_acum += SDL_GetTicks() - t_apresentar;
}

// --------------------------------------------------------------- recentes

// Acorda o launcher na virada de cada minuto: parado ele dorme em
// SDL_WaitEvent, e sem isso o relogio (e a bateria) congelariam na tela.
static Uint32 tique_do_relogio(Uint32 intervalo, void *param)
{
    (void)intervalo;
    (void)param;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
    time_t agora = time(NULL);
    return (60 - localtime(&agora)->tm_sec) * 1000;
}

// ------------------------------------------------------- opcoes do jogo (Y)

void esvaziar_cache(void)
{
    for (int s = 0; s < NUM_SISTEMAS; s++)
        for (int i = 0; i < JANELA_CACHE; i++)
            liberar_cache(&cache[s][i]);
}

// Proxima capa disponivel para o jogo, na direcao `dir`.
static capa_t proxima_capa(const jogo_t *j, capa_t atual, int dir)
{
    for (int k = 1; k <= NUM_CAPAS; k++) {
        capa_t c = (atual + dir * k + NUM_CAPAS * 2) % NUM_CAPAS;
        if (capa_disponivel(j, c))
            return c;
    }
    return atual;
}

// O que a confirmacao de apagar leva do cartao: so o jogo (os saves ficam
// para quando ele voltar), so os saves (o jogo continua), so as capturas de
// tela (idem) ou o jogo e os saves.
typedef enum { APAGA_JOGO,
               APAGA_SAVE,
               APAGA_FOTOS,
               APAGA_TUDO,
               NUM_APAGA } apagar_modo_t;

// Apaga do cartao o que `modo` pede. Jogo apagado (ROM, imagem da Imgs,
// recentes e, com APAGA_TUDO, saves, nota e manual): refaz as pilhas e o foco
// fica na mesma posicao, o proximo jogo assume. Devolve false quando o jogo
// continua na biblioteca (so os saves).
static bool apagar_jogo(int idx, apagar_modo_t modo, const char *arq_recentes, const char *arq_capas)
{
    if (modo != APAGA_FOTOS)
        registro_evento(REG_LAUNCHER, modo == APAGA_SAVE ? "save_apagado" : "jogo_apagado",
                        "sistema=%s nome=%s saves=%d", SISTEMAS[jogos[idx].sistema].chave, jogos[idx].nome,
                        modo != APAGA_JOGO);
    if (modo == APAGA_SAVE) {
        apagar_saves(jogos[idx].caminho);
        return false;
    }
    if (modo == APAGA_FOTOS) {
        registro_evento(REG_LAUNCHER, "capturas_apagadas", "sistema=%s nome=%s", SISTEMAS[jogos[idx].sistema].chave,
                        jogos[idx].nome);
        armazenamento_apagar_capturas(jogos[idx].caminho);
        return false;
    }
    apagar_arquivos_do_jogo(jogos[idx].caminho, modo == APAGA_TUDO, arq_recentes);

    memmove(&jogos[idx], &jogos[idx + 1], (num_jogos - idx - 1) * sizeof(jogo_t));
    num_jogos--;
    for (int s = 0; s < NUM_SISTEMAS; s++)
        tam_pilha[s] = 0;
    montar_pilhas();
    for (int s = 0; s < NUM_SISTEMAS; s++)
        if (foco_pilha[s] >= tam_pilha[s])
            foco_pilha[s] = tam_pilha[s] > 0 ? tam_pilha[s] - 1 : 0;
    esvaziar_cache();
    salvar_capas(arq_capas, jogos, num_jogos);
    return true;
}

// Tira o jogo do carrossel sem apagar nada (Roms/.insertos/ocultos). O foco
// fica na mesma posicao, como ao apagar. Mostrar de novo: pelo celular.
static void ocultar_jogo(int idx)
{
    gravar_oculto(jogos[idx].caminho, true);
    jogos[idx].oculto = true;
    for (int s = 0; s < NUM_SISTEMAS; s++)
        tam_pilha[s] = 0;
    montar_pilhas();
    for (int s = 0; s < NUM_SISTEMAS; s++)
        if (foco_pilha[s] >= tam_pilha[s])
            foco_pilha[s] = tam_pilha[s] > 0 ? tam_pilha[s] - 1 : 0;
    esvaziar_cache();
}

// A capa da previa tem imagem sobrando alem do label (sobra de 4 px ou mais)?
// Diz se Posicionar arte tem para onde mover, em x e em y.
static bool previa_move_x, previa_move_y;

// Cartucho em foco com a capa atual do jogo, para a previa das Opcoes.
SDL_Surface *montar_previa(int s, const jogo_t *j)
{
    SDL_Surface *capa = carregar_capa(j, j->capa);
    SDL_Rect lb = moldes[s].label_foco;
    previa_move_x = previa_move_y = false;
    if (capa) {
        double escala = fmax((double)lb.w / capa->w, (double)lb.h / capa->h);
        previa_move_x = capa->w * escala - lb.w >= 4;
        previa_move_y = capa->h * escala - lb.h >= 4;
    }
    SDL_Surface *p = compor_foco(s, capa, j->capa_x, j->capa_y);
    if (capa)
        SDL_FreeSurface(capa);
    return p;
}

typedef enum { OP_INICIO, // Jogar do inicio (abre uma confirmacao)
               OP_CAPA,
               OP_SGDB,
               OP_POSICIONAR, // so com imagem sobrando alem do label
               OP_CAPTURAS,   // sempre na lista; sem capturas fica apagada
               OP_NOTA,       // so com nota (escrita pelo celular)
               OP_OCULTAR,
               OP_APAGAR,
               NUM_OPCOES } opcao_t;

static bool opcao_disponivel(opcao_t o) { return o != OP_NOTA || info_tem_nota(); }

// Posicionar arte aparece sempre, mas so abre quando sobra imagem alem do label
static bool pode_posicionar(void) { return previa_move_x || previa_move_y; }

// Proxima opcao disponivel na direcao `dir`, ou a mesma no fim da lista.
static opcao_t opcao_vizinha(opcao_t atual, int dir)
{
    for (int o = (int)atual + dir; o >= 0 && o < NUM_OPCOES; o += dir)
        if (opcao_disponivel(o))
            return o;
    return atual;
}

// Opcoes: cartucho com a previa da capa a esquerda, lista a direita e,
// embaixo dela, discretas, as horas jogadas.
static void desenhar_opcoes(int s, opcao_t sel, SDL_Surface *previa)
{
    jogo_t *j = &jogos[pilha[s][foco_pilha[s]]];
    desenhar_fundo();
    desenhar_topo("Opções", NULL);

    SDL_Rect sombra = {OPCOES_CARTUCHO_CX - previa->w / 2 + SOMBRA_DESLOC,
                       cartucho_cy(s) - previa->h / 2 + SOMBRA_DESLOC, 0, 0};
    SDL_BlitSurface(moldes[s].foco_sombra, NULL, screen, &sombra);
    blit_centro(previa, OPCOES_CARTUCHO_CX, cartucho_cy(s));
    // Nome em ate 2 linhas: a pilula cresce para baixo, o topo fica onde a
    // pilula de uma linha comeca. Centrada no cartucho, ela nao passa da margem.
    char nome[2][MAX_NOME];
    int n = quebrar(fonte_body, j->nome, 2 * (OPCOES_CARTUCHO_CX - MARGEM - PILULA_PADDING), nome, 2);
    int w = 0;
    for (int i = 0; i < n; i++)
        if (largura_texto(fonte_body, nome[i]) > w)
            w = largura_texto(fonte_body, nome[i]);
    w += 2 * PILULA_PADDING;
    int topo = nome_cy(s) - PILULA_ALTURA / 2;
    pilula(OPCOES_CARTUCHO_CX - w / 2, topo, w, PILULA_ALTURA + (n - 1) * TIPO_BODY, 0);
    for (int i = 0; i < n; i++)
        texto(fonte_body, nome[i], COR_TEXTO, OPCOES_CARTUCHO_CX, nome_cy(s) + i * TIPO_BODY, true);

    const char *rotulos[NUM_OPCOES] = {"Jogar do início", "Capa", "Buscar capa", "Posicionar arte",
                                       "Capturas", "Nota", "Ocultar jogo", "Apagar jogo"};
    // Grupos por intencao, separados por um respiro (sem linhas): jogar | capa | registro | remover
    static const int GRUPO[NUM_OPCOES] = {0, 1, 1, 1, 2, 2, 3, 3};
    int y = AJUSTES_TOPO, grupo_ant = 0;
    for (int i = 0; i < NUM_OPCOES; i++) {
        if (!opcao_disponivel(i))
            continue;
        if (GRUPO[i] != grupo_ant) {
            y += OPCOES_GRUPO_ESPACO;
            grupo_ant = GRUPO[i];
        }
        int cy = y + OPCOES_LINHA / 2;
        if (i == (int)sel)
            faixa_foco(OPCOES_LISTA_X, y, 640 - MARGEM - OPCOES_LISTA_X, OPCOES_LINHA);
        bool apagado = (i == OP_POSICIONAR && !pode_posicionar()) || (i == OP_CAPTURAS && capturas_total() == 0);
        Uint32 cor = i == OP_APAGAR ? COR_PERIGO : apagado ? COR_TEXTO_DESABILITADO
                                                           : COR_TEXTO;
        texto(fonte_body, rotulos[i], cor, OPCOES_LISTA_X + PILULA_PADDING, cy, false);
        Uint32 cor_valor = i == (int)sel ? COR_TEXTO : COR_TEXTO_SECUNDARIO;
        if (i == OP_CAPA) {
            char valor[64];
            snprintf(valor, sizeof(valor), "< %s >", CAPA_ROTULO[j->capa]);
            texto(fonte_body, valor, cor_valor, 640 - MARGEM - PILULA_PADDING - largura_texto(fonte_body, valor), cy,
                  false);
        }
        else if (i == OP_CAPTURAS) {
            char valor[16];
            if (capturas_total() > 0)
                snprintf(valor, sizeof(valor), "%d >", capturas_total());
            else
                snprintf(valor, sizeof(valor), "nenhuma");
            texto(fonte_body, valor, capturas_total() > 0 ? cor_valor : COR_TEXTO_DESABILITADO,
                  640 - MARGEM - PILULA_PADDING - largura_texto(fonte_body, valor), cy, false);
        }
        else if (i == OP_INICIO || i == OP_SGDB || (i == OP_POSICIONAR && pode_posicionar()) || i == OP_NOTA) // abrem uma tela
            texto(fonte_body, ">", cor_valor, 640 - MARGEM - PILULA_PADDING - largura_texto(fonte_body, ">"), cy, false);
        y += OPCOES_LINHA;
    }
    info_desenhar_atividade(OPCOES_LISTA_X + PILULA_PADDING, y + ESPACO_1 + TIPO_BODY / 2,
                            640 - MARGEM - PILULA_PADDING - OPCOES_LISTA_X - PILULA_PADDING);
    // Como nos Ajustes, a capa vale na hora: A (ou <- / ->) so alterna
    if (sel == OP_APAGAR)
        desenhar_acoes("A", "Apagar", COR_PERIGO, "B", "Voltar");
    else if (sel == OP_INICIO)
        desenhar_acoes("A", "Jogar", COR_ACAO, "B", "Voltar");
    else if (sel == OP_SGDB)
        desenhar_acoes("A", "Buscar", COR_ACAO, "B", "Voltar");
    else if (sel == OP_POSICIONAR && !pode_posicionar())
        desenhar_acoes("B", "Voltar", 0, NULL, NULL); // nada a mover: sem acao primaria
    else if (sel == OP_POSICIONAR)
        desenhar_acoes("A", "Posicionar", COR_ACAO, "B", "Voltar");
    else if (sel == OP_CAPTURAS && capturas_total() == 0)
        desenhar_acoes("B", "Voltar", 0, NULL, NULL); // nada a ver: sem acao primaria
    else if (sel == OP_CAPTURAS)
        desenhar_acoes("A", "Ver", COR_ACAO, "B", "Voltar");
    else if (sel == OP_NOTA)
        desenhar_acoes("A", "Ler", COR_ACAO, "B", "Voltar");
    else if (sel == OP_OCULTAR)
        desenhar_acoes("A", "Ocultar", COR_ACAO, "B", "Voltar");
    else
        desenhar_acoes("A", "Alterar", COR_ACAO, "B", "Voltar");
}

// Posicionar arte: o cartucho com a capa, a esquerda, e a direita o que os
// botoes fazem. A arte anda no sentido do botao; so anda no eixo em que sobra imagem.
static void desenhar_posicionar(int s, const jogo_t *j, SDL_Surface *previa)
{
    desenhar_fundo();
    desenhar_topo("Posicionar arte", NULL);
    SDL_Rect sombra = {OPCOES_CARTUCHO_CX - previa->w / 2 + SOMBRA_DESLOC,
                       cartucho_cy(s) - previa->h / 2 + SOMBRA_DESLOC, 0, 0};
    SDL_BlitSurface(moldes[s].foco_sombra, NULL, screen, &sombra);
    blit_centro(previa, OPCOES_CARTUCHO_CX, cartucho_cy(s));
    // So as setas que movem de verdade: tecla sem efeito parece defeito
    static const atalho_t AJUDA_XY[] = {{NULL, "Mover a arte"}, {"←↑↓→", "Move"}, {"(X)", "Centraliza"}};
    static const atalho_t AJUDA_X[] = {{NULL, "Mover a arte"}, {"←→", "Move"}, {"(X)", "Centraliza"}};
    static const atalho_t AJUDA_Y[] = {{NULL, "Mover a arte"}, {"↑↓", "Move"}, {"(X)", "Centraliza"}};
    coluna_atalhos(previa_move_x && previa_move_y ? AJUDA_XY : previa_move_x ? AJUDA_X
                                                                             : AJUDA_Y,
                   3, OPCOES_LISTA_X);
    char linha[48];
    int cy = CONTROLES_TOPO + 3 * CONTROLES_LINHA + 3 * ESPACO_2 + TIPO_BODY;
    if (previa_move_x) {
        snprintf(linha, sizeof(linha), "Horizontal  %d%%", 100 - j->capa_x);
        texto(fonte_body, linha, COR_TEXTO_SECUNDARIO, OPCOES_LISTA_X, cy, false);
        cy += CONTROLES_LINHA;
    }
    if (previa_move_y) {
        snprintf(linha, sizeof(linha), "Vertical  %d%%", 100 - j->capa_y);
        texto(fonte_body, linha, COR_TEXTO_SECUNDARIO, OPCOES_LISTA_X, cy, false);
    }
    desenhar_acoes("A", "Salvar", COR_ACAO, "B", "Cancelar");
}

// Jogar do inicio: o jogo abre como na primeira vez, sem carregar o ponto
// salvo. Confirma porque, ao sair, o ponto salvo deste jogo e trocado.
static void desenhar_confirmar_inicio(const jogo_t *j)
{
    desenhar_fundo();
    desenhar_topo("Jogar do início", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = 140, h = 200;
    pilula(x, y, w, h, 0);
    texto(fonte_body, "Jogar do início?", COR_TEXTO, 320, y + 36, true);
    char nome[1][MAX_NOME];
    quebrar(fonte_body, j->nome, w - 2 * PILULA_PADDING, nome, 1);
    texto(fonte_body, nome[0], COR_TEXTO_SECUNDARIO, 320, y + 70, true);
    texto(fonte_body, "O jogo abre como na primeira vez.", COR_TEXTO, 320, y + 116, true);
    texto(fonte_body, "Os saves do jogo ficam.", COR_TEXTO, 320, y + 144, true);
    texto(fonte_body, "Ao sair, o ponto salvo é trocado.", COR_PERIGO, 320, y + h - 22, true);
    desenhar_acoes("A", "Jogar", COR_ACAO, "B", "Cancelar");
}

// Confirmacao de apagar: sozinha na tela (so fundo, topo e o painel). Por
// cima das Opcoes ela cortava o cartucho e a lista, e numa acao destrutiva
// nao pode haver duvida sobre o que se confirma. A linha de baixo diz, para
// cada escolha, o que fica e o que sai.
static void desenhar_confirmar(const jogo_t *j, apagar_modo_t modo)
{
    static const char *ROTULO[NUM_APAGA] = {"Só o jogo", "Só o save", "Só as capturas", "Jogo e save"};
    static const char *EXPLICA[NUM_APAGA] = {"Os saves ficam no cartão.", "O jogo continua na biblioteca.",
                                             "O jogo e os saves ficam.", "Leva também a nota e o manual."};
    desenhar_fundo();
    desenhar_topo("Apagar", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = 130, h = 236;
    pilula(x, y, w, h, 0);
    texto(fonte_body, "Apagar o quê?", COR_TEXTO, 320, y + 36, true);
    char nome[1][MAX_NOME];
    quebrar(fonte_body, j->nome, w - 2 * PILULA_PADDING, nome, 1);
    texto(fonte_body, nome[0], COR_TEXTO_SECUNDARIO, 320, y + 70, true);
    int ly = y + 104;
    faixa_foco(x + PILULA_PADDING, ly, w - 2 * PILULA_PADDING, AJUSTES_LINHA);
    char valor[32];
    snprintf(valor, sizeof(valor), "< %s >", ROTULO[modo]);
    texto(fonte_body, valor, COR_TEXTO, 320, ly + AJUSTES_LINHA / 2, true);
    texto(fonte_body, EXPLICA[modo], COR_TEXTO_SECUNDARIO, 320, ly + AJUSTES_LINHA + 24, true);
    texto(fonte_body, "Não dá para desfazer.", COR_PERIGO, 320, y + h - 22, true);
    desenhar_acoes("A", "Apagar", COR_PERIGO, "B", "Cancelar");
}

// Confirmacao de ocultar, sozinha na tela como a de apagar: o jogo some da
// biblioteca e so volta pelo celular, entao a tela diz como.
static void desenhar_confirmar_ocultar(const jogo_t *j)
{
    desenhar_fundo();
    desenhar_topo("Ocultar", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = 140, h = 200;
    pilula(x, y, w, h, 0);
    texto(fonte_body, "Ocultar este jogo?", COR_TEXTO, 320, y + 36, true);
    char nome[1][MAX_NOME];
    quebrar(fonte_body, j->nome, w - 2 * PILULA_PADDING, nome, 1);
    texto(fonte_body, nome[0], COR_TEXTO_SECUNDARIO, 320, y + 70, true);
    texto(fonte_body, "Ele sai da biblioteca, mas", COR_TEXTO, 320, y + 116, true);
    texto(fonte_body, "fica no cartão com os saves.", COR_TEXTO, 320, y + 144, true);
    texto(fonte_body, "Mostre de novo pelo celular.", COR_TEXTO_SECUNDARIO, 320, y + h - 22, true);
    desenhar_acoes("A", "Ocultar", COR_ACAO, "B", "Cancelar");
}

// ------------------------------------------------- conectar celular
//
// A tela so mostra o que dois processos escrevem em arquivos chave=valor:
// o insert_conectar.sh (rede do console: etapa, rede, senha, url, erro) e o
// insertServidor que ele sobe (pin, celulares, seq, evento, enviando,
// jogos, capas, saves, apagados, pedido, pedido_nome). O launcher le os
// dois a cada CONECTAR_LEITURA ms enquanto a tela esta aberta e, ao fechar,
// manda SIGTERM ao script, que desliga o servidor e devolve o Wi-Fi.
//
// Sem uso, a tela fecha sozinha (como o B): o hotspot gasta bateria. Uso =
// um pedido do celular (o `pedidos` do servidor muda), um envio em andamento
// (`enviando`), um celular novo esperando A/B ou um botao no console. Passado
// wifi_ocioso_ms() (5 min) sem nada disso, contando de quando a tela abriu,
// conectar_sem_uso() diz que e hora de fechar.

#define CONECTAR_STATUS_REDE "/tmp/insert_conectar"
#define CONECTAR_STATUS_SERVIDOR "/tmp/insert_servidor"
#define CONECTAR_SCRIPT "/mnt/SDCARD/.tmp_update/script/network/insert_conectar.sh"
#define CONECTAR_RESPOSTA "/tmp/insert_conectar_resposta" // A/B ao celular novo, para o servidor
#define CONECTAR_ESPERA_FIM 5000                          // ms para o script desligar a rede antes do SIGKILL

static pid_t conectar_pid = -1;
static SDL_TimerID conectar_timer;
static char conectar_rede[512], conectar_servidor[1024]; // ultima leitura de cada arquivo
static int conectar_codigo_y;                            // codigo escolhido com Y (1 rede, 2 pagina); 0 = automatico
static char conectar_respondido[24];                     // MAC do ultimo pedido respondido (some antes do servidor reler)
static Uint32 conectar_uso;                              // SDL_GetTicks do ultimo uso (abrir, pedido, envio, botao)
static char conectar_pedidos[16];                        // ultimo `pedidos` do servidor visto

// Valor de `chave` num texto "chave=valor" por linha; "" se nao houver.
void valor_kv(const char *texto, const char *chave, char *saida, size_t n)
{
    size_t k = strlen(chave);
    *saida = '\0';
    for (const char *p = texto; p && *p;) {
        if (strncmp(p, chave, k) == 0 && p[k] == '=') {
            const char *v = p + k + 1;
            snprintf(saida, n, "%.*s", (int)strcspn(v, "\n"), v);
            return;
        }
        p = strchr(p, '\n');
        if (p)
            p++;
    }
}

static Uint32 tique_conectar(Uint32 intervalo, void *param)
{
    (void)param;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
    return intervalo;
}

static void conectar_abrir(const char *arq_estado, const char *arq_recentes)
{
    const char *script = getenv("INSERT_CONECTAR");
    if (!script)
        script = CONECTAR_SCRIPT;
    remove(CONECTAR_STATUS_REDE);
    remove(CONECTAR_STATUS_SERVIDOR);
    conectar_rede[0] = conectar_servidor[0] = '\0';
    conectar_codigo_y = 0;
    conectar_respondido[0] = '\0';
    conectar_pedidos[0] = '\0';
    conectar_uso = SDL_GetTicks(); // sem nenhum celular, conta desde a abertura
    remove(CONECTAR_RESPOSTA);
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0); // grupo proprio: no pior caso o launcher encerra tudo junto
        execl("/bin/sh", "sh", script, CONECTAR_STATUS_REDE, CONECTAR_STATUS_SERVIDOR, arq_estado ? arq_estado : "",
              arq_recentes ? arq_recentes : "", (char *)NULL);
        _exit(127);
    }
    conectar_pid = pid;
    if (pid < 0)
        snprintf(conectar_rede, sizeof(conectar_rede), "etapa=erro\nerro=Não deu para ligar o Wi-Fi.\n");
    conectar_timer = SDL_AddTimer(CONECTAR_LEITURA, tique_conectar, NULL);
}

// Rele os arquivos de status. Se o script morreu sem avisar, vira erro.
static void conectar_atualizar(void)
{
    if (conectar_pid > 0 && waitpid(conectar_pid, NULL, WNOHANG) == conectar_pid) {
        conectar_pid = -1;
        snprintf(conectar_rede, sizeof(conectar_rede), "etapa=erro\nerro=A conexão parou.\n");
        conectar_servidor[0] = '\0';
        return;
    }
    if (conectar_pid < 0)
        return;
    ler_arquivo(CONECTAR_STATUS_REDE, conectar_rede, sizeof(conectar_rede));
    ler_arquivo(CONECTAR_STATUS_SERVIDOR, conectar_servidor, sizeof(conectar_servidor));

    // Uso: pedido novo, envio chegando ou celular esperando A/B
    char pedidos[16], enviando[8], pedido[8];
    valor_kv(conectar_servidor, "pedidos", pedidos, sizeof(pedidos));
    valor_kv(conectar_servidor, "enviando", enviando, sizeof(enviando));
    valor_kv(conectar_servidor, "pedido", pedido, sizeof(pedido));
    if (strcmp(pedidos, conectar_pedidos) != 0 || enviando[0] || pedido[0])
        conectar_uso = SDL_GetTicks();
    snprintf(conectar_pedidos, sizeof(conectar_pedidos), "%s", pedidos);
    static bool envio_visto;
    if (enviando[0])
        envio_visto = true;
    else if (envio_visto) { // o envio que estava chegando terminou
        envio_visto = false;
        som_marcar(SOM_SUCESSO, SOM_PRIO_RESULTADO);
    }
    static bool pedido_avisado;
    if (pedido[0] && !pedido_avisado)
        som_marcar(SOM_AVISO, SOM_PRIO_RESULTADO); // celular novo esperando A (permitir) ou B (recusar)
    pedido_avisado = pedido[0] != '\0';
}

// Tempo sem uso esgotado: a tela fecha sozinha. Com um envio em andamento,
// nunca (conectar_atualizar renova o uso a cada leitura).
static bool conectar_sem_uso(void) { return SDL_GetTicks() - conectar_uso >= wifi_ocioso_ms(); }

// Fecha a tela: o script desliga servidor e rede. Devolve true se o celular
// mudou a biblioteca (o launcher reescaneia).
static bool conectar_fechar(void)
{
    char seq[16];
    valor_kv(conectar_servidor, "seq", seq, sizeof(seq));
    if (conectar_timer) {
        SDL_RemoveTimer(conectar_timer);
        conectar_timer = NULL;
    }
    if (conectar_pid > 0) {
        kill(conectar_pid, SIGTERM);
        Uint32 limite = SDL_GetTicks() + CONECTAR_ESPERA_FIM;
        while (waitpid(conectar_pid, NULL, WNOHANG) == 0 && SDL_GetTicks() < limite)
            SDL_Delay(50);
        // o que sobrou do grupo (script travado, servidor orfao)
        kill(-conectar_pid, SIGKILL);
        waitpid(conectar_pid, NULL, WNOHANG);
    }
    conectar_pid = -1;
    return atoi(seq) > 0;
}

// Celular novo pedindo para entrar (MAC em `saida`); "" se nenhum. O servidor
// mostra um pedido por vez e o tira do status quando le a resposta.
static void conectar_pedido(char *saida, size_t n)
{
    valor_kv(conectar_servidor, "pedido", saida, n);
    if (strcmp(saida, conectar_respondido) == 0)
        *saida = '\0';
}

// A (permitir) ou B (recusar) ao pedido: o servidor le o arquivo em ate 200 ms.
static void conectar_responder(const char *acao, const char *mac)
{
    char tmp[64];
    snprintf(tmp, sizeof(tmp), "%s.tmp", CONECTAR_RESPOSTA);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    fprintf(f, "%s %s\n", acao, mac);
    fclose(f);
    rename(tmp, CONECTAR_RESPOSTA);
    snprintf(conectar_respondido, sizeof(conectar_respondido), "%s", mac);
}

// Qual QR a tela mostra: o da rede (1) ate o celular entrar nela (na_rede,
// do script) ou abrir a pagina (celulares, do servidor); depois o da pagina
// (2). Y troca na mao: celular que ja estava na rede, um segundo celular.
static int conectar_codigo(void)
{
    if (conectar_codigo_y)
        return conectar_codigo_y;
    char na_rede[4], celulares[8];
    valor_kv(conectar_rede, "na_rede", na_rede, sizeof(na_rede));
    valor_kv(conectar_servidor, "celulares", celulares, sizeof(celulares));
    return atoi(na_rede) > 0 || atoi(celulares) > 0 ? 2 : 1;
}

// Codigo QR escuro sobre claro em qualquer tema (leitores de QR esperam
// assim), num quadrado de ate `lado_max` px com `cx` no centro e topo em `y`.
void desenhar_qr(const char *conteudo, int cx, int y, int lado_max)
{
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
    if (!qrcodegen_encodeText(conteudo, tmp, qr, qrcodegen_Ecc_LOW, 1, 10, qrcodegen_Mask_AUTO, true))
        return;
    int n = qrcodegen_getSize(qr), margem = QR_MARGEM;
    int escala = lado_max / (n + 2 * margem);
    int lado = (n + 2 * margem) * escala, x0 = cx - lado / 2;
    retangulo_cortado(x0, y, lado, lado, BRANCO);
    Uint32 escuro = mapear(screen, ZINC_950);
    for (int my = 0; my < n; my++)
        for (int mx = 0; mx < n; mx++)
            if (qrcodegen_getModule(qr, mx, my)) {
                SDL_Rect r = {x0 + (mx + margem) * escala, y + (my + margem) * escala, escala, escala};
                SDL_FillRect(screen, &r, escuro);
            }
}

// Texto numa linha so, cortado com "…" se passar de `w`.
void texto_cortado(TTF_Font *f, const char *s, Uint32 cor, int x, int y, int w, bool centralizado)
{
    char linha[MAX_NOME * 2];
    snprintf(linha, sizeof(linha), "%s", s);
    size_t n = strlen(linha);
    if (largura_texto(f, linha) > w) {
        while (n > 0 && largura_texto(f, linha) + largura_texto(f, "…") > w) {
            linha[--n] = '\0';
            while (n > 0 && ((unsigned char)linha[n - 1] & 0xC0) == 0x80) // nao corta no meio de um caractere
                linha[--n] = '\0';
            if (n > 0 && (unsigned char)linha[n - 1] >= 0xC0)
                linha[--n] = '\0';
        }
        strncat(linha, "…", sizeof(linha) - n - 1);
    }
    texto(f, linha, cor, x, y, centralizado);
}

// Texto com reticencias andando (a tela nao parece travada); a posicao vem
// do texto completo, para ele nao pular a cada ponto.
void texto_andando(const char *s, Uint32 cor, int cy)
{
    char msg[160], cheio[160];
    snprintf(cheio, sizeof(cheio), "%s...", s);
    snprintf(msg, sizeof(msg), "%s%.*s", s, (int)(SDL_GetTicks() / 400 % 4), "...");
    int w = largura_texto(fonte_body, cheio);
    if (w > 640 - 2 * MARGEM)
        w = 640 - 2 * MARGEM;
    texto_cortado(fonte_body, msg, cor, 320 - w / 2, cy, 640 - 2 * MARGEM, false);
}

// Enquanto o console cria a propria rede e sobe o servidor.
static void desenhar_espera_rede(void)
{
    desenhar_icone(IC_WIFI, 320, 170, COR_TEXTO_SECUNDARIO);
    texto_andando("Criando a rede do console", COR_TEXTO, 230);
    desenhar_acoes("B", "Cancelar", 0, NULL, NULL);
}

// "2 jogos recebidos · 1 capa": o que o celular mudou na sessao, sem zeros.
// Se nao cabe numa linha, vai a forma curta ("2 jogos · 1 capa · 1 apagado").
static void resumo_sessao(char *saida, size_t n)
{
    static const struct {
        const char *chave, *um, *varios, *um_curto, *varios_curto;
    } ITENS[] = {
        {"jogos", "jogo recebido", "jogos recebidos", "jogo", "jogos"},
        {"capas", "capa", "capas", "capa", "capas"},
        {"saves", "save", "saves", "save", "saves"},
        {"apagados", "jogo apagado", "jogos apagados", "apagado", "apagados"},
    };
    for (int curto = 0; curto < 2; curto++) {
        size_t k = 0;
        saida[0] = '\0';
        for (size_t i = 0; i < sizeof(ITENS) / sizeof(ITENS[0]) && k < n; i++) {
            char v[16];
            valor_kv(conectar_servidor, ITENS[i].chave, v, sizeof(v));
            int q = atoi(v);
            const char *rotulo = curto ? (q == 1 ? ITENS[i].um_curto : ITENS[i].varios_curto)
                                       : (q == 1 ? ITENS[i].um : ITENS[i].varios);
            if (q > 0)
                k += snprintf(saida + k, n - k, "%s%d %s", k ? " · " : "", q, rotulo);
        }
        if (largura_texto(fonte_body, saida) <= 640 - 2 * MARGEM)
            return;
    }
}

static void desenhar_conectar(void)
{
    char etapa[16], rede[64], senha[64], url[96], erro[128], pin[8], celulares[8], evento[256];
    valor_kv(conectar_rede, "etapa", etapa, sizeof(etapa));
    valor_kv(conectar_rede, "rede", rede, sizeof(rede));
    valor_kv(conectar_rede, "senha", senha, sizeof(senha));
    valor_kv(conectar_rede, "url", url, sizeof(url));
    valor_kv(conectar_rede, "erro", erro, sizeof(erro));
    valor_kv(conectar_servidor, "pin", pin, sizeof(pin));
    valor_kv(conectar_servidor, "celulares", celulares, sizeof(celulares));
    valor_kv(conectar_servidor, "evento", evento, sizeof(evento));

    desenhar_fundo();
    desenhar_topo("Conectar celular", NULL);

    if (strcmp(etapa, "erro") == 0) {
        desenhar_icone(IC_WIFI, 320, 170, COR_PERIGO);
        texto(fonte_body, erro, COR_TEXTO, 320, 230, true);
        texto(fonte_body, "Feche e tente de novo.", COR_TEXTO_SECUNDARIO, 320, 270, true);
        desenhar_acoes("B", "Voltar", 0, NULL, NULL);
        return;
    }
    if (strcmp(etapa, "pronto") != 0 || !pin[0]) {
        desenhar_espera_rede();
        return;
    }

    // Um codigo por vez, grande e no centro: dois lado a lado confundiam a
    // camera (lia o errado ou os dois). Primeiro a rede, depois a pagina.
    char qr[160], titulo[96], linha[96];
    int codigo = conectar_codigo();
    int col_w = 640 - 2 * MARGEM;
    if (codigo == 1) {
        snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", rede, senha);
        snprintf(titulo, sizeof(titulo), "1 de 2 · Entre na rede do console");
        snprintf(linha, sizeof(linha), "Senha %s", senha);
    }
    else {
        snprintf(qr, sizeof(qr), "%s/?pin=%s", url, pin);
        snprintf(titulo, sizeof(titulo), "2 de 2 · Abra a página");
        snprintf(linha, sizeof(linha), "PIN %s", pin);
    }
    texto_cortado(fonte_body, titulo, COR_TEXTO, 320, CONECTAR_TITULO_CY, col_w, true);
    desenhar_qr(qr, 320, CONECTAR_QR_Y, CONECTAR_QR_LADO);
    texto_cortado(fonte_body, codigo == 1 ? rede : (strncmp(url, "http://", 7) == 0 ? url + 7 : url), COR_TEXTO, 320,
                  CONECTAR_LINHA1_CY, col_w, true);
    texto_cortado(fonte_body, linha, COR_TEXTO_SECUNDARIO, 320, CONECTAR_LINHA2_CY, col_w, true);

    // Retorno do que o celular fez (ultimo evento e, embaixo, o acumulado da
    // sessao); antes da primeira conexao, a dica
    char resumo[160];
    resumo_sessao(resumo, sizeof(resumo));
    if (atoi(celulares) > 0 && evento[0]) {
        int cy = resumo[0] ? CONECTAR_EVENTO_ALTO : CONECTAR_EVENTO_CY;
        int w = largura_texto(fonte_body, evento);
        if (w > 640 - 2 * MARGEM - 24 - ESPACO_2)
            w = 640 - 2 * MARGEM - 24 - ESPACO_2;
        int x = 320 - (w + 24 + ESPACO_2) / 2;
        desenhar_icone(IC_CONECTADO, x + 12, cy, COR_SUCESSO);
        texto_cortado(fonte_body, evento, COR_TEXTO, x + 24 + ESPACO_2, cy, w, false);
        if (resumo[0])
            texto_cortado(fonte_body, resumo, COR_TEXTO_SECUNDARIO, 320, CONECTAR_RESUMO_CY, 640 - 2 * MARGEM, true);
    }
    else
        texto(fonte_body, "Aponte a câmera do celular para o código.", COR_TEXTO_SECUNDARIO, 320, CONECTAR_EVENTO_CY,
              true);
    desenhar_acoes("B", "Fechar", 0, "Y", codigo == 1 ? "Código 2" : "Código 1");
}

// Celular novo na rede do console: entra so com A aqui (presenca fisica).
// Permitido, fica guardado no cartao e nas proximas vezes entra direto.
static void desenhar_pedido(void)
{
    char nome[64];
    valor_kv(conectar_servidor, "pedido_nome", nome, sizeof(nome));
    desenhar_fundo();
    desenhar_topo("Conectar celular", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = 120, h = 220;
    pilula(x, y, w, h, 0);
    desenhar_icone(IC_CELULAR, 320, y + 40, COR_TEXTO_SECUNDARIO);
    texto(fonte_body, "Um celular quer entrar", COR_TEXTO, 320, y + 88, true);
    texto_cortado(fonte_body, nome[0] ? nome : "Celular sem nome", COR_TEXTO_SECUNDARIO, 320, y + 120,
                  w - 2 * PILULA_PADDING, true);
    texto(fonte_body, "Ele poderá enviar e apagar", COR_TEXTO_SECUNDARIO, 320, y + h - 54, true);
    texto(fonte_body, "jogos e saves.", COR_TEXTO_SECUNDARIO, 320, y + h - 28, true);
    desenhar_acoes("A", "Permitir", COR_ACAO, "B", "Recusar");
}

// Nome do arquivo que o celular esta enviando agora; "" se nenhum.
static void conectar_enviando(char *saida, size_t n) { valor_kv(conectar_servidor, "enviando", saida, n); }

// Fechar no meio de um envio derruba o servidor e o arquivo se perde: B
// pede confirmacao, sozinha na tela como a de apagar.
static void desenhar_confirmar_fechar(const char *arquivo)
{
    desenhar_fundo();
    desenhar_topo("Conectar celular", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = 140, h = 200;
    pilula(x, y, w, h, 0);
    texto(fonte_body, "Um envio está em andamento:", COR_TEXTO, 320, y + 36, true);
    texto_cortado(fonte_body, arquivo, COR_TEXTO_SECUNDARIO, 320, y + 70, w - 2 * PILULA_PADDING, true);
    texto(fonte_body, "Fechar mesmo?", COR_TEXTO, 320, y + 116, true);
    texto(fonte_body, "O arquivo não será recebido.", COR_PERIGO, 320, y + h - 22, true);
    desenhar_acoes("A", "Fechar", COR_PERIGO, "B", "Continuar");
}

// Le de novo a pasta de ROMs depois do celular mexer nela, mantendo o foco
// de cada sistema no mesmo jogo quando ele ainda existe.
static void recarregar_biblioteca(const char *roms, const char *arq_capas)
{
    static char foco[NUM_SISTEMAS][MAX_CAMINHO];
    for (int s = 0; s < NUM_SISTEMAS; s++)
        snprintf(foco[s], MAX_CAMINHO, "%s", tam_pilha[s] ? jogos[pilha[s][foco_pilha[s]]].caminho : "");
    num_jogos = escanear_biblioteca(roms, jogos, MAX_JOGOS); // nomes e ocultos que o celular mudou
    carregar_capas(arq_capas, jogos, num_jogos);
    for (int s = 0; s < NUM_SISTEMAS; s++)
        tam_pilha[s] = foco_pilha[s] = 0;
    montar_pilhas();
    for (int s = 0; s < NUM_SISTEMAS; s++)
        for (int k = 0; k < tam_pilha[s]; k++)
            if (strcmp(jogos[pilha[s][k]].caminho, foco[s]) == 0)
                foco_pilha[s] = k;
    esvaziar_cache();
}

// ------------------------------------------------------ fundo do jogo
//
// No jogo, o RetroArch mostra a imagem em escala inteira (pixel perfect) e
// sobram bordas. Em vez de preto, o launcher gera ao inserir o cartucho o
// mesmo fundo do launcher (fundo_grade: cor do tema + grade de pontos),
// com um buraco transparente exatamente onde o jogo aparece. O RetroArch
// o desenha como overlay (runtime.sh, force_retroarch_cfg). Feito uma vez
// por jogo: custo zero durante o jogo.

// Area do jogo na tela com escala inteira, centralizada pelo RetroArch:
// GB/GBC 160x144 em 3x, GBA 240x160 em 2x (3x passaria de 640).
static const SDL_Rect AREA_JOGO[NUM_SISTEMAS] = {
    {80, 24, 480, 432},
    {80, 24, 480, 432},
    {80, 80, 480, 320},
};

// Resolucao nativa do core, para a tela cheia: a imagem cresce ate encostar
// num dos lados da tela, mantendo a proporcao (GB 533x480, GBA 640x427).
static const SDL_Rect NATIVO_JOGO[NUM_SISTEMAS] = {
    {0, 0, 160, 144},
    {0, 0, 160, 144},
    {0, 0, 240, 160},
};

static SDL_Rect area_do_jogo(int sistema)
{
    if (!imagem_cheia)
        return AREA_JOGO[sistema];
    SDL_Rect n = NATIVO_JOGO[sistema], a;
    bool pela_largura = 640 * n.h < 480 * n.w; // 640/w < 480/h
    a.w = pela_largura ? 640 : (480 * n.w + n.h / 2) / n.h;
    a.h = pela_largura ? (640 * n.h + n.w / 2) / n.w : 480;
    a.x = (640 - a.w) / 2;
    a.y = (480 - a.h) / 2;
    return a;
}

static Uint32 crc_png(Uint32 crc, const Uint8 *p, size_t n)
{
    static Uint32 tabela[256];
    if (!tabela[1])
        for (Uint32 i = 0; i < 256; i++) {
            Uint32 c = i;
            for (int k = 0; k < 8; k++)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            tabela[i] = c;
        }
    crc = ~crc;
    while (n--)
        crc = tabela[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

static void png_be32(Uint8 *p, Uint32 v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

static void png_bloco(FILE *f, const char *tipo, const Uint8 *dados, Uint32 n)
{
    Uint8 cab[8];
    png_be32(cab, n);
    memcpy(cab + 4, tipo, 4);
    fwrite(cab, 1, 8, f);
    if (n)
        fwrite(dados, 1, n, f);
    Uint8 fim[4];
    png_be32(fim, crc_png(crc_png(0, (const Uint8 *)tipo, 4), dados, n));
    fwrite(fim, 1, 4, f);
}

// PNG RGBA sem compressao (blocos "stored" do deflate): o SDL 1.2 so grava
// BMP, e o overlay precisa de transparencia. 1,2 MB em /tmp (memoria), lido
// uma vez pelo RetroArch.
bool salvar_png(const char *arquivo, const Uint8 *rgba, int w, int h)
{
    size_t linha = (size_t)w * 4 + 1, cru = linha * h;
    size_t blocos = (cru + 65534) / 65535;
    size_t n = 2 + cru + blocos * 5 + 4;
    Uint8 *z = malloc(n);
    if (!z)
        return false;
    size_t k = 0;
    z[k++] = 0x78; // zlib, janela de 32 KiB, sem dicionario
    z[k++] = 0x01;
    Uint32 a = 1, b = 0; // adler32 dos dados crus
    size_t restante = cru, pos = 0;
    while (restante > 0) {
        Uint16 len = restante > 65535 ? 65535 : (Uint16)restante;
        z[k++] = restante == len; // ultimo bloco
        z[k++] = len & 0xFF;
        z[k++] = len >> 8;
        z[k++] = ~len & 0xFF;
        z[k++] = (Uint16)~len >> 8;
        for (Uint16 i = 0; i < len; i++, pos++) {
            size_t y = pos / linha, x = pos % linha;
            Uint8 v = x == 0 ? 0 : rgba[y * w * 4 + x - 1]; // filtro 0 em cada linha
            z[k++] = v;
            a = (a + v) % 65521;
            b = (b + a) % 65521;
        }
        restante -= len;
    }
    png_be32(z + k, b << 16 | a);
    k += 4;

    FILE *f = fopen(arquivo, "wb");
    if (!f) {
        free(z);
        return false;
    }
    static const Uint8 assinatura[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    fwrite(assinatura, 1, 8, f);
    Uint8 ihdr[13] = {0};
    png_be32(ihdr, w);
    png_be32(ihdr + 4, h);
    ihdr[8] = 8; // bits por canal
    ihdr[9] = 6; // RGBA
    png_bloco(f, "IHDR", ihdr, 13);
    png_bloco(f, "IDAT", z, k);
    png_bloco(f, "IEND", NULL, 0);
    bool ok = fclose(f) == 0;
    free(z);
    return ok;
}

// Fases da abertura (CLOCK_MONOTONIC, ms): vao no evento launcher_fases do primeiro
// quadro, para medir o que o launcher faz antes de aparecer
static long long fase_t[10];
static int fase_c;

static void fase(const char *nome)
{
    if (fase_c >= 10)
        return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    fase_t[fase_c] = (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
    fase_c++;
    (void)nome; // o nome so documenta a chamada: a ordem fixa esta em registrar_fases
}

static void registrar_fases(void)
{
    if (fase_c < 7)
        return;
    registro_evento(REG_LAUNCHER, "launcher_fases",
                    "video=%lld fontes=%lld biblioteca=%lld moldes=%lld capas_estado=%lld primeiro_quadro=%lld",
                    fase_t[1] - fase_t[0], fase_t[2] - fase_t[1], fase_t[3] - fase_t[2], fase_t[4] - fase_t[3],
                    fase_t[5] - fase_t[4], fase_t[6] - fase_t[5]);
}

// Le a ROM para o cache do Linux enquanto o cartucho entra (~2,4 s de animacao):
// o core, ao abrir, nao espera o cartao SD (a primeira leitura de uma ROM de
// 32 MB levava ~2 s no gpSP). Processo neto, de baixa prioridade, que ninguem
// precisa esperar nem recolher.
static void aquecer_rom(const char *caminho)
{
    pid_t filho = fork();
    if (filho < 0)
        return;
    if (filho > 0) {
        waitpid(filho, NULL, 0); // o filho sai logo; o neto segue sozinho
        return;
    }
    if (fork() != 0)
        _exit(0);
    if (nice(10) < 0) {
        // sem prioridade menor segue igual: so le o arquivo
    }
    FILE *f = fopen(caminho, "rb");
    if (f) {
        char bloco[65536];
        while (fread(bloco, 1, sizeof(bloco), f) == sizeof(bloco))
            ;
        fclose(f);
    }
    _exit(0);
}

// Gera <pasta>/insert_fundo.png e .cfg (overlay do RetroArch) para o jogo e,
// na tela cheia, o marcador insert_cheia que o runtime.sh le. Sem jogo, apaga
// tudo. Pasta: INSERT_FUNDO ou /tmp.
static void gerar_fundo_jogo(const jogo_t *j)
{
    const char *pasta = getenv("INSERT_FUNDO");
    char png[MAX_CAMINHO], cfg[MAX_CAMINHO], cheia[MAX_CAMINHO], raw[MAX_CAMINHO];
    snprintf(png, sizeof(png), "%s/insert_fundo.png", pasta ? pasta : "/tmp");
    snprintf(raw, sizeof(raw), "%s/insert_fundo.raw", pasta ? pasta : "/tmp");
    snprintf(cfg, sizeof(cfg), "%s/insert_fundo.cfg", pasta ? pasta : "/tmp");
    snprintf(cheia, sizeof(cheia), "%s/insert_cheia", pasta ? pasta : "/tmp");
    char sem_retomar[MAX_CAMINHO];
    snprintf(sem_retomar, sizeof(sem_retomar), "%s/insert_sem_retomar", pasta ? pasta : "/tmp");
    remove(png);
    remove(raw);
    remove(cfg);
    remove(cheia);
    remove(sem_retomar);
    if (!j)
        return;
    if (jogar_do_inicio) { // o runtime.sh e o insertMotor abrem sem carregar o ponto salvo
        FILE *m = fopen(sem_retomar, "w");
        if (m)
            fclose(m);
        jogar_do_inicio = false;
    }
    if (imagem_cheia) {
        FILE *m = fopen(cheia, "w");
        if (m)
            fclose(m);
    }

    // Copia fundo_grade (fundo do launcher) para RGBA, com um buraco
    // transparente onde o jogo aparece.
    Uint8 *rgba = malloc(640 * 480 * 4);
    if (!rgba)
        return;
    SDL_Rect area = area_do_jogo(j->sistema);
    SDL_LockSurface(fundo_grade);
    for (int y = 0; y < 480; y++) {
        Uint32 *linha = (Uint32 *)((Uint8 *)fundo_grade->pixels + y * fundo_grade->pitch);
        for (int x = 0; x < 640; x++) {
            Uint8 *px = rgba + (y * 640 + x) * 4;
            if (x >= area.x && x < area.x + area.w && y >= area.y && y < area.y + area.h) {
                px[0] = px[1] = px[2] = px[3] = 0; // buraco: o jogo aparece aqui
                continue;
            }
            SDL_GetRGB(linha[x], fundo_grade->format, &px[0], &px[1], &px[2]);
            px[3] = 255;
        }
    }
    SDL_UnlockSurface(fundo_grade);
    bool ok = salvar_png(png, rgba, 640, 480);
    free(rgba);
    // Fundo inteiro (sem buraco), tres bytes R, G, B por pixel: o insertMotor
    // pinta as bordas com ele, sem decodificar PNG
    FILE *fr = fopen(raw, "wb");
    if (fr) {
        SDL_LockSurface(fundo_grade);
        for (int y = 0; y < 480; y++) {
            const Uint32 *linha = (const Uint32 *)((Uint8 *)fundo_grade->pixels + y * fundo_grade->pitch);
            for (int x = 0; x < 640; x++) {
                Uint8 rgb[3];
                SDL_GetRGB(linha[x], fundo_grade->format, &rgb[0], &rgb[1], &rgb[2]);
                fwrite(rgb, 1, 3, fr);
            }
        }
        SDL_UnlockSurface(fundo_grade);
        fclose(fr);
    }
    FILE *f = ok ? fopen(cfg, "w") : NULL;
    if (f) {
        fprintf(f, "overlays = 1\noverlay0_overlay = \"insert_fundo.png\"\noverlay0_full_screen = true\n"
                   "overlay0_normalized = true\noverlay0_descs = 0\n");
        fclose(f);
    }
}

// -------------------------------------------------------------------- main

typedef enum { ANIM_NENHUMA,
               ANIM_CARROSSEL,
               ANIM_SISTEMA,
               ANIM_ALINHAR, // cartucho 3D: fecha a volta e para de frente antes de inserir
               ANIM_INSERIR,
               ANIM_EJETAR } anim_t;
static const char *const NOME_ANIM[] = {"nenhuma", "carrossel", "sistema", "alinhar", "inserir", "ejetar"}; // na ordem de anim_t

// Modo de verificacao sem aparelho: INSERT_ROTEIRO="RRtl" injeta botoes
// (L/R direcional, e/t L1/R1, [/] L2/R2, a A, b B, x X, y Y, u/d cima/baixo, s START, M/m MENU apertado/solto) um por vez, esperando cada
// animacao terminar; 'w' espera 500 ms (tela Conectar celular; "Mww" segura o MENU ate a tela de atalhos);
// INSERT_CAPTURA=arquivo.bmp salva a tela final e encerra.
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
    case 'y':
        return BTN_Y;
    case 'u':
        return BTN_UP;
    case 'd':
        return BTN_DOWN;
    case 's':
        return BTN_START;
    default:
        return SDLK_UNKNOWN;
    }
}

// ------------------------------------------------- menu rapido no jogo
//
// insertLauncher --fundo-jogo <arquivo-estado> <rom>
// Gera o fundo e o marcador de tela cheia de um jogo sem abrir o launcher (sem
// video): o runtime.sh chama quando o jogo abre fora da biblioteca, como o
// resumo ao ligar o aparelho, e o /tmp (onde o launcher os grava ao inserir o
// cartucho) esta vazio. Le o tema e a imagem do estado, como o launcher.
static int modo_fundo_jogo(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "uso: %s --fundo-jogo <arquivo-estado> <rom>\n", argv[0]);
        return 2;
    }
    jogo_t j;
    memset(&j, 0, sizeof(j));
    snprintf(j.caminho, sizeof(j.caminho), "%s", argv[3]);
    j.sistema = NUM_SISTEMAS;
    for (int s = 0; s < NUM_SISTEMAS; s++) {
        char pasta[64];
        snprintf(pasta, sizeof(pasta), "/Roms/%s/", SISTEMAS[s].pasta);
        if (strstr(argv[3], pasta))
            j.sistema = s;
    }
    if (j.sistema == NUM_SISTEMAS)
        return 1; // ROM fora das pastas conhecidas: sem fundo
    screen = superficie_32(640, 480);
    carregar_estado(argv[2]); // tema e imagem
    fazer_fundo_grade();
    gerar_fundo_jogo(&j);
    return 0;
}

// insertLauncher --menu-rapido <pasta-res> <fonte.otf> <arquivo-estado>
//                [--fb <dispositivo>] [--fundo <imagem>] [--jogo <rom>]
//
// Quem chama e o keymon (src/keymon/menu_rapido_jogo.h), com o RetroArch
// pausado e parado. Com --fb, nada de SDL_Init nem SDL_SetVideoMode: o
// painel vai direto para o framebuffer (fb.h), por cima da imagem do jogo
// que esta nele, e os botoes chegam pela entrada padrao, uma linha
// "<codigo> <valor>" por evento do /dev/input/event0 (o keymon segura o
// controle so para ele: nada vaza para o jogo parado). Sem --fb (PC), janela
// do SDL com --fundo no lugar do jogo; INSERT_ROTEIRO e INSERT_CAPTURA
// valem como na biblioteca. O jogo vem de --jogo ou de JOGO_ATUAL.

#define JOGO_ATUAL "/tmp/insert_jogo_atual" // gravado pelo runtime.sh ao abrir o jogo
#define MR_RELEITURA 1000                   // ms: bateria e Wi-Fi andam mesmo sem botao

// Um evento do keymon (codigo do kernel, valor 1 apertou, 2 repetindo, 0
// soltou). Devolve false quando o painel fechou.
static bool evento_hw(int codigo, int valor)
{
    SDLKey k = SDLK_UNKNOWN;
    hw_tipo_t tipo = entrada_hw(codigo, &k);
    switch (tipo) {
    case HW_POWER: // o keymon tambem encerra o painel no POWER
        if (valor == 1)
            menu_rapido_fechar();
        break;
    case HW_VOL_MAIS:
    case HW_VOL_MENOS:
        if (valor != 0) {
            som_marcar(SOM_MOVER, SOM_PRIO_TECLA);
            menu_rapido_volume(tipo == HW_VOL_MAIS ? 1 : -1);
        }
        break;
    case HW_BOTAO:
        if (k == BTN_MENU)
            menu_rapido_menu(valor != 0);
        else if (valor != 0) {
            som_da_tecla(k); // so toca se o painel abriu o som (modo_menu_rapido)
            menu_rapido_tecla(k);
        }
        break;
    default:
        break;
    }
    return menu_rapido_aberto();
}

// Le o que chegou na entrada padrao (sem esperar). Devolve false no fim da
// entrada (o keymon fechou o cano) ou quando o painel fechou.
static bool ler_entrada(char *pendente, size_t tam, size_t *n)
{
    ssize_t lidos = read(STDIN_FILENO, pendente + *n, tam - 1 - *n);
    if (lidos <= 0)
        return false;
    *n += (size_t)lidos;
    pendente[*n] = '\0';
    char *ini = pendente, *fim;
    bool segue = true;
    while (segue && (fim = strchr(ini, '\n'))) {
        *fim = '\0';
        int codigo, valor;
        if (sscanf(ini, "%d %d", &codigo, &valor) == 2)
            segue = evento_hw(codigo, valor);
        ini = fim + 1;
    }
    *n = strlen(ini);
    memmove(pendente, ini, *n + 1);
    if (*n >= tam - 1) // linha sem fim: descarta
        *n = 0;
    return segue;
}

// SDL_WaitEvent com prazo (o SDL 1.2 nao tem): false se nada chegou.
static bool esperar_evento(SDL_Event *ev, Uint32 ms)
{
    Uint32 limite = SDL_GetTicks() + ms;
    while (!SDL_PollEvent(ev)) {
        if (SDL_GetTicks() >= limite)
            return false;
        SDL_Delay(10);
    }
    return true;
}

static int modo_menu_rapido(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "uso: %s --menu-rapido <pasta-res> <fonte.otf> <arquivo-estado> [--fb <dispositivo>] "
                        "[--fundo <imagem>] [--jogo <rom>]\n",
                argv[0]);
        return 2;
    }
    const char *res = argv[2], *arq_fonte = argv[3], *arq_estado = argv[4];
    const char *dispositivo = NULL, *arq_fundo = NULL, *rom_arg = NULL;
    for (int i = 5; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--fb") == 0)
            dispositivo = argv[i + 1];
        else if (strcmp(argv[i], "--fundo") == 0)
            arq_fundo = argv[i + 1];
        else if (strcmp(argv[i], "--jogo") == 0)
            rom_arg = argv[i + 1];
    }

    if (dispositivo) {
        if (!fb_abrir(dispositivo)) {
            fprintf(stderr, "erro: framebuffer %s\n", dispositivo);
            return 1;
        }
        screen = superficie_32(640, 480);
    }
    else {
        SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
        sim_iniciar();
        SDL_ShowCursor(SDL_DISABLE);
        SDL_EnableKeyRepeat(300, 50);
        SDL_WM_SetCaption("insertOS", NULL);
        video = SDL_SetVideoMode(640 * sim_escala, 480 * sim_escala, 32, SDL_SWSURFACE);
        screen = SDL_CreateRGBSurface(SDL_SWSURFACE, 640, 480, 32, video->format->Rmask, video->format->Gmask,
                                      video->format->Bmask, 0);
    }
    TTF_Init();
    fonte_body = TTF_OpenFont(arq_fonte, TIPO_BODY);
    fonte_display = TTF_OpenFont(arq_fonte, TIPO_DISPLAY);
    if (!fonte_body || !fonte_display) {
        fprintf(stderr, "erro: fonte %s\n", arq_fonte);
        return 1;
    }
    carregar_icones(res);
    carregar_estado(arq_estado); // tema e imagem (sem jogos carregados, o resto nao conta)

    // Atras do painel: o jogo (o que esta no fb) ou, no PC, a imagem dada
    SDL_Surface *fundo = superficie_32(640, 480);
    SDL_FillRect(fundo, NULL, mapear(fundo, COR_FUNDO));
    if (dispositivo)
        fb_ler(fundo);
    else if (arq_fundo) {
        SDL_Surface *img = IMG_Load(arq_fundo);
        if (img) {
            SDL_Surface *esc = escalar_preencher(img, 640, 480);
            SDL_BlitSurface(esc, NULL, fundo, NULL);
            SDL_FreeSurface(esc);
            SDL_FreeSurface(img);
        }
    }

    char rom[MAX_CAMINHO] = "";
    if (rom_arg)
        snprintf(rom, sizeof(rom), "%s", rom_arg);
    else {
        ler_arquivo(JOGO_ATUAL, rom, sizeof(rom));
        rom[strcspn(rom, "\r\n")] = '\0';
    }
    menu_rapido_abrir(arq_estado, true, rom);
    if (!dispositivo)
        menu_rapido_menu(false); // no PC ninguem abriu com o MENU segurado
    // Em teste (keymon: config/.somMenuRapido): o jogo pausado nao fica calado e o painel toca os sons
    bool som_painel = dispositivo && getenv("INSERT_SOM_MR");
    if (som_painel)
        som_iniciar(res, sons_ligados);

    const char *roteiro = getenv("INSERT_ROTEIRO");
    const char *captura = getenv("INSERT_CAPTURA");
    char pendente[256];
    size_t n_pendente = 0;
    while (menu_rapido_aberto()) {
        SDL_BlitSurface(fundo, NULL, screen, NULL);
        menu_rapido_desenhar();
        if (dispositivo)
            fb_escrever(screen);
        else
            apresentar();

        if (dispositivo) {
            if (som_painel)
                som_resolver(); // o que a ultima tecla pediu, ja com o painel redesenhado
            struct pollfd p = {STDIN_FILENO, POLLIN, 0};
            if (poll(&p, 1, MR_RELEITURA) > 0 && !ler_entrada(pendente, sizeof(pendente), &n_pendente))
                break;
            continue;
        }
        // PC: roteiro (um botao por quadro), teclado ou controle
        if (roteiro && *roteiro) {
            char c = *roteiro++;
            if (c == 'w')
                SDL_Delay(500);
            else if (c == 'M' || c == 'm')
                menu_rapido_menu(c == 'M');
            else if (tecla_roteiro(c) != SDLK_UNKNOWN && menu_rapido_tecla(tecla_roteiro(c)) != MR_SEGUE)
                break;
            continue;
        }
        if (captura) {
            SDL_SaveBMP(video, captura);
            break;
        }
        SDL_Event ev;
        if (!esperar_evento(&ev, MR_RELEITURA))
            continue;
        do {
            if (ev.type == SDL_QUIT)
                menu_rapido_fechar();
            if (sim_traduzir(&ev) || (ev.type != SDL_KEYDOWN && ev.type != SDL_KEYUP))
                continue;
            if (ev.key.keysym.sym == BTN_MENU)
                menu_rapido_menu(ev.type == SDL_KEYDOWN);
            else if (ev.type == SDL_KEYDOWN)
                menu_rapido_tecla(ev.key.keysym.sym);
        } while (menu_rapido_aberto() && SDL_PollEvent(&ev));
    }
    if (som_painel) { // a tecla que fechou o painel (B, MENU + A): deixa o som sair antes de devolver o jogo
        som_resolver();
        usleep(260000);
    }
    menu_rapido_fechar();
    SDL_FreeSurface(fundo);
    if (dispositivo)
        fb_fechar(); // o keymon devolve a tela do jogo
    TTF_Quit();
    if (!dispositivo)
        SDL_Quit();
    return 0;
}

// insertLauncher --som <nome> <pasta-res> <arquivo-estado> [espera-max-ms]
//
// Toca um som e sai: o boot, o desligar e a suspensao (runtime.sh e keymon) acontecem sem o launcher
// aberto. Respeita Ajustes > Sons (a linha "sons" do estado). Espera o audioserver subir ate
// `espera-max-ms` (padrao 3000): sem ele, sai calado. O runtime.sh e o keymon abrem este modo com o
// libpadsp no LD_PRELOAD (o main tira a variavel do ambiente logo no inicio).
static int modo_som(int argc, char **argv)
{
    som_t som;
    if (argc < 5 || !som_nome(argv[2], &som))
        return 2;
    int max = argc > 5 ? atoi(argv[5]) : 3000;
    max = max < 200 ? 200 : max > 5000 ? 5000
                                       : max;
    carregar_estado(argv[4]);
    if (!sons_ligados)
        return 0;
    SDL_Init(SDL_INIT_TIMER);
    som_iniciar(argv[3], true);
    unsigned dur = som_duracao_ms(som);
    if (!dur)
        return 1;
    som_tentar_logo();
    for (Uint32 t0 = SDL_GetTicks(); !som_abriu() && SDL_GetTicks() - t0 < (Uint32)max; SDL_Delay(150))
        som_tocar(som); // enquanto o dispositivo nao abre, cada tentativa pede o som de novo
    if (som_abriu())
        SDL_Delay(dur + 150); // o som e o buffer do dispositivo acabam antes de o processo sair
    som_fechar();
    return 0;
}

int main(int argc, char **argv)
{
    // O runtime.sh abre o launcher com o libpadsp no LD_PRELOAD (sons: som.c). Ele ja esta
    // carregado; sem a variavel, os processos que o launcher inicia nao herdam a biblioteca.
    unsetenv("LD_PRELOAD");
    if (argc > 1 && strcmp(argv[1], "--som") == 0)
        return modo_som(argc, argv);
    if (argc > 1 && strcmp(argv[1], "--menu-rapido") == 0)
        return modo_menu_rapido(argc, argv);
    if (argc > 1 && strcmp(argv[1], "--fundo-jogo") == 0)
        return modo_fundo_jogo(argc, argv);
    // insertLauncher --historico <rom>: o runtime.sh guarda as versoes do
    // save antes e depois de cada jogo (biblioteca.h). Sem SDL.
    if (argc > 2 && strcmp(argv[1], "--historico") == 0) {
        historico_registrar(argv[2]);
        return 0;
    }
    if (argc < 4) {
        fprintf(stderr, "uso: %s <pasta-roms> <pasta-res> <fonte.otf> [arquivo-cmd] [arquivo-estado] [lista-recentes]\n",
                argv[0]);
        return 2;
    }
    const char *arq_cmd = argc > 4 ? argv[4] : NULL;
    const char *arq_estado = argc > 5 ? argv[5] : NULL;
    const char *arq_recentes = argc > 6 ? argv[6] : NULL;
    // escolhas de capa ficam ao lado do estado: "<estado>.capas"
    char arq_capas_buf[MAX_CAMINHO + 8];
    const char *arq_capas = NULL;
    if (arq_estado) {
        snprintf(arq_capas_buf, sizeof(arq_capas_buf), "%s.capas", arq_estado);
        arq_capas = arq_capas_buf;
    }
    long long t_inicio = registro_inicio(); // relogio do registro: SDL_GetTicks antes do SDL_Init reinicia depois
    fase("inicio");

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
    sim_iniciar();
    SDL_ShowCursor(SDL_DISABLE);
    SDL_EnableKeyRepeat(300, 50);
    TTF_Init();
    SDL_WM_SetCaption("insertOS", NULL);
    video = SDL_SetVideoMode(640 * sim_escala, 480 * sim_escala, 32, SDL_HWSURFACE);
    // Tela de desenho sempre em software, no formato da janela. Em hardware
    // (como era no aparelho), o SDL do Miyoo manda a copia das imagens com
    // alfa para o MI_GFX, que ignora o alfa por pixel: os icones viravam
    // quadrados e os cantos do cartucho, preto. So apresentar() fala com o
    // video.
    screen = SDL_CreateRGBSurface(SDL_SWSURFACE, 640, 480, 32, video->format->Rmask, video->format->Gmask,
                                  video->format->Bmask, 0);
    // No aparelho, o giro de 180 graus da tela acontece na copia entre duas
    // superficies de hardware (MI_GFX): a tela pronta, ja sem alfa, passa por
    // esta antes de ir para o video (ver apresentar).
    if (sim_escala == 1)
        tela_hw = SDL_CreateRGBSurface(SDL_HWSURFACE, 640, 480, 32, 0, 0, 0, 0);

    fase("video");
    fonte_body = TTF_OpenFont(argv[3], TIPO_BODY);
    fonte_display = TTF_OpenFont(argv[3], TIPO_DISPLAY);
    if (!fonte_body || !fonte_display) {
        fprintf(stderr, "erro: fonte %s\n", argv[3]);
        return 1;
    }
    for (int s = 0; s < NUM_SISTEMAS; s++)
        for (int i = 0; i < JANELA_CACHE; i++)
            cache[s][i].indice = -1;

    fase("fontes");
    definir_raiz_roms(argv[1]);
    num_jogos = escanear_biblioteca(argv[1], jogos, MAX_JOGOS);
    montar_pilhas();
    fase("biblioteca");
    carregar_moldes(argv[2]);
    carregar_icones(argv[2]);
    registrar_superficies();
    fase("moldes");

    time_t agora = time(NULL);
    SDL_AddTimer((60 - localtime(&agora)->tm_sec) * 1000, tique_do_relogio, NULL);

    carregar_capas(arq_capas, jogos, num_jogos);
    int sistema = carregar_estado(arq_estado);
    fase("capas_estado");
    aplicar_tema(tema); // o estado pode ter trazido o tema claro
    if (sistema < 0 || tam_pilha[sistema] == 0)
        sistema = proximo_sistema(NUM_SISTEMAS - 1, 1);
    bool vazio = visiveis() == 0; // sem jogos ou todos ocultos

    anim_t anim = ANIM_NENHUMA;
    Uint32 anim_t0 = 0, anim_dur = 0, letra_ate = 0;
    // Voltando de um jogo (o launcher grava o fundo do jogo ao inserir o
    // cartucho e ninguem o apaga ate aqui): o cartucho sobe de baixo, o inverso
    // de quando entrou. Faz as vezes do painel "Salvando", que cobria a espera
    // do launcher abrir.
    {
        const char *pasta = getenv("INSERT_FUNDO");
        char marca[MAX_CAMINHO];
        snprintf(marca, sizeof(marca), "%s/insert_fundo.raw", pasta ? pasta : "/tmp");
        if (access(marca, F_OK) == 0) {
            if (!vazio) {
                anim = ANIM_EJETAR;
                anim_t0 = SDL_GetTicks();
                anim_dur = MOVIMENTO_INSERT * 2;
            }
            gerar_fundo_jogo(NULL); // o proximo launcher so anima se houver um jogo novo
        }
    }
    giro_recomecar(); // o cartucho 3D do centro comeca a girar ao abrir
    // So o cartucho 3D do centro, girando na biblioteca, mantem o launcher
    // acordado (GIRO_QUADRO ms por quadro); parado, ele dorme como os outros.
    bool girando = false;
    // A letra do salto precisa de um quadro final sem ela antes do launcher
    // dormir; sem isso o ultimo quadro (com a letra) ficava na tela.
    bool letra_na_tela = false;
    double pos_de = foco_pilha[sistema], pos = pos_de;
    int sistema_de = sistema, dir_sistema = 0;
    char letra[8] = "";
    bool sair = false, inserido = false, primeiro_quadro = true;
    Uint32 t_inserir = 0; // A no cartucho: o registro mede ate o jogo abrir
    // MENU segurado: os botoes viram atalhos do sistema (brilho e screenshot
    // ficam com o keymon) e nao mexem no carrossel. MENU + A abre o menu
    // rapido; os ajustes do RetroArch (o MENU + A de antes) ficam dentro dele.
    bool menu_apertado = false;
    // X abre os Ajustes por cima da biblioteca; B ou X fecham.
    bool em_ajustes = false;
    int ajuste_sel = 0;
    // Controles e Sobre abrem por cima dos Ajustes (AJ_CONTROLES/AJ_SOBRE); B volta. -1: nenhuma.
    int ajuste_tela = -1;
    int controles_pagina = 0; // Ajustes > Controles: atalhos ou o mapa de um sistema
    // Conectar celular abre dos Ajustes ou da biblioteca vazia (A) e volta para la.
    bool em_conectar = false;
    // B com um envio em andamento: confirmacao antes de fechar (o arquivo se perderia)
    bool confirmando_fechar = false;
    bool fechar_conectar = false; // B (ou o tempo sem uso): fecha depois das teclas deste quadro
    // Y abre as Opcoes do jogo em foco; a capa vale na hora (como os Ajustes):
    // muda a previa e e gravada. Apagar e ocultar passam por uma confirmacao.
    bool em_opcoes = false, confirmando = false, confirmando_ocultar = false;
    bool posicionando = false;                            // Opcoes > Posicionar arte
    bool confirmando_inicio = false;                      // Opcoes > Jogar do inicio
    bool arm_apagando = false;                            // Ajustes > Armazenamento > A: confirmacao de apagar
    int pos_x0 = POSICAO_CENTRO, pos_y0 = POSICAO_CENTRO; // a posicao de antes, se B cancelar
    apagar_modo_t apagar_modo = APAGA_JOGO;
    opcao_t opcao_sel = OP_CAPA;
    SDL_Surface *previa = NULL;

    // medicao de desempenho
    Uint32 quadros = 0, soma_ms = 0, pior_ms = 0, t_relatorio = SDL_GetTicks();

    const char *roteiro = getenv("INSERT_ROTEIRO");
    const char *captura = getenv("INSERT_CAPTURA");

    Uint32 espera_ms = 0; // SDL_Delay dado ao fim do quadro anterior (registro de navegacao)
    while (!sair) {
        Uint32 t_topo = SDL_GetTicks();
        SDL_Event ev;
        bool ocioso = anim == ANIM_NENHUMA && !letra_na_tela && !primeiro_quadro && !sim_repetir() &&
                      !controles_jogo_contando() && !girando;
        if (ocioso && roteiro && *roteiro) {
            SDL_Event e = {0};
            char c = *roteiro++;
            if (c == 'w') {
                SDL_Delay(500);
                c = 0; // evento vazio: so redesenha
            }
            e.type = c == 'm' ? SDL_KEYUP : c ? SDL_KEYDOWN
                                              : SDL_USEREVENT;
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
                    atalhos_menu(menu_apertado); // segurado sozinho: tela de atalhos
                    if (menu_rapido_aberto()) {
                        menu_rapido_menu(menu_apertado); // MENU + A fecha o painel
                        atalhos_combo();                 // e, com ele aberto, a tela de atalhos nao abre
                    }
                    continue;
                }
                if (ev.type != SDL_KEYDOWN)
                    continue;
                SDLKey k = ev.key.keysym.sym;
                giro_botao_apertado(); // o cartucho 3D do centro volta a girar
                som_da_tecla(k);
                if (controles_jogo_aberto()) { // mapa dos controles antes do jogo
                    cj_resposta_t cj = controles_jogo_tecla(k);
                    if (cj == CJ_JOGAR)
                        inserido = sair = true;
                    else if (cj == CJ_VOLTAR) {
                        jogar_do_inicio = false; // desistiu: o proximo jogo retoma
                        registro_evento(REG_LAUNCHER, "insercao_cancelada", "sistema=%s nome=%s etapa=controles",
                                        SISTEMAS[sistema].chave, jogos[pilha[sistema][foco_pilha[sistema]]].nome);
                    }
                    continue;
                }
                if (menu_rapido_aberto()) { // por cima de qualquer tela da biblioteca
                    menu_rapido_tecla(k);
                    continue;
                }
                if (menu_apertado) {
                    atalhos_combo();
                    // Menu rapido: nao no Conectar celular (o Wi-Fi esta no hotspot)
                    if (k == BTN_A && anim == ANIM_NENHUMA && !em_conectar) {
                        menu_rapido_abrir(arq_estado, false, NULL);
                        som_marcar(SOM_ABRIR, SOM_PRIO_RESULTADO);
                    }
                    continue;
                }
                if (sgdb_aberto()) { // SteamGridDB por cima das Opcoes ou dos Ajustes
                    sgdb_tecla(k);
                    continue;
                }
                if (em_conectar) {
                    conectar_uso = SDL_GetTicks(); // alguem mexendo no console
                    // Celular novo esperando: A permite, B recusa (antes de tudo)
                    char pedido[24];
                    conectar_pedido(pedido, sizeof(pedido));
                    if (pedido[0]) {
                        if (k == BTN_A || k == BTN_B)
                            conectar_responder(k == BTN_A ? "permitir" : "recusar", pedido);
                        continue;
                    }
                    // B fecha; com um envio em andamento, so depois de confirmar (A)
                    char enviando[256];
                    conectar_enviando(enviando, sizeof(enviando));
                    bool fechar = false;
                    if (confirmando_fechar) {
                        if (k == BTN_A)
                            fechar = true;
                        else if (k == BTN_B)
                            confirmando_fechar = false;
                    }
                    else if (k == BTN_B) {
                        if (enviando[0])
                            confirmando_fechar = true;
                        else
                            fechar = true;
                    }
                    else if (k == BTN_Y)
                        conectar_codigo_y = conectar_codigo() == 1 ? 2 : 1;
                    if (fechar)
                        fechar_conectar = true;
                    continue;
                }
                if (em_ajustes && ajuste_tela == AJ_WIFI) {
                    if (!wifi_tecla(k))
                        ajuste_tela = -1;
                    continue;
                }
                if (em_ajustes && ajuste_tela == AJ_ARMAZENAMENTO) {
                    int idx = armazenamento_jogo();
                    if (arm_apagando) {
                        if (k == BTN_LEFT || k == BTN_RIGHT)
                            apagar_modo = (apagar_modo + (k == BTN_RIGHT ? 1 : NUM_APAGA - 1)) % NUM_APAGA;
                        else if (k == BTN_B)
                            arm_apagando = false;
                        else if (k == BTN_A) {
                            som_marcar(apagar_jogo(idx, apagar_modo, arq_recentes, arq_capas) ? SOM_APAGAR : SOM_ERRO,
                                       SOM_PRIO_RESULTADO);
                            arm_apagando = false;
                            armazenamento_recarregar();
                            // Jogo apagado: o proximo assume o lugar na biblioteca
                            vazio = visiveis() == 0;
                            if (!vazio && tam_pilha[sistema] == 0)
                                sistema = proximo_sistema(sistema, 1);
                            pos = foco_pilha[sistema];
                        }
                    }
                    else if (k == BTN_A && idx >= 0) {
                        arm_apagando = true;
                        apagar_modo = APAGA_JOGO;
                    }
                    else if (!armazenamento_tecla(k))
                        ajuste_tela = -1;
                    continue;
                }
                if (em_ajustes && ajuste_tela >= 0) {
                    if (k == BTN_B)
                        ajuste_tela = -1;
                    else if (ajuste_tela == AJ_CONTROLES) {
                        // Nas paginas de sistema as setas editam o mapa e L1/R1 trocam de pagina;
                        // nos atalhos (pagina 0) as setas tambem trocam
                        int antes = controles_pagina;
                        if (controles_pagina > 0 && remapear_tecla(k))
                            antes = -1; // o mapa tratou a tecla
                        else if (k == BTN_L1 || (controles_pagina == 0 && k == BTN_LEFT))
                            controles_pagina = (controles_pagina + CONTROLES_PAGINAS - 1) % CONTROLES_PAGINAS;
                        else if (k == BTN_R1 || (controles_pagina == 0 && k == BTN_RIGHT))
                            controles_pagina = (controles_pagina + 1) % CONTROLES_PAGINAS;
                        if (controles_pagina != antes && controles_pagina > 0 && antes >= 0)
                            remapear_abrir(controles_pagina - 1);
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
                    else if (k == BTN_UP || k == BTN_DOWN)
                        som_marcar(SOM_LIMITE, SOM_PRIO_RESULTADO);
                    else if ((k == BTN_LEFT || k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_IMAGEM) {
                        imagem_cheia = !imagem_cheia;
                        som_marcar(imagem_cheia ? SOM_LIGAR : SOM_DESLIGAR, SOM_PRIO_RESULTADO);
                        registro_evento(REG_LAUNCHER, "imagem_trocada", "cheia=%d", imagem_cheia);
                    }
                    else if ((k == BTN_LEFT || k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_SONS) {
                        if (sons_ligados)
                            som_tocar(SOM_DESLIGAR); // ainda ligado: o ultimo som antes de calar
                        sons_ligados = !sons_ligados;
                        som_ligar(sons_ligados);
                        registro_evento(REG_LAUNCHER, "sons_trocados", "ligados=%d", sons_ligados);
                        salvar_estado(arq_estado, sistema);
                        som_marcar(SOM_LIGAR, SOM_PRIO_RESULTADO); // ao ligar, o som mostra como fica (desligado, nao toca)
                    }
                    else if ((k == BTN_LEFT || k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_TEMA) {
                        aplicar_tema(tema == &TEMA_ESCURO ? &TEMA_CLARO : &TEMA_ESCURO);
                        som_marcar(tema == &TEMA_CLARO ? SOM_LIGAR : SOM_DESLIGAR, SOM_PRIO_RESULTADO);
                        registro_evento(REG_LAUNCHER, "tema_trocado", "tema=%s", tema == &TEMA_CLARO ? "claro" : "escuro");
                        salvar_estado(arq_estado, sistema); // o bootScreen (desligar, abrir, salvar) le o tema daqui
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_WIFI) {
                        wifi_abrir();
                        ajuste_tela = AJ_WIFI;
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_CAPAS)
                        sgdb_abrir_lote();
                    else if ((k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_CONECTAR) {
                        salvar_estado(arq_estado, sistema); // o celular le e muda tema e imagem
                        conectar_abrir(arq_estado, arq_recentes);
                        em_conectar = true;
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && ajuste_sel == AJ_ARMAZENAMENTO) {
                        armazenamento_abrir(argv[1]);
                        ajuste_tela = AJ_ARMAZENAMENTO;
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && (ajuste_sel == AJ_CONTROLES || ajuste_sel == AJ_SOBRE)) {
                        if (ajuste_sel == AJ_SOBRE)
                            sobre_ler(argv[1]);
                        controles_pagina = 0;
                        ajuste_tela = ajuste_sel;
                    }
                    continue;
                }
                if (nota_aberta()) { // nota do jogo, por cima das Opcoes
                    nota_tecla(k);
                    continue;
                }
                if (capturas_aberta()) { // capturas do jogo, por cima das Opcoes
                    capturas_tecla(k);
                    continue;
                }
                if (em_opcoes) {
                    int idx = pilha[sistema][foco_pilha[sistema]];
                    jogo_t *j = &jogos[idx];
                    bool fechar = false;
                    if (confirmando) {
                        if (k == BTN_LEFT || k == BTN_RIGHT)
                            apagar_modo = (apagar_modo + (k == BTN_RIGHT ? 1 : NUM_APAGA - 1)) % NUM_APAGA;
                        else if (k == BTN_B)
                            confirmando = false;
                        else if (k == BTN_A) {
                            fechar = apagar_jogo(idx, apagar_modo, arq_recentes, arq_capas);
                            confirmando = false;
                            som_marcar(fechar ? SOM_APAGAR : SOM_ERRO, SOM_PRIO_RESULTADO);
                        }
                    }
                    else if (confirmando_inicio) {
                        if (k == BTN_B)
                            confirmando_inicio = false;
                        else if (k == BTN_A) {
                            confirmando_inicio = false;
                            em_opcoes = false;
                            SDL_FreeSurface(previa);
                            previa = NULL;
                            pos = foco_pilha[sistema];
                            jogar_do_inicio = true;
                            anim = ANIM_INSERIR; // como o A na biblioteca
                            anim_t0 = SDL_GetTicks();
                            t_inserir = anim_t0;
                            aquecer_rom(jogos[pilha[sistema][foco_pilha[sistema]]].caminho);
                            anim_dur = MOVIMENTO_INSERT;
                        }
                    }
                    else if (confirmando_ocultar) {
                        if (k == BTN_B)
                            confirmando_ocultar = false;
                        else if (k == BTN_A) {
                            ocultar_jogo(idx);
                            confirmando_ocultar = false;
                            fechar = true;
                            som_marcar(SOM_APAGAR, SOM_PRIO_RESULTADO);
                        }
                    }
                    else if (posicionando) {
                        // A arte anda no sentido do botao: o recorte vai para o outro lado
                        int dx = k == BTN_LEFT ? -1 : k == BTN_RIGHT ? 1
                                                                     : 0,
                            dy = k == BTN_UP ? -1 : k == BTN_DOWN ? 1
                                                                  : 0;
                        if (k == BTN_B) {
                            j->capa_x = pos_x0;
                            j->capa_y = pos_y0;
                            posicionando = false;
                        }
                        else if (k == BTN_A) {
                            posicionando = false;
                            salvar_capas(arq_capas, jogos, num_jogos);
                            esvaziar_cache(); // o carrossel recompoe o cartucho com a arte no lugar
                            registro_evento(REG_LAUNCHER, "capa_posicionada", "sistema=%s nome=%s x=%d y=%d",
                                            SISTEMAS[j->sistema].chave, j->nome, j->capa_x, j->capa_y);
                        }
                        else if (k == BTN_X)
                            j->capa_x = j->capa_y = POSICAO_CENTRO;
                        else if ((dx && previa_move_x) || (dy && previa_move_y)) {
                            int x = j->capa_x - dx * 5, y = j->capa_y - dy * 5;
                            j->capa_x = x < 0 ? 0 : x > 100 ? 100
                                                            : x;
                            j->capa_y = y < 0 ? 0 : y > 100 ? 100
                                                            : y;
                        }
                        SDL_FreeSurface(previa);
                        previa = montar_previa(sistema, j);
                    }
                    else if (k == BTN_B || k == BTN_Y)
                        fechar = true;
                    else if (k == BTN_UP || k == BTN_DOWN) {
                        opcao_t nova = opcao_vizinha(opcao_sel, k == BTN_UP ? -1 : 1);
                        if (nova == opcao_sel)
                            som_marcar(SOM_LIMITE, SOM_PRIO_RESULTADO);
                        opcao_sel = nova;
                    }
                    else if ((k == BTN_LEFT || k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_CAPA) {
                        capa_t nova = proxima_capa(j, j->capa, k == BTN_LEFT ? -1 : 1);
                        if (nova != j->capa) {
                            j->capa = nova;
                            registro_evento(REG_LAUNCHER, "capa_trocada", "sistema=%s nome=%s capa=%s",
                                            SISTEMAS[j->sistema].chave, j->nome, CAPA_CHAVE[nova]);
                            salvar_capas(arq_capas, jogos, num_jogos);
                            esvaziar_cache(); // o carrossel recompoe o cartucho com a capa nova
                            SDL_FreeSurface(previa);
                            previa = montar_previa(sistema, j);
                        }
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_INICIO) {
                        confirmando_inicio = true;
                        som_marcar(SOM_AVISO, SOM_PRIO_RESULTADO);
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_SGDB)
                        sgdb_abrir_jogo(idx, arq_capas);
                    else if ((k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_POSICIONAR && pode_posicionar()) {
                        posicionando = true;
                        pos_x0 = j->capa_x;
                        pos_y0 = j->capa_y;
                        som_marcar(SOM_ABRIR, SOM_PRIO_RESULTADO);
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_POSICIONAR)
                        som_marcar(SOM_ERRO, SOM_PRIO_RESULTADO); // sem arte para posicionar
                    else if ((k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_CAPTURAS) {
                        capturas_abrir(); // sem capturas, nao abre
                        if (!capturas_aberta())
                            som_marcar(SOM_ERRO, SOM_PRIO_RESULTADO);
                    }
                    else if ((k == BTN_RIGHT || k == BTN_A) && opcao_sel == OP_NOTA)
                        nota_abrir();
                    else if (k == BTN_A && opcao_sel == OP_OCULTAR) {
                        confirmando_ocultar = true;
                        som_marcar(SOM_AVISO, SOM_PRIO_RESULTADO);
                    }
                    else if (k == BTN_A && opcao_sel == OP_APAGAR) {
                        confirmando = true;
                        apagar_modo = APAGA_JOGO;
                        som_marcar(SOM_AVISO, SOM_PRIO_RESULTADO);
                    }
                    if (fechar) {
                        em_opcoes = false;
                        SDL_FreeSurface(previa);
                        previa = NULL;
                        // Apagado ou oculto: o proximo jogo assume o lugar
                        vazio = visiveis() == 0;
                        if (!vazio && tam_pilha[sistema] == 0)
                            sistema = proximo_sistema(sistema, 1);
                        pos = foco_pilha[sistema];
                    }
                    continue;
                }
                if (k == BTN_Y && anim == ANIM_NENHUMA && !vazio) {
                    jogo_t *j = &jogos[pilha[sistema][foco_pilha[sistema]]];
                    opcao_sel = OP_CAPA;
                    info_carregar(j); // horas jogadas e nota
                    capturas_carregar(j);
                    previa = montar_previa(sistema, j);
                    em_opcoes = true;
                    continue;
                }
                if (k == BTN_X && anim == ANIM_NENHUMA) {
                    em_ajustes = true;
                    ajuste_sel = 0;
                    continue;
                }
                if (vazio) {
                    if (k == BTN_A) {
                        salvar_estado(arq_estado, sistema); // o celular le e muda tema e imagem
                        conectar_abrir(arq_estado, arq_recentes);
                        em_conectar = true;
                    }
                    continue;
                }
                if (anim == ANIM_INSERIR || anim == ANIM_ALINHAR) {
                    if (k == BTN_B) { // cancela
                        anim = ANIM_NENHUMA;
                        registro_evento(REG_LAUNCHER, "insercao_cancelada", "sistema=%s nome=%s etapa=animacao",
                                        SISTEMAS[sistema].chave, jogos[pilha[sistema][foco_pilha[sistema]]].nome);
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
                    giro_recomecar(); // o jogo novo chega de frente, como os vizinhos
                    anim_t0 = SDL_GetTicks();
                    anim_dur = repetindo ? MOVIMENTO_FAST / 2 : MOVIMENTO_FAST;
                }
                else if (k == BTN_LEFT || k == BTN_RIGHT)
                    som_marcar(SOM_LIMITE, SOM_PRIO_RESULTADO); // primeiro ou ultimo jogo da pilha
                else if (k == BTN_L1 || k == BTN_R1) {
                    int novo = proximo_sistema(sistema, k == BTN_L1 ? -1 : 1);
                    if (novo != sistema) {
                        registro_evento(REG_LAUNCHER, "sistema_trocado", "de=%s para=%s", SISTEMAS[sistema].chave,
                                        SISTEMAS[novo].chave);
                        sistema_de = sistema;
                        sistema = novo;
                        dir_sistema = k == BTN_L1 ? -1 : 1;
                        pos = foco_pilha[sistema];
                        anim = ANIM_SISTEMA;
                        giro_recomecar();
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
                    giro_recomecar();
                    snprintf(letra, sizeof(letra), "%c", toupper((unsigned char)jogos[pilha[sistema][alvo]].nome[0]));
                    letra_ate = SDL_GetTicks() + LETRA_DURACAO;
                    letra_na_tela = true;
                }
                else if (k == BTN_A) {
                    anim = ANIM_INSERIR;
                    anim_t0 = SDL_GetTicks();
                    t_inserir = anim_t0;
                    aquecer_rom(jogos[pilha[sistema][foco_pilha[sistema]]].caminho);
                    anim_dur = MOVIMENTO_INSERT;
                }
            } while (SDL_PollEvent(&ev));
        }

        // Conectar celular: 5 min sem uso fecha como o B. Com um envio em
        // andamento o uso se renova a cada leitura e a tela nao fecha. Le aqui
        // tambem: com outra tela por cima (atalhos), o desenho nao le.
        if (em_conectar)
            conectar_atualizar();
        if (em_conectar && !fechar_conectar && conectar_sem_uso()) {
            char celulares[8];
            valor_kv(conectar_servidor, "celulares", celulares, sizeof(celulares));
            registro_evento("conectar", "fechado_sem_uso", "parado_s=%u celulares=%d",
                            (unsigned)((SDL_GetTicks() - conectar_uso) / 1000), atoi(celulares));
            fechar_conectar = true;
        }
        if (em_conectar && fechar_conectar) {
            fechar_conectar = confirmando_fechar = false;
            // Desligar a rede leva um instante: a tela avisa antes
            desenhar_fundo();
            desenhar_topo("Conectar celular", NULL);
            texto(fonte_body, "Desligando o Wi-Fi...", COR_TEXTO_SECUNDARIO, 320, 230, true);
            apresentar();
            bool mudou = conectar_fechar();
            reler_aparencia(arq_estado);
            if (mudou) {
                recarregar_biblioteca(argv[1], arq_capas);
                vazio = visiveis() == 0;
                if (!vazio && tam_pilha[sistema] == 0)
                    sistema = proximo_sistema(sistema, 1);
                pos = foco_pilha[sistema];
            }
            em_conectar = false;
        }
        fechar_conectar = false;

        Uint32 t_quadro = SDL_GetTicks();
        girando = false; // so a biblioteca, abaixo, liga
        // A (ou Jogar do inicio) acabou de pedir a insercao com o cartucho 3D
        // girando: antes de descer, ele fecha a volta e para de frente.
        if (anim == ANIM_INSERIR && anim_t0 == t_inserir) {
            Uint32 dur = giro_alinhar();
            if (dur) {
                anim = ANIM_ALINHAR;
                anim_t0 = t_quadro;
                anim_dur = dur;
            }
        }
        texto_ms_acum = apresentar_ms_acum = 0;
        anim_t anim_do_quadro = anim; // o fim da animacao (abaixo) ainda conta este quadro
        double prog = anim_dur ? (double)(t_quadro - anim_t0) / anim_dur : 1;
        if (prog > 1)
            prog = 1;

        if (sgdb_aberto())
            sgdb_atualizar(); // pode fechar a tela (capa aplicada): as Opcoes desenham neste quadro
        // Saindo (jogo, RetroArch), nada mais e desenhado: o mapa dos controles
        // fica na tela ate o proximo programa desenhar a dele.
        if (controles_jogo_esgotou())
            inserido = sair = true;
        if (sair)
            continue;
        if (atalhos_abertos()) {
            tela_agora("atalhos");
            atalhos_desenhar(); // por cima de qualquer tela, enquanto o MENU estiver segurado
        }
        else if (controles_jogo_aberto()) {
            controles_jogo_desenhar();
        }
        else if (sgdb_aberto()) {
            tela_agora("buscar_capas");
            sgdb_desenhar();
        }
        else if (em_conectar) {
            tela_agora("conectar");
            conectar_atualizar();
            char enviando[256];
            conectar_enviando(enviando, sizeof(enviando));
            if (confirmando_fechar && !enviando[0])
                confirmando_fechar = false; // o envio terminou: nada mais a perder
            char pedido[24];
            conectar_pedido(pedido, sizeof(pedido));
            if (pedido[0])
                desenhar_pedido();
            else if (confirmando_fechar)
                desenhar_confirmar_fechar(enviando);
            else
                desenhar_conectar();
        }
        else if (em_ajustes && ajuste_tela == AJ_WIFI) {
            tela_agora("wifi");
            wifi_desenhar();
        }
        else if (em_ajustes && ajuste_tela == AJ_ARMAZENAMENTO && arm_apagando) {
            tela_agora("armazenamento_apagar");
            desenhar_confirmar(&jogos[armazenamento_jogo()], apagar_modo);
        }
        else if (em_ajustes && ajuste_tela == AJ_ARMAZENAMENTO) {
            tela_agora("armazenamento");
            armazenamento_desenhar();
        }
        else if (em_ajustes && ajuste_tela == AJ_CONTROLES) {
            tela_agora("controles");
            desenhar_controles(controles_pagina);
        }
        else if (em_ajustes && ajuste_tela == AJ_SOBRE) {
            tela_agora("sobre");
            desenhar_sobre();
        }
        else if (em_ajustes) {
            tela_agora("ajustes");
            desenhar_ajustes(ajuste_sel);
        }
        else if (em_opcoes && posicionando) {
            tela_agora("posicionar_arte");
            desenhar_posicionar(sistema, &jogos[pilha[sistema][foco_pilha[sistema]]], previa);
        }
        else if (em_opcoes && confirmando) {
            tela_agora("apagar");
            desenhar_confirmar(&jogos[pilha[sistema][foco_pilha[sistema]]], apagar_modo);
        }
        else if (em_opcoes && confirmando_inicio) {
            tela_agora("jogar_do_inicio");
            desenhar_confirmar_inicio(&jogos[pilha[sistema][foco_pilha[sistema]]]);
        }
        else if (em_opcoes && confirmando_ocultar) {
            desenhar_confirmar_ocultar(&jogos[pilha[sistema][foco_pilha[sistema]]]);
        }
        else if (nota_aberta()) {
            nota_desenhar();
        }
        else if (capturas_aberta()) {
            tela_agora("capturas");
            capturas_desenhar();
        }
        else if (em_opcoes) {
            tela_agora("opcoes");
            if (sgdb_trocou_capa()) { // capa do SteamGridDB aplicada: previa nova
                SDL_FreeSurface(previa);
                previa = montar_previa(sistema, &jogos[pilha[sistema][foco_pilha[sistema]]]);
            }
            desenhar_opcoes(sistema, opcao_sel, previa);
        }
        else if (vazio) {
            tela_agora("vazio");
            desenhar_vazio();
        }
        else {
            tela_agora("biblioteca");
            desenhar_fundo();
            // Deslizando (carrossel ou troca de sistema), o cartucho do centro e o
            // de frente do cache: desenha-lo ao vivo dobrava o custo do quadro no
            // aparelho (~15 para ~30 ms). O giro comeca quando o deslize termina.
            pose3d_t pose;
            bool deslizando = anim == ANIM_CARROSSEL || anim == ANIM_SISTEMA;
            const pose3d_t *giro = !deslizando && giro_pose(&pose) ? &pose : NULL;
            girando = giro && !getenv("INSERT_GIRO"); // angulo fixo (capturas) nao anima
            if (anim == ANIM_CARROSSEL)
                pos = pos_de + (foco_pilha[sistema] - pos_de) * ease_out(prog);
            else if (anim != ANIM_SISTEMA)
                pos = foco_pilha[sistema];

            if (anim == ANIM_SISTEMA) {
                int dx = (int)(640 * ease_in_out(prog)) * dir_sistema;
                desenhar_pilha(sistema_de, foco_pilha[sistema_de], -dx, 0, NULL);
                desenhar_pilha(sistema, pos, dir_sistema * 640 - dx, 0, giro);
                desenhar_nome(sistema_de, -dx);
                desenhar_nome(sistema, dir_sistema * 640 - dx);
            }
            else if (anim == ANIM_EJETAR) {
                // o cartucho volta de baixo da tela para o lugar dele
                int dy = (int)((480 - CARTUCHO_CY + 8 + 120) * (1 - ease_out(prog)));
                desenhar_pilha(sistema, pos, 0, dy, giro);
                if (prog > 0.7) // o nome volta quando o cartucho ja chegou quase la
                    desenhar_nome(sistema, 0);
            }
            else if (anim == ANIM_INSERIR) {
                // antecipacao: sobe 8 px no primeiro quinto, depois desce para fora da tela
                int dy = prog < 0.2 ? -(int)(8 * ease_out(prog / 0.2))
                                    : -8 + (int)((480 - CARTUCHO_CY + 8 + 120) * ease_in((prog - 0.2) / 0.8));
                desenhar_pilha(sistema, pos, 0, dy, giro);
            }
            else {
                desenhar_pilha(sistema, pos, 0, 0, giro);
                desenhar_nome(sistema, 0);
            }
            desenhar_topo(SISTEMAS[sistema].rotulo, ""); // L/R ao lado do sistema; o contador fica na base
            desenhar_acoes("X", "Ajustes", 0, "Y", "Opções");
            // Posicao no carrossel, no centro da base: o numero tem a largura do total (fonte
            // monoespacada), entao a pilula nao muda de tamanho ao andar
            char posicao[16];
            int total = tam_pilha[sistema];
            snprintf(posicao, sizeof(posicao), "%*d/%d", snprintf(NULL, 0, "%d", total), foco_pilha[sistema] + 1,
                     total);
            item_t contador[] = {{IT_TEXTO, posicao, 0, COR_TEXTO_SECUNDARIO}};
            chip(320, BASE_CY, ANCORA_CENTRO, 0, contador, 1);
            letra_na_tela = SDL_GetTicks() < letra_ate;
            if (letra_na_tela) {
                // pilula atras da letra: sobre o texto do label ela ficava ilegivel
                pilula(320 - LETRA_FUNDO / 2, CARTUCHO_CY - LETRA_FUNDO / 2, LETRA_FUNDO, LETRA_FUNDO, 0);
                texto(fonte_display, letra, COR_TEXTO, 320, CARTUCHO_CY, true);
            }
        }
        menu_rapido_desenhar(); // por cima da tela que estiver aberta (nada se fechado)
        if (primeiro_quadro)
            parar_boot_animado(); // o cartucho do boot gira ate aqui
        apresentar();

        if (primeiro_quadro) {
            fprintf(stderr, "[perf] primeiro quadro: %u ms desde o inicio, %d jogos\n", (unsigned)registro_fim(t_inicio),
                    num_jogos);
            primeiro_quadro = false;
            fase("primeiro_quadro");
            registrar_fases();
            registro_resultado(REG_LAUNCHER, "launcher_aberto", "ok", registro_fim(t_inicio),
                               "jogos=%d sistema=%s tema=%s", num_jogos, vazio ? "nenhum" : SISTEMAS[sistema].chave,
                               tema == &TEMA_CLARO ? "claro" : "escuro");
            // Depois do primeiro quadro: ler os WAVs nao atrasa a abertura
            som_iniciar(argv[2], sons_ligados);
            if (anim == ANIM_EJETAR) // voltando de um jogo: o cartucho sobe
                som_tocar(SOM_EJETAR);
        }

        if (anim == ANIM_ALINHAR && prog >= 1) { // de frente: agora desce
            giro_parado = true;
            anim = ANIM_INSERIR;
            anim_t0 = SDL_GetTicks();
            anim_dur = MOVIMENTO_INSERT;
        }
        else if (anim != ANIM_NENHUMA && prog >= 1) {
            // O jogo chegou ao centro: o giro parte de frente agora. Este quadro
            // foi desenhado deslizando (sem giro), entao `girando` esta falso e o
            // launcher dormiria ate o proximo botao, sem nunca mostrar o giro.
            if (anim == ANIM_CARROSSEL || anim == ANIM_SISTEMA) {
                giro_recomecar();
                girando = true; // o proximo quadro recalcula (so a biblioteca gira)
            }
            if (anim == ANIM_INSERIR) { // o cartucho entrou: o mapa dos controles antes do jogo
                som_tocar(SOM_INSERIR);
                controles_jogo_abrir(sistema, !captura);
                controles_jogo_desenhar(); // ja neste quadro: o launcher pode dormir em seguida
                apresentar();
            }
            anim = ANIM_NENHUMA;
        }

        Uint32 ms = SDL_GetTicks() - t_quadro;
        if (anim_do_quadro != ANIM_NENHUMA) {
            nav_fases_t fases = {.eventos = t_quadro - t_topo,
                                 .desenho = ms > apresentar_ms_acum ? ms - apresentar_ms_acum : 0,
                                 .apresentar = apresentar_ms_acum,
                                 .texto = texto_ms_acum,
                                 .espera = espera_ms};
            reg_nav_quadro(NOME_ANIM[anim_do_quadro], anim_t0, t_quadro, ms, &fases);
        }
        else
            reg_nav_fim();
        quadros++;
        soma_ms += ms;
        if (ms > pior_ms)
            pior_ms = ms;
        som_resolver(); // o som do quadro: o pedido de maior prioridade (tecla, tela, resultado)
        if (SDL_GetTicks() - t_relatorio >= 2000 && quadros > 1) {
            fprintf(stderr, "[perf] %u quadros, render medio %.1f ms, pior %u ms\n", quadros, (double)soma_ms / quadros,
                    pior_ms);
            quadros = soma_ms = pior_ms = 0;
            t_relatorio = SDL_GetTicks();
        }
        // ritmo de ~60 qps enquanto algo se move na tela (animacao, letra do salto
        // ou direcional do controle segurado no simulador)
        if ((anim != ANIM_NENHUMA || SDL_GetTicks() < letra_ate || sim_direcao != SDLK_UNKNOWN ||
             controles_jogo_contando()) &&
            ms < 16) {
            SDL_Delay(16 - ms);
            espera_ms = 16 - ms;
        }
        else if (girando && ms < GIRO_QUADRO) { // so o giro: meio ritmo basta
            SDL_Delay(GIRO_QUADRO - ms);
            espera_ms = GIRO_QUADRO - ms;
        }
        else
            espera_ms = 0;
    }

    // Desligado com a tela aberta (POWER segurado manda SIGTERM ao launcher)
    if (em_conectar) {
        conectar_fechar();
        reler_aparencia(arq_estado);
    }
    sgdb_fechar(); // curl em andamento
    menu_rapido_fechar();

    if (!inserido) // com jogo, o jogo_inserido conta o que aconteceu
        registro_resultado(REG_LAUNCHER, "launcher_fechado", NULL, registro_fim(t_inicio), "motivo=%s",
                           "saiu");

    // Salva mesmo sem jogos: o tema escolhido antes de copiar as ROMs persiste
    salvar_estado(arq_estado, sistema);
    if (inserido)
        atalhos_gerar_jogo(arq_estado); // o keymon mostra no jogo com o MENU segurado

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
        const char *arquivo = strrchr(j->caminho, '/');
        registro_resultado(REG_LAUNCHER, "jogo_inserido", "ok", SDL_GetTicks() - t_inserir,
                           "sistema=%s nome=%s arquivo=%s capa=%s escolha=%s na_biblioteca_ms=%u",
                           SISTEMAS[sistema].chave, j->nome, arquivo ? arquivo + 1 : j->caminho, capa_usada(j),
                           CAPA_CHAVE[j->capa], (unsigned)registro_fim(t_inicio));
        gerar_fundo_jogo(j);
        printf("%s", cmd);
    }

    TTF_Quit();
    SDL_Quit();
    return 0;
}
