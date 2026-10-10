#include "remapear.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "interface.h"
#include "keymap.h"

#define NUM_FIS 8 // botoes do Miyoo que se remapeiam: A B X Y L1 R1 L2 R2

// Nomes do formato .btn (os do libretro) e como aparecem na tela
static const char *const FIS_NOME[NUM_FIS] = {"a", "b", "x", "y", "l", "r", "l2", "r2"};
static const char *const FIS_TECLA[NUM_FIS] = {"(A)", "(B)", "(X)", "(Y)", "L1", "R1", "L2", "R2"};

// Botoes do console original que o jogo enxerga; o ultimo e sempre "Nenhum"
typedef struct {
    const char *nome; // no .btn; NULL: nenhum
    const char *rotulo;
} destino_t;

static const destino_t DEST_GB[] = {{"a", "A"}, {"b", "B"}, {NULL, "Nenhum"}};
static const destino_t DEST_GBA[] = {{"a", "A"}, {"b", "B"}, {"l", "L"}, {"r", "R"}, {NULL, "Nenhum"}};
static const destino_t DEST_PICO8[] = {{"a", "X"}, {"b", "O"}, {NULL, "Nenhum"}}; // o fake-08 le A como X e B como O

typedef struct {
    const destino_t *dest;
    int n_dest;
    const char *start; // o que o START faz (nao se remapeia)
    bool select;
    const char *motor;   // nome do core em config/motor_cores.conf
    int padrao[NUM_FIS]; // destino de cada botao (indice em dest): o que o insertOS entrega
} sistema_map_t;

#define N(a) ((int)(sizeof(a) / sizeof(a[0])))

// Padroes: docs/motor/controles.md. GB e GBC: Y=B, X=A, sem ombros. GBA: Y=B,
// X=A, L2=L, R2=R. PICO-8: cada botao e ele mesmo.
static const sistema_map_t SIS[NUM_SISTEMAS] = {
    [SIS_GB] = {DEST_GB, N(DEST_GB), "Start", true, "gambatte", {0, 1, 0, 1, 2, 2, 2, 2}},
    [SIS_GBC] = {DEST_GB, N(DEST_GB), "Start", true, "gambatte", {0, 1, 0, 1, 2, 2, 2, 2}},
    [SIS_GBA] = {DEST_GBA, N(DEST_GBA), "Start", true, "gpsp", {0, 1, 0, 1, 2, 3, 2, 3}},
    [SIS_PICO8] = {DEST_PICO8, N(DEST_PICO8), "Pausa", false, "fake08", {0, 1, 2, 2, 2, 2, 2, 2}},
};

static sistema_t sis_atual;
static int mapa[NUM_FIS]; // destino de cada botao do Miyoo, indice em SIS[].dest
static int sel;

// ----------------------------------------------------------------- arquivo

static void caminho_btn(sistema_t s, char *saida, size_t n)
{
    snprintf(saida, n, "%s/config/remaps/%s/%s.btn", pasta_saves(), SISTEMAS[s].core, SISTEMAS[s].core);
}

static int indice_destino(sistema_t s, const char *nome)
{
    const sistema_map_t *m = &SIS[s];
    for (int i = 0; i < m->n_dest; i++)
        if (m->dest[i].nome && strcmp(m->dest[i].nome, nome) == 0)
            return i;
    return m->n_dest - 1; // "none" ou um botao que o sistema nao tem
}

// O .btn do sistema; sem arquivo, o padrao. O que o arquivo nao cita fica como
// esta no insertMotor: cada botao e ele mesmo.
static void carregar(sistema_t s, int *saida)
{
    memcpy(saida, SIS[s].padrao, sizeof(int) * NUM_FIS);
    char arq[MAX_CAMINHO * 2];
    caminho_btn(s, arq, sizeof(arq));
    FILE *f = fopen(arq, "r");
    if (!f)
        return;
    for (int i = 0; i < NUM_FIS; i++)
        saida[i] = indice_destino(s, FIS_NOME[i]);
    char linha[256];
    while (fgets(linha, sizeof(linha), f)) {
        char fis[32], dest[32];
        if (linha[strspn(linha, " \t")] == '#' || sscanf(linha, " %31[a-z0-9] = %31s", fis, dest) != 2)
            continue;
        for (int i = 0; i < NUM_FIS; i++)
            if (strcmp(fis, FIS_NOME[i]) == 0)
                saida[i] = indice_destino(s, dest);
    }
    fclose(f);
}

static void criar_pastas_btn(const char *arquivo)
{
    char d[MAX_CAMINHO * 2];
    snprintf(d, sizeof(d), "%s", arquivo);
    for (char *p = d + 1; *p; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        mkdir(d, 0755);
        *p = '/';
    }
}

static void gravar(void)
{
    char arq[MAX_CAMINHO * 2], tmp[MAX_CAMINHO * 2 + 8];
    caminho_btn(sis_atual, arq, sizeof(arq));
    snprintf(tmp, sizeof(tmp), "%s.tmp", arq);
    criar_pastas_btn(arq);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    fprintf(f, "# Controles de %s no insertMotor, editados em Ajustes > Controles.\n", SISTEMAS[sis_atual].rotulo);
    fprintf(f, "# <botao do Miyoo> = <botao do console> | none. Vale so no motor.\n");
    for (int i = 0; i < NUM_FIS; i++) {
        const char *dest = SIS[sis_atual].dest[mapa[i]].nome;
        fprintf(f, "%s = %s\n", FIS_NOME[i], dest ? dest : "none");
    }
    if (fclose(f) == 0)
        rename(tmp, arq);
    else
        remove(tmp);
}

