#define _GNU_SOURCE // strcasestr

#include "biblioteca.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// `core` e o nome que o RetroArch da a pasta com sort_savefiles_enable
// (library_name do core): Gambatte para GB e GBC, gpSP no GBA, fake-08 no PICO-8.
const sistema_info_t SISTEMAS[NUM_SISTEMAS] = {
    {"gb", "GB", "GB", "GB", "Gambatte"},
    {"gbc", "GBC", "GBC", "GBC", "Gambatte"},
    {"gba", "GBA", "GBA", "GBA", "gpSP"},
    {"pico8", "PICO-8", "PICO", "PICO", "fake-08"},
};

const char *CAPA_CHAVE[NUM_CAPAS] = {"auto", "gerada", "jogo", "cartao"};
const char *CAPA_ROTULO[NUM_CAPAS] = {"Automática", "Sem capa", "Do jogo", "Do cartão"};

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
        j->capa_x = j->capa_y = POSICAO_CENTRO;
        j->nome_proprio = j->oculto = false;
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
        char *tab = strchr(linha, '\t'); // caminho de ROM nao tem tabulacao
        if (!tab)
            continue;
        *tab = '\0';
        char *chave = tab + 1, *resto = strchr(chave, '\t');
        int x = POSICAO_CENTRO, y = POSICAO_CENTRO;
        if (resto) {
            *resto = '\0';
            if (sscanf(resto + 1, "%d\t%d", &x, &y) != 2)
                x = y = POSICAO_CENTRO;
            x = x < 0 ? 0 : x > 100 ? 100
                                    : x;
            y = y < 0 ? 0 : y > 100 ? 100
                                    : y;
        }
        for (int i = 0; i < n; i++)
            if (strcmp(jogos[i].caminho, linha) == 0)
                for (int c = 0; c < NUM_CAPAS; c++)
                    if (strcmp(CAPA_CHAVE[c], chave) == 0) {
                        jogos[i].capa = c;
                        jogos[i].capa_x = x;
                        jogos[i].capa_y = y;
                    }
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
        if (jogos[i].capa_x != POSICAO_CENTRO || jogos[i].capa_y != POSICAO_CENTRO)
            fprintf(f, "%s\t%s\t%d\t%d\n", jogos[i].caminho, CAPA_CHAVE[jogos[i].capa], jogos[i].capa_x,
                    jogos[i].capa_y);
        else if (jogos[i].capa != CAPA_AUTO)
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
    const char *p = getenv("INSERT_SAVES");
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

static void apagar_arvore(const char *caminho);

// Saves, estados e o historico de versoes de cada .srm
void apagar_saves(const char *rom)
{
    listar_saves(rom, apagar_um, NULL);
    char prefixo[MAX_CAMINHO], pasta[MAX_CAMINHO];
    prefixo_saves(rom, prefixo, sizeof(prefixo));
    snprintf(pasta, sizeof(pasta), "%s/saves/.historico", pasta_saves());
    DIR *d = opendir(pasta);
    struct dirent *core;
    while (d && (core = readdir(d))) {
        if (core->d_name[0] == '.')
            continue;
        char versoes[MAX_CAMINHO * 3];
        snprintf(versoes, sizeof(versoes), "%s/%s/%ssrm", pasta, core->d_name, prefixo);
        apagar_arvore(versoes);
    }
    if (d)
        closedir(d);
}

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
    if (com_saves) {
        apagar_saves(rom);
        char pasta[MAX_CAMINHO * 2];
        pasta_do_jogo(rom, pasta, sizeof(pasta));
        apagar_arvore(pasta); // nota e manual
    }
    gravar_nome(rom, "");
    gravar_oculto(rom, false);
    remover_recente(arq_recentes, rom);
    remove(rom);
}

// --------------------------------------------------------------- metadados

static char raiz_roms[MAX_CAMINHO];

