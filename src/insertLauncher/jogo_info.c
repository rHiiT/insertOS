// Nota e horas jogadas nas Opcoes do jogo. Ver jogo_info.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "atividade.h"
#include "interface.h"
#include "jogo_info.h"
#include "keymap.h"

#define NOTA_MAX_LINHAS 1000 // nota de 16 KB so com quebras: o resto vira "…"
#define NOTA_LINHA_BYTES 192 // ~45 caracteres de ate 4 bytes

static char rom[MAX_CAMINHO], nome[MAX_NOME];
static char horas[32], ultima[48];
static bool tem_nota;

static char (*linhas)[NOTA_LINHA_BYTES];
static int num_linhas, rolagem;
static bool aberta;

// Agora para "jogado há": INSERT_AGORA (segundos, capturas de teste) ou o relogio.
static long long agora(void)
{
    const char *fixo = getenv("INSERT_AGORA");
    return fixo ? atoll(fixo) : (long long)time(NULL);
}

void info_carregar(const jogo_t *j)
{
    snprintf(rom, sizeof(rom), "%s", j->caminho);
    snprintf(nome, sizeof(nome), "%s", j->nome);
    char caminho[MAX_CAMINHO * 2];
    caminho_nota(j->caminho, caminho, sizeof(caminho));
    FILE *f = caminho[0] ? fopen(caminho, "rb") : NULL;
    tem_nota = f && fgetc(f) != EOF;
    if (f)
        fclose(f);
    long long seg = 0, quando = 0;
    horas[0] = ultima[0] = '\0';
    if (atividade_do_jogo(id_do_rom(j->caminho), &seg, &quando)) {
        formatar_horas(seg, horas, sizeof(horas));
        if (horas[0] && quando > 0)
            formatar_ultima(quando, agora(), ultima, sizeof(ultima));
    }
}

bool info_tem_nota(void) { return tem_nota; }

void info_desenhar_atividade(int x, int cy, int w)
{
    if (!horas[0])
        return;
    char linha[96];
    snprintf(linha, sizeof(linha), "%s%s%s", horas, ultima[0] ? " · " : "", ultima);
    if (largura_texto(fonte_body, linha) <= w) {
        texto(fonte_body, linha, COR_TEXTO_SECUNDARIO, x, cy, false);
        return;
    }
    // Em duas linhas, cada uma se le sozinha: "12 h de jogo" e "Jogado há 3 dias"
    snprintf(linha, sizeof(linha), "%s de jogo", horas);
    texto_cortado(fonte_body, linha, COR_TEXTO_SECUNDARIO, x, cy, w, false);
    snprintf(linha, sizeof(linha), "%s", ultima);
    if (linha[0] == 'j')
        linha[0] = 'J';
    texto_cortado(fonte_body, linha, COR_TEXTO_SECUNDARIO, x, cy + NOTA_LINHA, w, false);
}

// ------------------------------------------------------------------ nota

static void nova_linha(const char *s, size_t n)
{
    if (num_linhas >= NOTA_MAX_LINHAS)
        return;
    if (n >= NOTA_LINHA_BYTES)
        n = NOTA_LINHA_BYTES - 1;
    memcpy(linhas[num_linhas], s, n);
    linhas[num_linhas][n] = '\0';
    num_linhas++;
}

// Largura de s[0..n)
static int largura_n(const char *s, size_t n)
{
    char tmp[NOTA_LINHA_BYTES * 2];
    if (n >= sizeof(tmp))
        n = sizeof(tmp) - 1;
    memcpy(tmp, s, n);
    tmp[n] = '\0';
    return largura_texto(fonte_body, tmp);
}

// Bytes do caractere UTF-8 que comeca em s
static size_t tam_caractere(const char *s)
{
    size_t k = 1;
    while (s[k] && ((unsigned char)s[k] & 0xC0) == 0x80)
        k++;
    return k;
}

