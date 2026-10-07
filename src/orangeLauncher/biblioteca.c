#define _GNU_SOURCE // strcasestr

#include "biblioteca.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

// `core` e o nome que o RetroArch da a pasta com sort_savefiles_enable
// (library_name do core): Gambatte para GB e GBC, gpSP no GBA, fake-08 no PICO-8.
const sistema_info_t SISTEMAS[NUM_SISTEMAS] = {
    {"gb", "GB", "GB", "GB", "Gambatte"},
    {"gbc", "GBC", "GBC", "GBC", "Gambatte"},
    {"gba", "GBA", "GBA", "GBA", "gpSP"},
    {"pico8", "PICO-8", "PICO", "PICO", "fake-08"},
};

const char *CAPA_CHAVE[NUM_CAPAS] = {"auto", "gerada", "jogo", "cartao"};
const char *CAPA_ROTULO[NUM_CAPAS] = {"Automática", "Gerada", "Do jogo", "Do cartão"};

// -------------------------------------------------------------------- scan

int sistema_por_extensao(const char *arquivo)
{
    size_t n = strlen(arquivo);
    // `.p8.png` e extensao dupla: `.png` sozinho nao e jogo
    if (n > 7 && strcasecmp(arquivo + n - 7, ".p8.png") == 0)
        return SIS_PICO8;
    const char *ext = strrchr(arquivo, '.');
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

// Nome limpo provisorio. A versao final deve usar o libgamename do Onion.
void nome_limpo(const char *arquivo, char *saida)
{
    snprintf(saida, MAX_NOME, "%.*s", MAX_NOME - 1, arquivo); // nome longo e cortado de proposito
    char *p = strcasestr(saida, ".p8.png");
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

int escanear(const char *pasta, int profundidade, jogo_t *jogos, int n, int max)
{
    DIR *d = opendir(pasta);
    if (!d)
        return n;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        // ponto inicial: ocultos e envios em andamento do servidor (".nome.parcial")
        if (e->d_name[0] == '.')
            continue;
        char caminho[MAX_CAMINHO];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        struct stat st;
        if (stat(caminho, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (profundidade > 0)
                n = escanear(caminho, profundidade - 1, jogos, n, max);
            continue;
        }
        int s = sistema_por_extensao(e->d_name);
        if (s < 0)
            continue;
        jogo_t *j = &jogos[n++];
        snprintf(j->caminho, sizeof(j->caminho), "%s", caminho);
        nome_limpo(e->d_name, j->nome);
        j->sistema = s;
        j->capa = CAPA_AUTO;
    }
    closedir(d);
    return n;
}

// ------------------------------------------------------------------ capas

void sem_extensao(const char *arquivo, char *saida, size_t n)
{
    snprintf(saida, n, "%s", arquivo);
    char *ext = strcasestr(saida, ".p8.png");
    if (!ext)
        ext = strrchr(saida, '.');
    if (ext)
        *ext = '\0';
}

void caminho_imagem(const char *rom, char *saida, size_t n)
{
    const char *barra = strrchr(rom, '/');
    const char *base = barra ? barra + 1 : rom;
    int pasta = barra ? (int)(barra - rom) : 0;
    char nome[MAX_CAMINHO];
    sem_extensao(base, nome, sizeof(nome));
    snprintf(saida, n, "%.*s/Imgs/%s.png", pasta, rom, nome);
}

bool existe(const char *caminho)
{
    struct stat st;
    return stat(caminho, &st) == 0 && S_ISREG(st.st_mode);
}

void carregar_capas(const char *arquivo, jogo_t *jogos, int n)
{
    FILE *f = arquivo ? fopen(arquivo, "r") : NULL;
    if (!f)
        return;
    char linha[MAX_CAMINHO + 32];
    while (fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\n")] = '\0';
        char *tab = strrchr(linha, '\t');
        if (!tab)
            continue;
        *tab = '\0';
        for (int i = 0; i < n; i++)
            if (strcmp(jogos[i].caminho, linha) == 0)
                for (int c = 0; c < NUM_CAPAS; c++)
                    if (strcmp(CAPA_CHAVE[c], tab + 1) == 0)
                        jogos[i].capa = c;
    }
    fclose(f);
}

void salvar_capas(const char *arquivo, const jogo_t *jogos, int n)
{
    if (!arquivo)
        return;
    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", arquivo);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    for (int i = 0; i < n; i++)
        if (jogos[i].capa != CAPA_AUTO)
            fprintf(f, "%s\t%s\n", jogos[i].caminho, CAPA_CHAVE[jogos[i].capa]);
    fclose(f);
    rename(tmp, arquivo);
}

// ------------------------------------------------------------------ saves
//
// Saves e estados do RetroArch: <pasta>/{saves,states}/<core>/<nome>.<ext>
// (Onion separa por core). Limite herdado do RA: jogos com o mesmo nome no
// mesmo core (Tetris.gb e Tetris.gbc, ambos no Gambatte) ja dividem o save.

const char *pasta_saves(void)
{
    const char *p = getenv("ORANGE_SAVES");
    return p ? p : "/mnt/SDCARD/Saves/CurrentProfile";
}

void prefixo_saves(const char *rom, char *saida, size_t n)
{
    const char *barra = strrchr(rom, '/');
    sem_extensao(barra ? barra + 1 : rom, saida, n - 1);
    strcat(saida, ".");
}

void listar_saves(const char *rom, cada_save_fn cb, void *dados)
{
    char prefixo[MAX_CAMINHO];
    prefixo_saves(rom, prefixo, sizeof(prefixo));
    size_t n = strlen(prefixo);

    const char *tipos[] = {"saves", "states"};
    for (int t = 0; t < 2; t++) {
        char pasta[MAX_CAMINHO];
        snprintf(pasta, sizeof(pasta), "%s/%s", pasta_saves(), tipos[t]);
        DIR *d = opendir(pasta);
        if (!d)
            continue;
        struct dirent *core;
        while ((core = readdir(d))) {
            if (core->d_name[0] == '.')
                continue;
            char sub[MAX_CAMINHO * 2];
            snprintf(sub, sizeof(sub), "%s/%s", pasta, core->d_name);
            DIR *ds = opendir(sub);
            if (!ds)
                continue;
            struct dirent *e;
            while ((e = readdir(ds)))
                if (strncmp(e->d_name, prefixo, n) == 0) {
                    char caminho[MAX_CAMINHO * 3];
                    snprintf(caminho, sizeof(caminho), "%s/%s", sub, e->d_name);
                    if (existe(caminho))
                        cb(tipos[t], core->d_name, e->d_name, caminho, dados);
                }
            closedir(ds);
        }
        closedir(d);
    }
}

static void apagar_um(const char *tipo, const char *core, const char *arquivo, const char *caminho, void *dados)
{
    (void)tipo;
    (void)core;
    (void)arquivo;
    (void)dados;
    remove(caminho);
}

void apagar_saves(const char *rom) { listar_saves(rom, apagar_um, NULL); }

// --------------------------------------------------------------- recentes

void json_string(char *out, size_t n, const char *s)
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

// Grava num temporario e renomeia, para nao deixar a lista pela metade se a
// energia cair. `j_rom` tambem e a agulha da deduplicacao: escapado como na
// linha e entre aspas, para "Tetris.gb" nao casar com "Tetris.gbc".
void registrar_recente(const char *arquivo, const char *nome, const char *rom, const char *launch)
{
    if (!arquivo)
        return;
    char tmp[MAX_CAMINHO + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", arquivo);
    FILE *out = fopen(tmp, "w");
    if (!out)
        return;
    char j_nome[MAX_NOME * 2 + 8], j_rom[MAX_CAMINHO * 2 + 8], j_launch[MAX_CAMINHO * 2 + 8];
    json_string(j_nome, sizeof(j_nome), nome);
    json_string(j_rom, sizeof(j_rom), rom);
    json_string(j_launch, sizeof(j_launch), launch);
    fprintf(out, "{\"label\":%s,\"rompath\":%s,\"imgpath\":\"\",\"launch\":%s,\"type\":5}\n", j_nome, j_rom, j_launch);
    FILE *in = fopen(arquivo, "r");
    if (in) {
        char linha[MAX_CAMINHO * 4];
        while (fgets(linha, sizeof(linha), in))
            if (!strstr(linha, j_rom)) // o jogo sobe para o topo em vez de duplicar
                fputs(linha, out);
        fclose(in);
    }
    fclose(out);
    rename(tmp, arquivo);
}

void remover_recente(const char *arquivo, const char *rom)
{
    if (!arquivo)
        return;
    char agulha[MAX_CAMINHO * 2 + 8], tmp[MAX_CAMINHO + 8], linha[MAX_CAMINHO * 4];
    json_string(agulha, sizeof(agulha), rom);
    snprintf(tmp, sizeof(tmp), "%s.tmp", arquivo);
    FILE *in = fopen(arquivo, "r");
    if (!in)
        return;
    FILE *out = fopen(tmp, "w");
    if (!out) {
        fclose(in);
        return;
    }
    while (fgets(linha, sizeof(linha), in))
        if (!strstr(linha, agulha))
            fputs(linha, out);
    fclose(in);
    fclose(out);
    rename(tmp, arquivo);
}

// ------------------------------------------------------------------ apagar

void apagar_arquivos_do_jogo(const char *rom, bool com_saves, const char *arq_recentes)
{
    char img[MAX_CAMINHO * 2];
    caminho_imagem(rom, img, sizeof(img));
    remove(img);
    if (com_saves)
        apagar_saves(rom);
    remover_recente(arq_recentes, rom);
    remove(rom);
}
