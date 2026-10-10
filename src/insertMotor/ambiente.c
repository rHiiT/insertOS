#include "ambiente.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ambiente_t amb;

static bool log_debug = false; // INSERT_MOTOR_DEBUG: mensagens de debug do core

// ------------------------------------------------------------------ opcoes

#define MAX_OPCOES 256

typedef struct {
    char *chave;
    char *valor;   // valor em uso (o do .opt, se valido, senao o padrao)
    char *valores; // valores aceitos separados por '|' (NULL: aceita qualquer um)
} opcao_t;

static opcao_t opcoes[MAX_OPCOES];
static int num_opcoes;

// Pares lidos do .opt antes de o core registrar as opcoes.
static opcao_t lidas[MAX_OPCOES];
static int num_lidas;

static char *duplicar(const char *s) { return s ? strdup(s) : NULL; }

static const char *valor_lido(const char *chave)
{
    for (int i = 0; i < num_lidas; i++)
        if (strcmp(lidas[i].chave, chave) == 0)
            return lidas[i].valor;
    return NULL;
}

static bool aceita(const char *valores, const char *v)
{
    if (!valores)
        return true;
    size_t n = strlen(v);
    for (const char *p = valores; *p;) {
        const char *fim = strchr(p, '|');
        size_t tam = fim ? (size_t)(fim - p) : strlen(p);
        if (tam == n && strncmp(p, v, n) == 0)
            return true;
        if (!fim)
            break;
        p = fim + 1;
    }
    return false;
}

static opcao_t *achar_opcao(const char *chave)
{
    for (int i = 0; i < num_opcoes; i++)
        if (strcmp(opcoes[i].chave, chave) == 0)
            return &opcoes[i];
    return NULL;
}

// Registra (ou redefine) uma opcao. Como no RA, o valor do .opt so vale se
// estiver entre os aceitos; senao fica o padrao.
static void registrar(const char *chave, const char *padrao, char *valores)
{
    if (!chave || !padrao) {
        free(valores);
        return;
    }
    opcao_t *o = achar_opcao(chave);
    if (!o) {
        if (num_opcoes == MAX_OPCOES) {
            fprintf(stderr, "[motor] opcoes demais; %s ignorada\n", chave);
            free(valores);
            return;
        }
        o = &opcoes[num_opcoes++];
        o->chave = duplicar(chave);
    }
    else {
        free(o->valor);
        free(o->valores);
    }
    o->valores = valores;
    const char *lido = valor_lido(chave);
    o->valor = duplicar(lido && aceita(valores, lido) ? lido : padrao);
}

// Junta os valores de uma definicao v1/v2 ("a|b|c").
static char *juntar_valores(const struct retro_core_option_value *v)
{
    size_t tam = 1;
    for (int i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX && v[i].value; i++)
        tam += strlen(v[i].value) + 1;
    char *s = calloc(1, tam);
    if (!s)
        return NULL;
    for (int i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX && v[i].value; i++) {
        if (i)
            strcat(s, "|");
        strcat(s, v[i].value);
    }
    return s;
}

static void opcoes_v1(const struct retro_core_option_definition *d)
{
    for (; d && d->key; d++) {
        // sem default_value o padrao e o primeiro valor (regra do libretro.h)
        const char *padrao = d->default_value ? d->default_value : d->values[0].value;
        registrar(d->key, padrao, juntar_valores(d->values));
    }
}

static void opcoes_v2(const struct retro_core_options_v2 *o)
{
    if (!o)
        return;
    for (const struct retro_core_option_v2_definition *d = o->definitions; d && d->key; d++) {
        const char *padrao = d->default_value ? d->default_value : d->values[0].value;
        registrar(d->key, padrao, juntar_valores(d->values));
    }
}

