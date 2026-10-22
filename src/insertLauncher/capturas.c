// Capturas de tela do jogo. Ver capturas.h.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL/SDL_image.h>

#include "capturas.h"
#include "interface.h"
#include "keymap.h"
#include "registro_launcher.h"
#include "som.h"

#define CAPTURAS_MAX 999 // NNN tem tres digitos; mais que isso o resto fica de fora
#define NOME_MAX 128

typedef struct {
    unsigned long numero;
    char nome[NOME_MAX];
} captura_t;

static captura_t *lista;
static int total, atual;
static char pasta[MAX_CAMINHO], base[MAX_CAMINHO], sistema_chave[32], jogo_nome[MAX_NOME];
static bool aberta, hud = true, confirmando, erro_apagar;
static SDL_Surface *imagem; // so a da vez: a captura tem 640x480 RGBA (1,2 MB)

static int por_numero(const void *a, const void *b)
{
    unsigned long x = ((const captura_t *)a)->numero, y = ((const captura_t *)b)->numero;
    return x < y ? -1 : x > y;
}

static void caminho_da(int i, char *saida, size_t n)
{
    snprintf(saida, n, "%s/%s", pasta, lista[i].nome);
}

void capturas_carregar(const jogo_t *j)
{
    free(lista);
    lista = NULL;
    total = 0;
    const char *env = getenv("INSERT_CAPTURAS");
    snprintf(pasta, sizeof(pasta), "%s", env ? env : "/mnt/SDCARD/Screenshots");
    snprintf(sistema_chave, sizeof(sistema_chave), "%s", SISTEMAS[j->sistema].chave);
    snprintf(jogo_nome, sizeof(jogo_nome), "%s", j->nome);
    const char *barra = strrchr(j->caminho, '/');
    sem_extensao(barra ? barra + 1 : j->caminho, base, sizeof(base) - 2);
    strcat(base, "_");
    size_t n = strlen(base);

    DIR *d = opendir(pasta);
    if (!d)
        return;
    lista = malloc(sizeof(*lista) * CAPTURAS_MAX);
    struct dirent *e;
    while (lista && total < CAPTURAS_MAX && (e = readdir(d))) {
        size_t t = strlen(e->d_name);
        // Nome exato: "<base>" + so digitos + ".png" ("X" nao pega "X_2_001.png")
        if (t < n + 5 || t >= NOME_MAX || strncmp(e->d_name, base, n) != 0 || strcmp(e->d_name + t - 4, ".png") != 0)
            continue;
        size_t digitos = t - n - 4;
        if (strspn(e->d_name + n, "0123456789") != digitos)
            continue;
        lista[total].numero = strtoul(e->d_name + n, NULL, 10);
        snprintf(lista[total].nome, NOME_MAX, "%s", e->d_name);
        total++;
    }
    closedir(d);
    qsort(lista, total, sizeof(*lista), por_numero);
}

int capturas_total(void) { return total; }

static void liberar_imagem(void)
{
    if (imagem)
        SDL_FreeSurface(imagem);
    imagem = NULL;
}

// Carrega a captura `atual`. Avisa antes ("Abrindo..."): no aparelho o PNG leva
// um instante e a tela nao pode parecer travada.
static void carregar_atual(void)
{
    liberar_imagem();
    erro_apagar = false;
    desenhar_fundo();
    desenhar_topo("Capturas", NULL);
    texto(fonte_body, "Abrindo...", COR_TEXTO_SECUNDARIO, 320, 230, true);
    apresentar();
    char caminho[MAX_CAMINHO * 2];
    caminho_da(atual, caminho, sizeof(caminho));
    SDL_Surface *bruta = IMG_Load(caminho);
    if (!bruta) {
        reg_imagem_falhou(caminho, IMG_GetError());
        return;
    }
    SDL_SetAlpha(bruta, 0, SDL_ALPHA_OPAQUE); // copia crua, sem misturar com o que havia
    if (bruta->w != 640 || bruta->h != 480) {
        imagem = escalar_preencher(bruta, 640, 480);
        SDL_FreeSurface(bruta);
    }
    else {
        imagem = SDL_ConvertSurface(bruta, screen->format, SDL_SWSURFACE);
        SDL_FreeSurface(bruta);
    }
}

bool capturas_abrir(void)
{
    if (total == 0)
        return false;
    atual = total - 1; // a mais recente
    hud = true;
    confirmando = false;
    aberta = true;
    registro_evento(REG_LAUNCHER, "capturas_aberto", "sistema=%s nome=%s total=%d", sistema_chave, jogo_nome, total);
    carregar_atual();
    return true;
}