void definir_raiz_roms(const char *roms)
{
    snprintf(raiz_roms, sizeof(raiz_roms), "%s", roms);
    size_t n = strlen(raiz_roms);
    while (n > 1 && raiz_roms[n - 1] == '/')
        raiz_roms[--n] = '\0';
}

const char *id_do_rom(const char *rom)
{
    size_t n = strlen(raiz_roms);
    if (n && strncmp(rom, raiz_roms, n) == 0 && rom[n] == '/')
        return rom + n + 1;
    return rom;
}

int escanear_biblioteca(const char *roms, jogo_t *jogos, int max)
{
    int n = escanear(roms, 2, jogos, 0, max);
    carregar_metadados(jogos, n);
    return n;
}

// <raiz>/.insertos/<arquivo>; false sem raiz definida
static bool caminho_metadados(const char *arquivo, char *saida, size_t n)
{
    if (!raiz_roms[0])
        return false;
    snprintf(saida, n, "%s/.insertos/%s", raiz_roms, arquivo);
    return true;
}

bool criar_pastas(const char *caminho)
{
    char p[MAX_CAMINHO * 3];
    snprintf(p, sizeof(p), "%s", caminho);
    for (char *c = p + 1; *c; c++)
        if (*c == '/') {
            *c = '\0';
            mkdir(p, 0755);
            *c = '/';
        }
    mkdir(p, 0755);
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

// A linha "<id>\t<valor>" (ou so "<id>") e do jogo `id`?
static bool linha_de(const char *linha, const char *id)
{
    size_t n = strlen(id);
    return strncmp(linha, id, n) == 0 && (linha[n] == '\t' || linha[n] == '\n' || linha[n] == '\0');
}

// Reescreve `arquivo` sem as linhas de `id` e, com `nova`, com ela no fim.
// Temporario + rename: um corte de energia deixa o antigo inteiro. Sem
// nenhuma linha, o arquivo sai.
static bool editar_linha(const char *arquivo, const char *id, const char *nova)
{
    char caminho[MAX_CAMINHO + 32], tmp[MAX_CAMINHO + 40], pasta[MAX_CAMINHO + 32];
    if (!caminho_metadados(arquivo, caminho, sizeof(caminho)))
        return false;
    FILE *in = fopen(caminho, "r");
    if (!in && !nova)
        return true; // nada a tirar
    snprintf(pasta, sizeof(pasta), "%s", caminho);
    *strrchr(pasta, '/') = '\0';
    snprintf(tmp, sizeof(tmp), "%s.tmp", caminho);
    FILE *out = criar_pastas(pasta) ? fopen(tmp, "w") : NULL;
    if (!out) {
        if (in)
            fclose(in);
        return false;
    }
    char linha[MAX_CAMINHO + MAX_NOME + 8];
    long escritas = 0;
    while (in && fgets(linha, sizeof(linha), in))
        if (linha[0] != '\n' && !linha_de(linha, id)) {
            fputs(linha, out);
            escritas++;
        }
    if (in)
        fclose(in);
    if (nova) {
        fprintf(out, "%s\n", nova);
        escritas++;
    }
    bool ok = fclose(out) == 0;
    if (ok && escritas == 0) {
        remove(tmp);
        remove(caminho);
        return true;
    }
    if (!ok || rename(tmp, caminho) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

void carregar_metadados(jogo_t *jogos, int n)
{
    char caminho[MAX_CAMINHO + 32], linha[MAX_CAMINHO + MAX_NOME + 8];
    FILE *f = caminho_metadados("nomes", caminho, sizeof(caminho)) ? fopen(caminho, "r") : NULL;
    while (f && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        char *tab = strchr(linha, '\t');
        if (!tab || !tab[1])
            continue;
        *tab = '\0';
        for (int i = 0; i < n; i++)
            if (strcmp(id_do_rom(jogos[i].caminho), linha) == 0) {
                snprintf(jogos[i].nome, sizeof(jogos[i].nome), "%.*s", MAX_NOME - 1, tab + 1);
                jogos[i].nome_proprio = true;
            }
    }
    if (f)
        fclose(f);
    f = caminho_metadados("ocultos", caminho, sizeof(caminho)) ? fopen(caminho, "r") : NULL;
    while (f && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        for (int i = 0; i < n; i++)
            if (strcmp(id_do_rom(jogos[i].caminho), linha) == 0)
                jogos[i].oculto = true;
    }
    if (f)
        fclose(f);
}

bool gravar_nome(const char *rom, const char *nome)
{
    const char *barra = strrchr(rom, '/');
    char limpo[MAX_NOME], linha[MAX_CAMINHO + MAX_NOME + 8];
    nome_limpo(barra ? barra + 1 : rom, limpo);
    const char *id = id_do_rom(rom);
    if (!nome || !*nome || strcmp(nome, limpo) == 0)
        return editar_linha("nomes", id, NULL);
    snprintf(linha, sizeof(linha), "%s\t%s", id, nome);
    return editar_linha("nomes", id, linha);
}

bool gravar_oculto(const char *rom, bool oculto)
{
    const char *id = id_do_rom(rom);
    return editar_linha("ocultos", id, oculto ? id : NULL);
}

void pasta_do_jogo(const char *rom, char *saida, size_t n)
{
    char rel[MAX_CAMINHO + 8];
    snprintf(rel, sizeof(rel), "jogos/%s", id_do_rom(rom));
    if (!caminho_metadados(rel, saida, n))
        *saida = '\0';
}

void caminho_nota(const char *rom, char *saida, size_t n)
{
    char pasta[MAX_CAMINHO + 64];
    pasta_do_jogo(rom, pasta, sizeof(pasta));
    snprintf(saida, n, "%s/nota.txt", pasta);
    if (!pasta[0])
        *saida = '\0';
}

void pasta_manual(const char *rom, char *saida, size_t n)
{
    char pasta[MAX_CAMINHO + 64];
    pasta_do_jogo(rom, pasta, sizeof(pasta));
    snprintf(saida, n, "%s/manual", pasta);
    if (!pasta[0])
        *saida = '\0';
}

bool ler_nota(const char *rom, char *saida, size_t n)
{
    char caminho[MAX_CAMINHO * 2];
    caminho_nota(rom, caminho, sizeof(caminho));
    *saida = '\0';
    FILE *f = caminho[0] ? fopen(caminho, "rb") : NULL;
    if (!f)
        return false;
    size_t k = fread(saida, 1, n - 1, f);
    fclose(f);
    saida[k] = '\0';
    return k > 0;
}

bool gravar_nota(const char *rom, const char *texto)
{
    char caminho[MAX_CAMINHO * 2], pasta[MAX_CAMINHO * 2], tmp[MAX_CAMINHO * 2 + 8];
    caminho_nota(rom, caminho, sizeof(caminho));
    if (!caminho[0])
        return false;
    pasta_do_jogo(rom, pasta, sizeof(pasta));
    if (!*texto) {
        remove(caminho);
        rmdir(pasta); // sem manual, a pasta do jogo fica vazia: sai
        return true;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", caminho);
    FILE *f = criar_pastas(pasta) ? fopen(tmp, "wb") : NULL;
    if (!f)
        return false;
    size_t n = strlen(texto);
    bool ok = fwrite(texto, 1, n, f) == n;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, caminho) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

// rm -r, sem seguir links
static void apagar_arvore(const char *caminho)
{
    struct stat st;
    if (!*caminho || lstat(caminho, &st) != 0)
        return;
    if (!S_ISDIR(st.st_mode)) {
        remove(caminho);
        return;
    }
    DIR *d = opendir(caminho);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        char filho[MAX_CAMINHO * 3];
        snprintf(filho, sizeof(filho), "%s/%s", caminho, e->d_name);
        apagar_arvore(filho);
    }
    if (d)
        closedir(d);
    rmdir(caminho);
}

// ------------------------------------------------------ historico de saves

void pasta_historico(const char *core, const char *save, char *saida, size_t n)
{
    snprintf(saida, n, "%s/saves/.historico/%s/%s", pasta_saves(), core, save);
}

bool arquivos_iguais(const char *a, const char *b)
{
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    bool iguais = fa && fb;
    char ba[8192], bb[8192];
    while (iguais) {
        size_t na = fread(ba, 1, sizeof(ba), fa), nb = fread(bb, 1, sizeof(bb), fb);
        iguais = na == nb && memcmp(ba, bb, na) == 0;
        if (na == 0)
            break;
    }
    if (fa)
        fclose(fa);
    if (fb)
        fclose(fb);
    return iguais;
}

bool copiar_arquivo(const char *de, const char *para)
{
    char tmp[MAX_CAMINHO * 3 + 16];
    const char *barra = strrchr(para, '/');
    snprintf(tmp, sizeof(tmp), "%.*s.%s.parcial", barra ? (int)(barra - para + 1) : 0, para, barra ? barra + 1 : para);
    FILE *in = fopen(de, "rb");
    FILE *out = in ? fopen(tmp, "wb") : NULL;
    if (!out) {
        if (in)
            fclose(in);
        return false;
    }
    char buf[16384];
    size_t k;
    bool ok = true;
    while (ok && (k = fread(buf, 1, sizeof(buf), in)) > 0)
        ok = fwrite(buf, 1, k, out) == k;
    ok = !ferror(in) && ok;
    fclose(in);
    ok = fflush(out) == 0 && fsync(fileno(out)) == 0 && ok;
    ok = fclose(out) == 0 && ok;
    if (!ok || rename(tmp, para) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

void afastar_estado_auto(const char *rom, const char *core)
{
    char prefixo[MAX_CAMINHO], estado[MAX_CAMINHO * 2], bak[MAX_CAMINHO * 2 + 8];
    prefixo_saves(rom, prefixo, sizeof(prefixo));
    snprintf(estado, sizeof(estado), "%s/states/%s/%sstate.auto", pasta_saves(), core, prefixo);
    snprintf(bak, sizeof(bak), "%s.bak", estado);
    if (existe(estado))
        rename(estado, bak);
    else
        remove(bak); // a copia de estado antiga nao combina com o save anterior novo
    snprintf(estado, sizeof(estado), "%s/states/%s/%sstate.auto.png", pasta_saves(), core, prefixo);
    remove(estado);
}

typedef struct {
    char caminho[MAX_CAMINHO * 3];
    char nome[64];
    long long tam;
} versao_t;

static int versao_mais_antiga(const void *a, const void *b)
{
    return strcmp(((const versao_t *)a)->nome, ((const versao_t *)b)->nome);
}

// Versoes ("<data>.srm") de `pasta`, descendo `nivel` pastas (2 na raiz do
// historico: <core>/<save>), da mais antiga para a mais nova, em *v (memoria
// nova, que cresce). Devolve o total.
static int juntar_versoes(const char *pasta, int nivel, versao_t **v, int n, int *cap)
{
    DIR *d = opendir(pasta);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.')
            continue;
        char caminho[MAX_CAMINHO * 3];
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, e->d_name);
        if (nivel > 0) {
            n = juntar_versoes(caminho, nivel - 1, v, n, cap);
            continue;
        }
        size_t k = strlen(e->d_name);
        struct stat st;
        if (k < 5 || k >= sizeof((*v)->nome) || strcmp(e->d_name + k - 4, ".srm") != 0 || lstat(caminho, &st) != 0 ||
            !S_ISREG(st.st_mode))
            continue;
        if (n == *cap) {
            *cap = *cap ? *cap * 2 : 16;
            *v = realloc(*v, *cap * sizeof(versao_t));
        }
        snprintf((*v)[n].caminho, sizeof((*v)[n].caminho), "%s", caminho);
        snprintf((*v)[n].nome, sizeof((*v)[n].nome), "%.63s", e->d_name);
        (*v)[n].tam = st.st_size;
        n++;
    }
    if (d)
        closedir(d);
    if (n > 0)
        qsort(*v, n, sizeof(versao_t), versao_mais_antiga);
    return n;
}

static void registrar_um(const char *tipo, const char *core, const char *arquivo, const char *caminho, void *dados)
{
    size_t n = strlen(arquivo);
    struct stat st;
    if (strcmp(tipo, "saves") != 0 || n < 5 || strcmp(arquivo + n - 4, ".srm") != 0 || stat(caminho, &st) != 0 ||
        st.st_size == 0)
        return;
    char pasta[MAX_CAMINHO * 3];
    pasta_historico(core, arquivo, pasta, sizeof(pasta));
    versao_t *v = NULL;
    int cap = 0, k = juntar_versoes(pasta, 0, &v, 0, &cap);
    bool repetida = false;
    for (int i = 0; i < k && !repetida; i++)
        repetida = v[i].tam == st.st_size && arquivos_iguais(v[i].caminho, caminho);
    char destino[MAX_CAMINHO * 3 + 48] = "";
    if (!repetida && criar_pastas(pasta)) {
        // Nome pela data da gravacao, em UTC; no mesmo segundo, um sufixo
        char data[32];
        struct tm tm;
        time_t t = st.st_mtime;
        gmtime_r(&t, &tm);
        strftime(data, sizeof(data), "%Y%m%d-%H%M%S", &tm);
        snprintf(destino, sizeof(destino), "%s/%s.srm", pasta, data);
        for (int s = 1; existe(destino) && s < 100; s++)
            snprintf(destino, sizeof(destino), "%s/%s-%02d.srm", pasta, data, s);
        if (copiar_arquivo(caminho, destino)) {
            (*(int *)dados)++;
            k = juntar_versoes(pasta, 0, &v, 0, &cap);
        }
        else
            destino[0] = '\0';
    }
    // As mais antigas saem, menos a que acabou de entrar: com o relogio
    // atrasado ela teria a data mais antiga
    for (int i = 0, sobra = k; i < k && sobra > HISTORICO_VERSOES; i++)
        if (strcmp(v[i].caminho, destino) != 0) {
            remove(v[i].caminho);
            sobra--;
        }
    free(v);
}

int historico_registrar(const char *rom)
{
    int novas = 0;
    listar_saves(rom, registrar_um, &novas);
    if (novas == 0)
        return 0;
    // Limite total: saem as versoes mais antigas de qualquer jogo
    char pasta[MAX_CAMINHO];
    snprintf(pasta, sizeof(pasta), "%s/saves/.historico", pasta_saves());
    versao_t *v = NULL;
    int cap = 0, k = juntar_versoes(pasta, 2, &v, 0, &cap);
    long long total = 0;
    for (int i = 0; i < k; i++)
        total += v[i].tam;
    for (int i = 0; i < k && total > HISTORICO_LIMITE; i++) {
        remove(v[i].caminho);
        total -= v[i].tam;
    }
    free(v);
    return novas;
}

void historico_listar(const char *rom, cada_versao_fn cb, void *dados)
{
    char prefixo[MAX_CAMINHO], pasta[MAX_CAMINHO], save[MAX_CAMINHO + 4];
    prefixo_saves(rom, prefixo, sizeof(prefixo));
    snprintf(save, sizeof(save), "%ssrm", prefixo);
    snprintf(pasta, sizeof(pasta), "%s/saves/.historico", pasta_saves());
    DIR *d = opendir(pasta);
    struct dirent *core;
    while (d && (core = readdir(d))) {
        if (core->d_name[0] == '.')
            continue;
        char versoes[MAX_CAMINHO * 3];
        pasta_historico(core->d_name, save, versoes, sizeof(versoes));
        versao_t *v = NULL;
        int cap = 0, k = juntar_versoes(versoes, 0, &v, 0, &cap);
        for (int i = 0; i < k; i++)
            cb(core->d_name, save, v[i].nome, v[i].caminho, dados);
        free(v);
    }
    if (d)
        closedir(d);
}
