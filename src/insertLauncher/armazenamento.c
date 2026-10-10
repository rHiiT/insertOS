// Ajustes > Armazenamento: lista os jogos (por sistema e nome) com o que cada
// um ocupa no cartao. Medir todos os jogos de uma vez varreria as pastas de
// saves uma vez por jogo; por isso cada linha e medida so quando aparece, e o
// resultado fica guardado enquanto a tela esta aberta.

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include "armazenamento.h"
#include "interface.h"
#include "keymap.h"

#define ARM_LINHAS 8 // linhas visiveis
#define ARM_LINHA 36 // altura de uma linha
#define ARM_TOPO 96  // primeira linha, abaixo do resumo do cartao
#define ARM_FOTOS_MAX 4096
#define ARM_NOME 96

typedef struct {
    unsigned long long rom, saves, fotos;
    int n_fotos;
    bool medido;
} medida_t;

static int ordem[MAX_JOGOS]; // indices de jogos[], por sistema e nome
static int total, sel, topo;
static medida_t medidas[MAX_JOGOS];
static char (*fotos)[ARM_NOME]; // nomes na pasta de capturas
static unsigned long long *fotos_tam;
static int n_fotos;
static char resumo[96];

static int comparar(const void *a, const void *b)
{
    const jogo_t *x = &jogos[*(const int *)a], *y = &jogos[*(const int *)b];
    if (x->sistema != y->sistema)
        return (int)x->sistema - (int)y->sistema;
    return strcasecmp(x->nome, y->nome);
}

// "12,3 GB", "4,2 MB", "32 KB" (decimal, como a etiqueta do cartao)
static void tamanho(unsigned long long b, char *s, size_t n)
{
    if (b >= 1000000000ULL) {
        unsigned long long d = (b + 50000000ULL) / 100000000ULL;
        snprintf(s, n, "%llu,%llu GB", d / 10, d % 10);
    }
    else if (b >= 1000000ULL) {
        unsigned long long d = (b + 50000ULL) / 100000ULL;
        snprintf(s, n, "%llu,%llu MB", d / 10, d % 10);
    }
    else
        snprintf(s, n, "%llu KB", (b + 500ULL) / 1000ULL);
}

static unsigned long long tam_arquivo(const char *caminho)
{
    struct stat st;
    return stat(caminho, &st) == 0 ? (unsigned long long)st.st_size : 0;
}

static void soma_save(const char *tipo, const char *core, const char *arquivo, const char *caminho, void *dados)
{
    (void)tipo;
    (void)core;
    (void)arquivo;
    *(unsigned long long *)dados += tam_arquivo(caminho);
}

static void ler_fotos(void)
{
    free(fotos);
    free(fotos_tam);
    fotos = NULL;
    fotos_tam = NULL;
    n_fotos = 0;
    const char *pasta = getenv("INSERT_CAPTURAS");
    if (!pasta)
        pasta = "/mnt/SDCARD/Screenshots";
    DIR *d = opendir(pasta);
    if (!d)
        return;
    fotos = malloc(sizeof(*fotos) * ARM_FOTOS_MAX);
    fotos_tam = malloc(sizeof(*fotos_tam) * ARM_FOTOS_MAX);
    struct dirent *e;
    while (fotos && fotos_tam && n_fotos < ARM_FOTOS_MAX && (e = readdir(d))) {
        size_t n = strlen(e->d_name);
        if (e->d_name[0] == '.' || n < 5 || n >= ARM_NOME || strcmp(e->d_name + n - 4, ".png") != 0)
            continue;
        char caminho[MAX_CAMINHO * 2];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        snprintf(fotos[n_fotos], ARM_NOME, "%.*s", ARM_NOME - 1, e->d_name);
        fotos_tam[n_fotos++] = tam_arquivo(caminho);
    }
    closedir(d);
}

// Nome base das capturas do jogo: "<arquivo sem extensao>_"
static size_t base_capturas(const char *rom, char *base, size_t n)
{
    const char *barra = strrchr(rom, '/');
    sem_extensao(barra ? barra + 1 : rom, base, n - 2);
    strcat(base, "_");
    return strlen(base);
}

static void medir(int pos)
{
    medida_t *m = &medidas[ordem[pos]];
    if (m->medido)
        return;
    const jogo_t *j = &jogos[ordem[pos]];
    m->rom = tam_arquivo(j->caminho);
    listar_saves(j->caminho, soma_save, &m->saves);
    // Capturas: "<arquivo sem extensao>_000.png"
    char base[MAX_CAMINHO];
    size_t n = base_capturas(j->caminho, base, sizeof(base));
    for (int i = 0; i < n_fotos; i++) {
        const char *resto = fotos[i] + n;
        size_t digitos = strlen(resto) - 4; // sem o ".png"
        if (strncmp(fotos[i], base, n) == 0 && digitos > 0 && strspn(resto, "0123456789") == digitos) {
            m->fotos += fotos_tam[i];
            m->n_fotos++;
        }
    }
    m->medido = true;
}

void armazenamento_abrir(const char *roms)
{
    total = num_jogos;
    for (int i = 0; i < total; i++)
        ordem[i] = i;
    qsort(ordem, total, sizeof(int), comparar);
    memset(medidas, 0, sizeof(medidas));
    sel = topo = 0;
    ler_fotos();

    struct statvfs fs;
    if (statvfs(roms, &fs) == 0) {
        char livre[24], tot[24];
        tamanho((unsigned long long)fs.f_bavail * fs.f_frsize, livre, sizeof(livre));
        tamanho((unsigned long long)fs.f_blocks * fs.f_frsize, tot, sizeof(tot));
        snprintf(resumo, sizeof(resumo), "Cartão: %s livres de %s", livre, tot);
    }
    else
        snprintf(resumo, sizeof(resumo), "Cartão: espaço indisponível");
}