// Formato antigo: "Descricao; padrao|outro|..." (o primeiro e o padrao).
static void opcoes_legado(const struct retro_variable *v)
{
    for (; v && v->key; v++) {
        const char *lista = v->value ? strchr(v->value, ';') : NULL;
        if (!lista)
            continue;
        lista++;
        while (*lista == ' ')
            lista++;
        char *valores = duplicar(lista);
        if (!valores)
            continue;
        char padrao[256];
        size_t n = strcspn(valores, "|");
        snprintf(padrao, sizeof(padrao), "%.*s", (int)n, valores);
        registrar(v->key, padrao, valores);
    }
}

// Le um .opt do RA: linhas `chave = "valor"`.
static bool ler_opt(const char *caminho)
{
    FILE *f = fopen(caminho, "r");
    if (!f)
        return false;
    char linha[1024];
    while (fgets(linha, sizeof(linha), f) && num_lidas < MAX_OPCOES) {
        char chave[256], valor[512];
        if (sscanf(linha, " %255[^= ] = \"%511[^\"]\"", chave, valor) == 2) {
            lidas[num_lidas].chave = duplicar(chave);
            lidas[num_lidas].valor = duplicar(valor);
            num_lidas++;
        }
    }
    fclose(f);
    fprintf(stderr, "[motor] opcoes de %s (%d)\n", caminho, num_lidas);
    return true;
}

// --------------------------------------------------------------- caminhos

// Nome do jogo como o RA (runloop_path_set_basename): nome do arquivo sem a
// ultima extensao. "Tetris.gb" -> "Tetris"; ".gb" fica ".gb".
static void nome_do_jogo(const char *rom, char *saida, size_t n)
{
    const char *barra = strrchr(rom, '/');
    snprintf(saida, n, "%s", barra ? barra + 1 : rom);
    char *ponto = strrchr(saida, '.');
    if (ponto && ponto != saida)
        *ponto = '\0';
}

void ambiente_iniciar(const char *core, const char *rom)
{
    const char *base = getenv("INSERT_SAVES");
    const char *bios = getenv("INSERT_BIOS");
    if (!base)
        base = "/mnt/SDCARD/Saves/CurrentProfile";
    if (!bios) // system_directory do retroarch.cfg do insertOS
        bios = "/mnt/SDCARD/BIOS";

    log_debug = getenv("INSERT_MOTOR_DEBUG") != NULL;
    memset(&amb, 0, sizeof(amb));
    amb.formato = RETRO_PIXEL_FORMAT_0RGB1555; // padrao do libretro.h
    snprintf(amb.core, sizeof(amb.core), "%s", core);
    snprintf(amb.pasta_bios, sizeof(amb.pasta_bios), "%s", bios);

    snprintf(amb.base, sizeof(amb.base), "%s", base);
    nome_do_jogo(rom, amb.jogo, sizeof(amb.jogo));
    const char *jogo = amb.jogo;
    snprintf(amb.pasta_saves, sizeof(amb.pasta_saves), "%s/saves/%s", base, core);
    snprintf(amb.pasta_estados, sizeof(amb.pasta_estados), "%s/states/%s", base, core);
    snprintf(amb.arquivo_srm, sizeof(amb.arquivo_srm), "%.500s/%.500s.srm", amb.pasta_saves, jogo);
    snprintf(amb.arquivo_rtc, sizeof(amb.arquivo_rtc), "%.500s/%.500s.rtc", amb.pasta_saves, jogo);
    snprintf(amb.arquivo_estado, sizeof(amb.arquivo_estado), "%.500s/%.500s.state.auto", amb.pasta_estados, jogo);

    // game_specific_options = true e global_core_options = false no
    // retroarch.cfg: primeiro o .opt do jogo, depois o do core.
    char opt[MOTOR_CAMINHO * 2];
    snprintf(opt, sizeof(opt), "%s/config/%s/%s.opt", base, core, jogo);
    if (!ler_opt(opt)) {
        snprintf(opt, sizeof(opt), "%s/config/%s/%s.opt", base, core, core);
        ler_opt(opt);
    }
}

void ambiente_liberar(void)
{
    for (int i = 0; i < num_opcoes; i++) {
        free(opcoes[i].chave);
        free(opcoes[i].valor);
        free(opcoes[i].valores);
    }
    for (int i = 0; i < num_lidas; i++) {
        free(lidas[i].chave);
        free(lidas[i].valor);
    }
    num_opcoes = num_lidas = 0;
}

