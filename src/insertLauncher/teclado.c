// Teclado na tela do console (ver teclado.h e docs/ux/wifi.md).
//
// Grade de 10 colunas: 4 fileiras de caracteres, que mudam com a camada
// (minusculas, maiusculas, simbolos), e uma de teclas especiais que ocupam
// varias colunas (camada, espaco, apagar, OK). O cursor lembra a coluna:
// subir da fileira especial volta para a coluna de onde se desceu.

#include <stdio.h>
#include <string.h>

#include "interface.h"
#include "keymap.h"
#include "som.h"
#include "teclado.h"

#define COLUNAS 10
#define FILEIRAS_CARACTERES 4
#define FILEIRAS (FILEIRAS_CARACTERES + 1)
#define NUM_CAMADAS 3
#define TECLADO_SELECAO_FOLGA 2 // px de realce em volta do texto selecionado

// Todo o ASCII imprimivel cabe nas tres camadas (o espaco tem tecla propria)
static const char *const CAMADAS[NUM_CAMADAS][FILEIRAS_CARACTERES] = {
    {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm_.@"},
    {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_.@"},
    {"1234567890", "!#$%&*()+=", "[]{}<>/\\|~", "'\";:,.?^`-"},
};
static const char *const CAMADA_ROTULO[NUM_CAMADAS] = {"abc", "ABC", "#+="};

// Fileira especial: primeira coluna de cada tecla (a ultima vai ate COLUNAS)
typedef enum { ESP_CAMADA,
               ESP_ESPACO,
               ESP_APAGAR,
               ESP_OK,
               NUM_ESPECIAIS } especial_t;
static const int ESPECIAL_INICIO[NUM_ESPECIAIS + 1] = {0, 2, 6, 8, COLUNAS};

static struct {
    char texto[TECLADO_MAX];
    char titulo[64], rotulo[MAX_NOME], acao[32], aviso[96];
    int min, max;
    int camada, fileira, coluna;
    Uint32 ultimo_b;  // ms do ultimo B: segurado, ele apaga tudo mas nao volta
    bool selecionado; // texto inicial em realce: o proximo caractere ou B substitui/limpa tudo
} t;

static especial_t especial_na(int coluna)
{
    int k = 0;
    while (k + 1 < NUM_ESPECIAIS && coluna >= ESPECIAL_INICIO[k + 1])
        k++;
    return (especial_t)k;
}

void teclado_abrir(const char *titulo, const char *rotulo, const char *acao, const char *inicial, int min, int max)
{
    memset(&t, 0, sizeof(t));
    snprintf(t.titulo, sizeof(t.titulo), "%s", titulo);
    snprintf(t.rotulo, sizeof(t.rotulo), "%s", rotulo);
    snprintf(t.acao, sizeof(t.acao), "%s", acao);
    snprintf(t.texto, sizeof(t.texto), "%s", inicial ? inicial : "");
    t.min = min;
    t.max = max < TECLADO_MAX - 1 ? max : TECLADO_MAX - 1;
    t.fileira = 1; // comeca no "q": senha costuma comecar por letra
}

const char *teclado_texto(void) { return t.texto; }

void teclado_selecionar_tudo(void) { t.selecionado = t.texto[0] != '\0'; }

static void inserir(char c)
{
    if (t.selecionado) { // o primeiro caractere substitui o texto selecionado
        t.texto[0] = '\0';
        t.selecionado = false;
    }
    size_t n = strlen(t.texto);
    if ((int)n >= t.max) {
        snprintf(t.aviso, sizeof(t.aviso), "Máximo de %d caracteres.", t.max);
        return;
    }
    t.texto[n] = c;
    t.texto[n + 1] = '\0';
}

static void apagar(void)
{
    if (t.selecionado) { // apagar com selecao limpa tudo de uma vez
        t.texto[0] = '\0';
        t.selecionado = false;
        return;
    }
    size_t n = strlen(t.texto);
    if (n > 0)
        t.texto[n - 1] = '\0';
}

static teclado_resultado_t confirmar(void)
{
    int n = (int)strlen(t.texto);
    if (n >= t.min && n <= t.max)
        return TECLADO_OK;
    if (t.min == t.max)
        snprintf(t.aviso, sizeof(t.aviso), "Use %d caracteres.", t.min);
    else
        snprintf(t.aviso, sizeof(t.aviso), "Use de %d a %d caracteres.", t.min, t.max);
    return TECLADO_SEGUE;
}

teclado_resultado_t teclado_tecla(SDLKey k)
{
    t.aviso[0] = '\0';
    bool especial = t.fileira == FILEIRAS_CARACTERES;
    switch (k) {
    case BTN_UP:
        t.fileira = (t.fileira + FILEIRAS - 1) % FILEIRAS;
        break;
    case BTN_DOWN:
        t.fileira = (t.fileira + 1) % FILEIRAS;
        break;
    case BTN_LEFT:
        if (especial) {
            especial_t e = especial_na(t.coluna);
            t.coluna = ESPECIAL_INICIO[(e + NUM_ESPECIAIS - 1) % NUM_ESPECIAIS];
        }
        else
            t.coluna = (t.coluna + COLUNAS - 1) % COLUNAS;
        break;
    case BTN_RIGHT:
        if (especial) {
            especial_t e = especial_na(t.coluna);
            t.coluna = ESPECIAL_INICIO[(e + 1) % NUM_ESPECIAIS];
        }
        else
            t.coluna = (t.coluna + 1) % COLUNAS;
        break;
    case BTN_L1:
        t.camada = (t.camada + NUM_CAMADAS - 1) % NUM_CAMADAS;
        break;
    case BTN_R1:
        t.camada = (t.camada + 1) % NUM_CAMADAS;
        break;
    case BTN_Y:
        som_marcar(SOM_CONFIRMAR, SOM_PRIO_TECLA); // um espaco entra como qualquer letra
        inserir(' ');
        break;
    case BTN_START:
        som_marcar(SOM_CONFIRMAR, SOM_PRIO_TECLA);
        return confirmar();
    case BTN_B: {
        // Com texto, apaga. Vazio, volta, mas so num toque novo: segurar B
        // apaga tudo pela repeticao de tecla e nao deve sair da tela junto.
        Uint32 agora = SDL_GetTicks();
        bool repeticao = t.ultimo_b && agora - t.ultimo_b < TECLADO_REPETICAO;
        t.ultimo_b = agora;
        if (t.texto[0])
            apagar();
        else if (!repeticao)
            return TECLADO_CANCELA;
        break;
    }
    case BTN_A:
        if (!especial) {
            inserir(CAMADAS[t.camada][t.fileira][t.coluna]);
            break;
        }
        switch (especial_na(t.coluna)) {
        case ESP_CAMADA:
            t.camada = (t.camada + 1) % NUM_CAMADAS;
            break;
        case ESP_ESPACO:
            inserir(' ');
            break;
        case ESP_APAGAR:
            apagar();
            break;
        default:
            return confirmar();
        }
        break;
    default:
        break;
    }
    return TECLADO_SEGUE;
}

// Tecla: contorno como as pilulas de informacao; a selecionada e preenchida
// com a cor da acao (o mesmo peso da acao principal, visivel nos dois temas).
static void tecla(int x, int y, int w, const char *rotulo, bool selecionada)
{
    if (selecionada)
        retangulo_cortado(x, y, w, TECLA_ALTURA, COR_ACAO);
    else
        pilula(x, y, w, TECLA_ALTURA, 0);
    texto(fonte_body, rotulo, selecionada ? COR_ACAO_TEXTO : COR_TEXTO, x + w / 2, y + TECLA_ALTURA / 2, true);
}

// Campo: o fim do texto fica sempre a vista (o cursor esta la); o comeco
// que nao cabe vira "…". Contagem a direita, para a regra de tamanho.
static void desenhar_campo(void)
{
    int x = MARGEM, w = 640 - 2 * MARGEM, cy = TECLADO_CAMPO_Y + TECLADO_CAMPO_ALTURA / 2;
    pilula(x, TECLADO_CAMPO_Y, w, TECLADO_CAMPO_ALTURA, 0);
    char conta[16];
    snprintf(conta, sizeof(conta), "%d/%d", (int)strlen(t.texto), t.max);
    int w_conta = largura_texto(fonte_body, conta);
    texto(fonte_body, conta, COR_TEXTO_SECUNDARIO, x + w - PILULA_PADDING - w_conta, cy, false);

    int livre = w - 3 * PILULA_PADDING - w_conta - BORDA;
    const char *inicio = t.texto;
    char visivel[TECLADO_MAX + 8];
    snprintf(visivel, sizeof(visivel), "%s", inicio);
    while (*inicio && largura_texto(fonte_body, visivel) > livre)
        snprintf(visivel, sizeof(visivel), "…%s", ++inicio);
    int tx = x + PILULA_PADDING;
    if (t.selecionado) { // realce atras do texto; sem cursor
        SDL_Rect sel = {tx - TECLADO_SELECAO_FOLGA, cy - TIPO_BODY / 2 - TECLADO_SELECAO_FOLGA,
                        largura_texto(fonte_body, visivel) + 2 * TECLADO_SELECAO_FOLGA,
                        TIPO_BODY + 2 * TECLADO_SELECAO_FOLGA};
        SDL_FillRect(screen, &sel, mapear(screen, COR_ACAO));
        texto(fonte_body, visivel, COR_ACAO_TEXTO, tx, cy, false);
        return;
    }
    texto(fonte_body, visivel, COR_TEXTO, tx, cy, false);
    SDL_Rect cursor = {tx + (t.texto[0] ? largura_texto(fonte_body, visivel) : 0), cy - TIPO_BODY / 2, BORDA,
                       TIPO_BODY};
    SDL_FillRect(screen, &cursor, mapear(screen, COR_TEXTO));
}

// Pilula da acao principal com uma tecla de nome (START) no lugar do botao redondo
static void acao_start(void)
{
    int w_tecla = largura_texto(fonte_body, "START") + 2 * TECLA_FOLGA;
    int w = 2 * PILULA_PADDING + w_tecla + PILULA_ESPACO + largura_texto(fonte_body, t.acao);
    pilula(MARGEM, BASE_CY - PILULA_ALTURA / 2, w, PILULA_ALTURA, COR_ACAO);
    int x = MARGEM + PILULA_PADDING;
    retangulo_cortado(x, BASE_CY - BOTAO_TAM / 2, w_tecla, BOTAO_TAM, COR_ACAO_TEXTO);
    texto(fonte_body, "START", COR_ACAO, x + w_tecla / 2, BASE_CY, true);
    texto(fonte_body, t.acao, COR_ACAO_TEXTO, x + w_tecla + PILULA_ESPACO, BASE_CY, false);
}

void teclado_desenhar(void)
{
    desenhar_fundo();
    desenhar_topo(t.titulo, NULL);
    if (t.aviso[0])
        texto_cortado(fonte_body, t.aviso, COR_PERIGO, MARGEM + PILULA_PADDING, TECLADO_ROTULO_CY, 640 - 2 * (MARGEM + PILULA_PADDING), false);
    else
        texto_cortado(fonte_body, t.rotulo, COR_TEXTO_SECUNDARIO, MARGEM + PILULA_PADDING, TECLADO_ROTULO_CY, 640 - 2 * (MARGEM + PILULA_PADDING), false);
    desenhar_campo();

    // Camadas, como as abas de sistema: L/R trocam, a atual em destaque
    item_t camadas[NUM_CAMADAS + 2] = {{IT_GATILHO, "L", 0, 0}};
    for (int i = 0; i < NUM_CAMADAS; i++)
        camadas[i + 1] = (item_t){IT_TEXTO, CAMADA_ROTULO[i], 0, i == t.camada ? COR_TEXTO : COR_TEXTO_SECUNDARIO};
    camadas[NUM_CAMADAS + 1] = (item_t){IT_GATILHO, "R", 0, 0};
    chip(320, TECLADO_CAMADAS_CY, ANCORA_CENTRO, 0, camadas, NUM_CAMADAS + 2);

    int x0 = (640 - (COLUNAS * TECLA_LARGURA + (COLUNAS - 1) * TECLA_ESPACO)) / 2;
    int passo = TECLA_LARGURA + TECLA_ESPACO;
    for (int f = 0; f < FILEIRAS_CARACTERES; f++) {
        int y = TECLADO_TOPO + f * (TECLA_ALTURA + TECLA_ESPACO);
        for (int c = 0; c < COLUNAS; c++) {
            char rotulo[2] = {CAMADAS[t.camada][f][c], '\0'};
            tecla(x0 + c * passo, y, TECLA_LARGURA, rotulo, f == t.fileira && c == t.coluna);
        }
    }
    int y = TECLADO_TOPO + FILEIRAS_CARACTERES * (TECLA_ALTURA + TECLA_ESPACO);
    const char *rotulos[NUM_ESPECIAIS] = {CAMADA_ROTULO[(t.camada + 1) % NUM_CAMADAS], "Espaço", "Apagar", "OK"};
    especial_t sel = especial_na(t.coluna);
    for (int e = 0; e < NUM_ESPECIAIS; e++) {
        int c0 = ESPECIAL_INICIO[e], n = ESPECIAL_INICIO[e + 1] - c0;
        tecla(x0 + c0 * passo, y, n * passo - TECLA_ESPACO, rotulos[e],
              t.fileira == FILEIRAS_CARACTERES && (int)sel == e);
    }

    acao_start();
    item_t dir[] = {{IT_BOTAO, "B", 0, 0},
                    {IT_TEXTO, t.selecionado ? "Apagar tudo" : t.texto[0] ? "Apagar"
                                                                          : "Voltar",
                     0, 0},
                    {IT_BOTAO, "Y", 0, 0},
                    {IT_TEXTO, "Espaço", 0, 0}};
    chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, dir, 4);
}