bool capturas_aberta(void) { return aberta; }

void capturas_fechar(void)
{
    aberta = false;
    confirmando = false;
    liberar_imagem();
}

static void apagar_atual(void)
{
    char caminho[MAX_CAMINHO * 2];
    caminho_da(atual, caminho, sizeof(caminho));
    if (remove(caminho) != 0) {
        confirmando = false;
        erro_apagar = true;
        som_marcar(SOM_ERRO, SOM_PRIO_RESULTADO);
        liberar_imagem();
        return;
    }
    registro_evento(REG_LAUNCHER, "captura_apagada", "sistema=%s nome=%s arquivo=%s restantes=%d", sistema_chave,
                    jogo_nome, lista[atual].nome, total - 1);
    memmove(&lista[atual], &lista[atual + 1], (total - atual - 1) * sizeof(*lista));
    total--;
    confirmando = false;
    som_marcar(SOM_APAGAR, SOM_PRIO_RESULTADO);
    if (total == 0) {
        capturas_fechar(); // era a ultima: volta as Opcoes
        return;
    }
    if (atual >= total)
        atual = total - 1; // apagou a mais recente: vai para a vizinha de antes
    carregar_atual();
}

void capturas_tecla(SDLKey k)
{
    if (confirmando) {
        if (k == BTN_B)
            confirmando = false;
        else if (k == BTN_A)
            apagar_atual();
        return;
    }
    if (k == BTN_B)
        capturas_fechar();
    else if (k == BTN_A)
        hud = !hud;
    else if (k == BTN_X) {
        confirmando = true;
        som_marcar(SOM_AVISO, SOM_PRIO_RESULTADO);
    }
    else if ((k == BTN_LEFT || k == BTN_L1) && atual > 0) {
        atual--;
        carregar_atual();
    }
    else if ((k == BTN_RIGHT || k == BTN_R1) && atual < total - 1) {
        atual++;
        carregar_atual();
    }
}

static void desenhar_confirmar(void)
{
    desenhar_fundo();
    desenhar_topo("Apagar", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = 140, h = 200;
    pilula(x, y, w, h, 0);
    char linha[MAX_NOME], nome[1][MAX_NOME];
    snprintf(linha, sizeof(linha), "Apagar a captura %d de %d?", atual + 1, total);
    texto(fonte_body, linha, COR_TEXTO, 320, y + 36, true);
    quebrar(fonte_body, jogo_nome, w - 2 * PILULA_PADDING, nome, 1);
    texto(fonte_body, nome[0], COR_TEXTO_SECUNDARIO, 320, y + 70, true);
    texto(fonte_body, "O jogo e os saves ficam.", COR_TEXTO, 320, y + 116, true);
    texto(fonte_body, "Não dá para desfazer.", COR_PERIGO, 320, y + h - 22, true);
    desenhar_acoes("A", "Apagar", COR_PERIGO, "B", "Cancelar");
}

void capturas_desenhar(void)
{
    if (confirmando) {
        desenhar_confirmar();
        return;
    }
    char contagem[32];
    snprintf(contagem, sizeof(contagem), "%s %d de %d %s", atual > 0 ? "<" : " ", atual + 1, total,
             atual < total - 1 ? ">" : " ");
    item_t pos[] = {{IT_TEXTO, contagem, 0, 0}};
    if (!imagem) { // PNG que nao abriu: a tela segue navegavel, e da para apagar o arquivo
        desenhar_fundo();
        desenhar_topo("Capturas", NULL);
        texto(fonte_body, erro_apagar ? "Não deu para apagar." : "Não deu para abrir a imagem.", COR_PERIGO, 320, 230,
              true);
        chip(320, 280, ANCORA_CENTRO, 0, pos, 1);
        desenhar_acoes("X", "Apagar", 0, "B", "Voltar");
        return;
    }
    SDL_BlitSurface(imagem, NULL, screen, NULL);
    if (!hud)
        return; // imagem limpa; A mostra o HUD de novo
    chip(320, TOPO_CY, ANCORA_CENTRO, 0, pos, 1);
    desenhar_acoes("X", "Apagar", 0, "B", "Voltar");
    item_t dica[] = {{IT_BOTAO, "A", 0, 0}, {IT_TEXTO, "Esconder", 0, 0}};
    chip(320, BASE_CY, ANCORA_CENTRO, 0, dica, 2);
}