// -------------------------------------------------------------------- log

static void registrar_log(enum retro_log_level nivel, const char *fmt, ...)
{
    if (nivel == RETRO_LOG_DEBUG && !log_debug)
        return;
    static const char *nomes[] = {"debug", "info", "aviso", "erro"};
    fprintf(stderr, "[core %s] ", nivel <= RETRO_LOG_ERROR ? nomes[nivel] : "?");
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
}

// -------------------------------------------------------------- environment

bool ambiente_cb(unsigned cmd, void *data)
{
    cmd &= ~(RETRO_ENVIRONMENT_EXPERIMENTAL | RETRO_ENVIRONMENT_PRIVATE);
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((struct retro_log_callback *)data)->log = registrar_log;
        return true;

    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        enum retro_pixel_format f = *(const enum retro_pixel_format *)data;
        if (f != RETRO_PIXEL_FORMAT_0RGB1555 && f != RETRO_PIXEL_FORMAT_RGB565 && f != RETRO_PIXEL_FORMAT_XRGB8888)
            return false;
        amb.formato = f;
        return true;
    }

    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char **)data = amb.pasta_bios;
        return true;
    // O RA responde a pasta ja separada por core (runloop_path_set_redirect)
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *(const char **)data = amb.pasta_saves;
        return true;

    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        *(unsigned *)data = 2;
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        opcoes_legado((const struct retro_variable *)data);
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
        opcoes_v1((const struct retro_core_option_definition *)data);
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
        opcoes_v1(((const struct retro_core_options_intl *)data)->us);
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
        opcoes_v2((const struct retro_core_options_v2 *)data);
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
        opcoes_v2(((const struct retro_core_options_v2_intl *)data)->us);
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        opcao_t *o = v && v->key ? achar_opcao(v->key) : NULL;
        if (v)
            v->value = o ? o->valor : NULL;
        return o != NULL;
    }
    case RETRO_ENVIRONMENT_SET_VARIABLE: { // o proprio core muda uma opcao
        const struct retro_variable *v = data;
        if (!v)
            return true; // pergunta se o frontend suporta
        opcao_t *o = v->key ? achar_opcao(v->key) : NULL;
        if (!o || !v->value || !aceita(o->valores, v->value))
            return false;
        free(o->valor);
        o->valor = duplicar(v->value);
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: // sem menu: nada muda durante o jogo
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
        return true;

    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        amb.av = *(const struct retro_system_av_info *)data;
        amb.av_mudou = true;
        return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
        amb.av.geometry = *(const struct retro_game_geometry *)data;
        amb.av_mudou = true;
        return true;

    case RETRO_ENVIRONMENT_GET_LANGUAGE: // ingles: valores das opcoes iguais aos do .opt
        *(unsigned *)data = RETRO_LANGUAGE_ENGLISH;
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool *)data = true;
        return true;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
        return true;
    case RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES:
        *(uint64_t *)data = 1u << RETRO_DEVICE_JOYPAD;
        return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
        *(int *)data = 1 | 2; // video e audio
        return true;
    case RETRO_ENVIRONMENT_GET_FASTFORWARDING: // "Desacelerar": nunca acelera
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION:
        *(unsigned *)data = 1;
        return true;

    case RETRO_ENVIRONMENT_SET_MESSAGE:
        fprintf(stderr, "[core msg] %s\n", ((const struct retro_message *)data)->msg);
        return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
        fprintf(stderr, "[core msg] %s\n", ((const struct retro_message_ext *)data)->msg);
        return true;

    // Avisos que o motor aceita e ignora.
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
    case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
    case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
    case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
        return true;

    default:
        // Marco 1: sem VFS, rumble, perf, frame time, status do buffer de
        // audio (marco 2) e fast-forward. O core segue o caminho sem eles.
        if (log_debug)
            fprintf(stderr, "[motor] environment %u nao suportado\n", cmd);
        return false;
    }
}