// Um paragrafo (sem \n) em linhas de ate `w` px: quebra nos espacos e, numa
// palavra maior que a linha, no meio dela.
static void quebrar_paragrafo(const char *p, size_t n, int w)
{
    size_t ini = 0;
    while (ini < n && p[ini] == ' ')
        ini++;
    if (ini >= n) {
        nova_linha("", 0);
        return;
    }
    while (ini < n) {
        size_t fim = ini, ultimo_espaco = 0;
        while (fim < n) {
            size_t prox = fim + tam_caractere(p + fim);
            if (prox > n)
                prox = n;
            if (prox - ini >= NOTA_LINHA_BYTES - 1 || largura_n(p + ini, prox - ini) > w)
                break;
            if (p[fim] == ' ')
                ultimo_espaco = fim;
            fim = prox;
        }
        if (fim < n && p[fim] != ' ' && ultimo_espaco > ini) // quebra no ultimo espaco que coube
            fim = ultimo_espaco;
        if (fim == ini) // nem um caractere coube (nao acontece com a fonte do console)
            fim = ini + tam_caractere(p + ini);
        nova_linha(p + ini, fim - ini);
        ini = fim;
        while (ini < n && p[ini] == ' ')
            ini++;
    }
}

bool nota_abrir(void)
{
    char *texto_nota = malloc(MAX_NOTA + 1);
    if (!texto_nota || !ler_nota(rom, texto_nota, MAX_NOTA + 1)) {
        free(texto_nota);
        return false;
    }
    for (char *c = texto_nota; *c; c++)
        if (*c == '\t' || *c == '\r')
            *c = ' ';
    free(linhas);
    linhas = malloc(sizeof(*linhas) * NOTA_MAX_LINHAS);
    num_linhas = rolagem = 0;
    int w = 640 - 2 * MARGEM - 2 * PILULA_PADDING - NOTA_BARRA - ESPACO_2;
    for (char *p = texto_nota; *p && num_linhas < NOTA_MAX_LINHAS;) {
        char *fim = strchr(p, '\n');
        size_t n = fim ? (size_t)(fim - p) : strlen(p);
        quebrar_paragrafo(p, n, w);
        p += n + (fim ? 1 : 0);
    }
    if (num_linhas == NOTA_MAX_LINHAS)
        snprintf(linhas[NOTA_MAX_LINHAS - 1], NOTA_LINHA_BYTES, "…");
    free(texto_nota);
    aberta = true;
    return true;
}

bool nota_aberta(void) { return aberta; }

void nota_fechar(void)
{
    aberta = false;
    free(linhas);
    linhas = NULL;
    num_linhas = 0;
}

static void rolar(int d)
{
    int max = num_linhas - NOTA_LINHAS;
    rolagem += d;
    if (rolagem > max)
        rolagem = max;
    if (rolagem < 0)
        rolagem = 0;
}

void nota_tecla(SDLKey k)
{
    if (k == BTN_B || k == BTN_A)
        nota_fechar();
    else if (k == BTN_UP)
        rolar(-1);
    else if (k == BTN_DOWN)
        rolar(1);
    else if (k == BTN_L1 || k == BTN_LEFT)
        rolar(-(NOTA_LINHAS - 1));
    else if (k == BTN_R1 || k == BTN_RIGHT)
        rolar(NOTA_LINHAS - 1);
}

void nota_desenhar(void)
{
    desenhar_fundo();
    desenhar_topo("Nota", NULL);
    int x = MARGEM + PILULA_PADDING;
    texto_cortado(fonte_body, nome, COR_TEXTO_SECUNDARIO, x, NOTA_TITULO_CY, 640 - 2 * x, false);
    for (int i = 0; i < NOTA_LINHAS && rolagem + i < num_linhas; i++)
        texto(fonte_body, linhas[rolagem + i], COR_TEXTO, x, NOTA_TOPO + i * NOTA_LINHA + NOTA_LINHA / 2, false);
    // Barra de rolagem so quando o texto passa da tela
    if (num_linhas > NOTA_LINHAS) {
        int altura = NOTA_LINHAS * NOTA_LINHA, bx = 640 - MARGEM - NOTA_BARRA;
        int h = altura * NOTA_LINHAS / num_linhas;
        if (h < 2 * NOTA_BARRA)
            h = 2 * NOTA_BARRA;
        int y = NOTA_TOPO + (altura - h) * rolagem / (num_linhas - NOTA_LINHAS);
        retangulo_cortado(bx, NOTA_TOPO, NOTA_BARRA, altura, COR_BORDA);
        retangulo_cortado(bx, y, NOTA_BARRA, h, COR_TEXTO_SECUNDARIO);
        // Dica de rolar na pilula da direita, como uma acao (o direcional nao tem letra)
        item_t rolar[] = {{IT_TEXTO, "↑↓", 0, 0}, {IT_TEXTO, "Rolar", 0, 0}};
        chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, rolar, 2);
    }
    desenhar_acoes("B", "Voltar", 0, NULL, NULL);
}