// ------------------------------------------------------------------- motor

bool remapear_motor_ativo(sistema_t s)
{
    const char *sys = getenv("INSERT_MOTOR_SYS");
    char arq[MAX_CAMINHO];
    snprintf(arq, sizeof(arq), "%s/config/motor_cores.conf", sys ? sys : "/mnt/SDCARD/.tmp_update");
    FILE *f = fopen(arq, "r");
    if (!f)
        return false;
    bool ativo = false;
    char linha[64];
    while (fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        if (strcmp(linha, SIS[s].motor) == 0)
            ativo = true;
    }
    fclose(f);
    return ativo;
}

// ------------------------------------------------------------------- telas

bool remapear_linhas(sistema_t s, atalho_t *saida, int max, int *n)
{
    static char titulo[24], teclas[NUM_FIS + 1][40], acao[NUM_FIS + 1][24];
    if (!remapear_motor_ativo(s))
        return false;
    int m[NUM_FIS];
    carregar(s, m);
    int k = 0;
    snprintf(titulo, sizeof(titulo), "Miyoo → %s", SISTEMAS[s].rotulo);
    saida[k++] = (atalho_t){NULL, titulo};
    saida[k++] = (atalho_t){"←↑↓→", "→ Direcional"};
    const sistema_map_t *sm = &SIS[s];
    for (int d = 0; d < sm->n_dest - 1 && k < max - 2; d++) {
        teclas[d][0] = '\0';
        for (int i = 0; i < NUM_FIS; i++)
            if (m[i] == d) {
                if (teclas[d][0])
                    strncat(teclas[d], " ", sizeof(teclas[d]) - strlen(teclas[d]) - 1);
                strncat(teclas[d], FIS_TECLA[i], sizeof(teclas[d]) - strlen(teclas[d]) - 1);
            }
        if (!teclas[d][0])
            continue; // nenhum botao do Miyoo chega nesse botao do console
        snprintf(acao[d], sizeof(acao[d]), "→ %s", sm->dest[d].rotulo);
        saida[k++] = (atalho_t){teclas[d], acao[d]};
    }
    snprintf(acao[NUM_FIS], sizeof(acao[NUM_FIS]), "→ %s", sm->start);
    saida[k++] = (atalho_t){"START", acao[NUM_FIS]};
    if (sm->select && k < max)
        saida[k++] = (atalho_t){"SELECT", "→ Select"};
    *n = k;
    return true;
}

void remapear_abrir(sistema_t s)
{
    sis_atual = s;
    sel = 0;
    carregar(s, mapa);
}

bool remapear_tecla(SDLKey k)
{
    const sistema_map_t *m = &SIS[sis_atual];
    if (k == BTN_UP && sel > 0)
        sel--;
    else if (k == BTN_DOWN && sel < NUM_FIS - 1)
        sel++;
    else if (k == BTN_LEFT || k == BTN_RIGHT) {
        mapa[sel] = (mapa[sel] + (k == BTN_RIGHT ? 1 : m->n_dest - 1)) % m->n_dest;
        gravar();
    }
    else if (k == BTN_X) {
        memcpy(mapa, m->padrao, sizeof(mapa));
        gravar();
    }
    else if (k != BTN_UP && k != BTN_DOWN)
        return false;
    return true;
}

#define REMAP_COL_W 290 // largura da lista, a esquerda; a direita ficam os botoes que nao mudam

void remapear_desenhar(sistema_t s)
{
    const sistema_map_t *m = &SIS[s];
    for (int i = 0; i < NUM_FIS; i++) {
        int y = CONTROLES_TOPO + i * CONTROLES_LINHA, cy = y + CONTROLES_LINHA / 2;
        if (i == sel)
            faixa_foco(CONTROLES_COL1_X - ESPACO_2, y, REMAP_COL_W, CONTROLES_LINHA);
        teclas_atalho(FIS_TECLA[i], CONTROLES_COL1_X + ESPACO_2, cy, true);
        char valor[32];
        snprintf(valor, sizeof(valor), "< %s >", m->dest[mapa[i]].rotulo);
        texto(fonte_body, valor, i == sel ? COR_TEXTO : COR_TEXTO_SECUNDARIO,
              CONTROLES_COL1_X - ESPACO_2 + REMAP_COL_W - PILULA_PADDING - largura_texto(fonte_body, valor), cy, false);
    }
    // O que nao muda, a direita
    char start[24];
    snprintf(start, sizeof(start), "→ %s", m->start);
    const atalho_t com_select[] = {{NULL, "Não mudam"}, {"←↑↓→", "→ Direcional"}, {"START", start}, {"SELECT", "→ Select"}, {"MENU", "Salva e volta"}};
    const atalho_t sem_select[] = {{NULL, "Não mudam"}, {"←↑↓→", "→ Direcional"}, {"START", start}, {"MENU", "Salva e volta"}};
    coluna_atalhos(m->select ? com_select : sem_select, m->select ? 5 : 4, CONTROLES_JOGO_COL2_X);
    if (!remapear_motor_ativo(s)) {
        texto(fonte_body, "Este sistema abre no RetroArch.", COR_TEXTO_SECUNDARIO, CONTROLES_COL1_X, 384, false);
        texto(fonte_body, "O mapa vale no insertMotor.", COR_TEXTO_SECUNDARIO, CONTROLES_COL1_X, 384 + 24, false);
    }
}