void armazenamento_apagar_capturas(const char *rom)
{
    const char *pasta = getenv("INSERT_CAPTURAS");
    if (!pasta)
        pasta = "/mnt/SDCARD/Screenshots";
    DIR *d = opendir(pasta);
    if (!d)
        return;
    char base[MAX_CAMINHO];
    size_t n = base_capturas(rom, base, sizeof(base));
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t t = strlen(e->d_name);
        if (t < n + 5 || strncmp(e->d_name, base, n) != 0 || strcmp(e->d_name + t - 4, ".png") != 0)
            continue;
        size_t digitos = t - n - 4;
        if (strspn(e->d_name + n, "0123456789") != digitos)
            continue;
        char caminho[MAX_CAMINHO * 2];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        remove(caminho);
    }
    closedir(d);
}

int armazenamento_jogo(void) { return total > 0 ? ordem[sel] : -1; }

void armazenamento_recarregar(void)
{
    char selecionado[MAX_CAMINHO] = "";
    if (total > 0 && ordem[sel] < num_jogos)
        snprintf(selecionado, sizeof(selecionado), "%s", jogos[ordem[sel]].caminho);
    int sel_antes = sel;
    total = num_jogos;
    for (int i = 0; i < total; i++)
        ordem[i] = i;
    qsort(ordem, total, sizeof(int), comparar);
    memset(medidas, 0, sizeof(medidas));
    ler_fotos();
    sel = sel_antes < total ? sel_antes : total - 1; // jogo apagado: o proximo ocupa a linha
    if (sel < 0)
        sel = 0;
    for (int i = 0; i < total && selecionado[0]; i++)
        if (strcmp(jogos[ordem[i]].caminho, selecionado) == 0)
            sel = i; // o mesmo jogo, se ele continua na lista
    if (sel < topo)
        topo = sel;
    if (sel >= topo + ARM_LINHAS)
        topo = sel - ARM_LINHAS + 1;
}

bool armazenamento_tecla(SDLKey k)
{
    if (k == BTN_B)
        return false;
    if (total == 0)
        return true;
    if (k == BTN_UP && sel > 0)
        sel--;
    else if (k == BTN_DOWN && sel < total - 1)
        sel++;
    else if (k == BTN_L1)
        sel = sel > ARM_LINHAS ? sel - ARM_LINHAS : 0;
    else if (k == BTN_R1)
        sel = sel + ARM_LINHAS < total ? sel + ARM_LINHAS : total - 1;
    if (sel < topo)
        topo = sel;
    if (sel >= topo + ARM_LINHAS)
        topo = sel - ARM_LINHAS + 1;
    return true;
}

void armazenamento_desenhar(void)
{
    desenhar_fundo();
    desenhar_topo("Armazenamento", NULL);
    texto(fonte_body, resumo, COR_TEXTO_SECUNDARIO, MARGEM + PILULA_PADDING, AJUSTES_TOPO - 6, false);

    if (total == 0) {
        texto(fonte_body, "Nenhum jogo no cartão.", COR_TEXTO_SECUNDARIO, 320, 240, true);
        desenhar_acoes("B", "Voltar", 0, NULL, NULL);
        return;
    }
    for (int i = 0; i < ARM_LINHAS && topo + i < total; i++) {
        int pos = topo + i, y = ARM_TOPO + i * ARM_LINHA, cy = y + ARM_LINHA / 2;
        const jogo_t *j = &jogos[ordem[pos]];
        medir(pos);
        const medida_t *m = &medidas[ordem[pos]];
        if (pos == sel)
            faixa_foco(MARGEM, y, 640 - 2 * MARGEM, ARM_LINHA);
        char soma[24];
        tamanho(m->rom + m->saves + m->fotos, soma, sizeof(soma));
        int w_soma = largura_texto(fonte_body, soma);
        int x = MARGEM + PILULA_PADDING;
        Uint32 cor = pos == sel ? COR_TEXTO : COR_TEXTO_SECUNDARIO;
        texto(fonte_body, SISTEMAS[j->sistema].rotulo, COR_TEXTO_SECUNDARIO, x, cy, false);
        texto_cortado(fonte_body, j->nome, cor, x + 90, cy, 640 - MARGEM - PILULA_PADDING - w_soma - 16 - (x + 90), false);
        texto(fonte_body, soma, cor, 640 - MARGEM - PILULA_PADDING - w_soma, cy, false);
    }
    // Detalhe do jogo selecionado, sob a lista
    const medida_t *m = &medidas[ordem[sel]];
    char a[24], b[24], c[24], linha[128];
    tamanho(m->rom, a, sizeof(a));
    tamanho(m->saves, b, sizeof(b));
    tamanho(m->fotos, c, sizeof(c));
    snprintf(linha, sizeof(linha), "Jogo %s · Saves %s · Capturas %d (%s)", a, b, m->n_fotos, c);
    texto(fonte_body, linha, COR_TEXTO, MARGEM + PILULA_PADDING, ARM_TOPO + ARM_LINHAS * ARM_LINHA + 14, false);
    desenhar_acoes("A", "Apagar", COR_PERIGO, "B", "Voltar");
}
