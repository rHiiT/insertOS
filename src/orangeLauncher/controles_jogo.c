// Mapa dos controles de cada sistema, mostrado ao inserir o cartucho.
//
// Os mapas vem das configs reais, nao de suposicao (fontes em
// docs/ux/atalhos.md#mapa-dos-controles-por-sistema):
// - o RetroArch do Onion (sdl_miyoomini_joypad.c) entrega cada botao do Miyoo
//   como o botao de mesmo nome do controle libretro, e o retroarch.cfg nao
//   troca nenhum (input_player1_*_btn = indice do proprio botao);
// - o remap do Gambatte (remaps/Gambatte/Gambatte.rmp) tira o L1/R1 e manda o
//   L2/R2 para o L/R do core, que troca a paleta interna do Game Boy (so nos
//   jogos de GB; nos de GBC a colorizacao fica desligada);
// - Gambatte e gpSP tem turbo no X (A) e no Y (B); o gpSP acelera com o R2
//   segurado (o R2 do Gambatte foi para a paleta);
// - o fake-08 le B como O e A como X, e START abre a pausa do PICO-8.
//
// A tela fica parada ate o A, o B ou o fim da contagem. O jogo so abre
// depois: o launcher grava o comando e sai (orangeLauncher.c).

#include "controles_jogo.h"
#include "interface.h"
#include "keymap.h"

#define N(a) ((int)(sizeof(a) / sizeof(a[0])))

static const atalho_t BOTOES_GB[] = {
    {NULL, "Miyoo → GB"},
    {"←↑↓→", "→ Direcional"},
    {"(A)", "→ A"},
    {"(B)", "→ B"},
    {"START", "→ Start"},
    {"SELECT", "→ Select"},
};
static const atalho_t EXTRAS_GB[] = {
    {NULL, "Extras"},
    {"(X)", "Turbo A"},
    {"(Y)", "Turbo B"},
    {"L2 R2", "Troca a paleta"},
    {NULL, "No jogo"},
    {"MENU", "Salva e volta"},
};

static const atalho_t BOTOES_GBC[] = {
    {NULL, "Miyoo → GBC"},
    {"←↑↓→", "→ Direcional"},
    {"(A)", "→ A"},
    {"(B)", "→ B"},
    {"START", "→ Start"},
    {"SELECT", "→ Select"},
};
static const atalho_t EXTRAS_GBC[] = {
    {NULL, "Extras"},
    {"(X)", "Turbo A"},
    {"(Y)", "Turbo B"},
    {NULL, "No jogo"},
    {"MENU", "Salva e volta"},
};

static const atalho_t BOTOES_GBA[] = {
    {NULL, "Miyoo → GBA"},
    {"←↑↓→", "→ Direcional"},
    {"(A)", "→ A"},
    {"(B)", "→ B"},
    {"L1", "→ L"},
    {"R1", "→ R"},
    {"START", "→ Start"},
    {"SELECT", "→ Select"},
};
static const atalho_t EXTRAS_GBA[] = {
    {NULL, "Extras"},
    {"(X)", "Turbo A"},
    {"(Y)", "Turbo B"},
    {"R2", "Segure: acelera"},
    {NULL, "No jogo"},
    {"MENU", "Salva e volta"},
};

static const atalho_t BOTOES_PICO8[] = {
    {NULL, "Miyoo → PICO-8"},
    {"←↑↓→", "→ Direcional"},
    {"(B)", "→ O"},
    {"(A)", "→ X"},
    {"START", "→ Pausa"},
};
static const atalho_t EXTRAS_PICO8[] = {
    {NULL, "No jogo"},
    {"MENU", "Salva e volta"},
};

typedef struct {
    const char *nome; // por extenso, no topo
    const atalho_t *botoes, *extras;
    int n_botoes, n_extras;
} mapa_t;

static const mapa_t MAPAS[NUM_SISTEMAS] = {
    [SIS_GB] = {"Game Boy", BOTOES_GB, EXTRAS_GB, N(BOTOES_GB), N(EXTRAS_GB)},
    [SIS_GBC] = {"Game Boy Color", BOTOES_GBC, EXTRAS_GBC, N(BOTOES_GBC), N(EXTRAS_GBC)},
    [SIS_GBA] = {"Game Boy Advance", BOTOES_GBA, EXTRAS_GBA, N(BOTOES_GBA), N(EXTRAS_GBA)},
    [SIS_PICO8] = {"PICO-8", BOTOES_PICO8, EXTRAS_PICO8, N(BOTOES_PICO8), N(EXTRAS_PICO8)},
};

static bool aberto = false, contando = false;
static sistema_t sistema;
static Uint32 inicio;

const char *nome_do_sistema(sistema_t s) { return MAPAS[s].nome; }

void desenhar_mapa_controles(sistema_t s)
{
    coluna_atalhos(MAPAS[s].botoes, MAPAS[s].n_botoes, CONTROLES_COL1_X);
    coluna_atalhos(MAPAS[s].extras, MAPAS[s].n_extras, CONTROLES_JOGO_COL2_X);
}

void controles_jogo_abrir(sistema_t s, bool contar)
{
    aberto = true;
    contando = contar;
    sistema = s;
    inicio = SDL_GetTicks();
}

bool controles_jogo_aberto(void) { return aberto; }

bool controles_jogo_contando(void) { return aberto && contando; }

cj_resposta_t controles_jogo_tecla(SDLKey k)
{
    if (k == BTN_A || k == BTN_B) {
        aberto = false;
        return k == BTN_A ? CJ_JOGAR : CJ_VOLTAR;
    }
    contando = false;
    return CJ_NADA;
}

bool controles_jogo_esgotou(void)
{
    if (!controles_jogo_contando() || SDL_GetTicks() - inicio < CONTROLES_JOGO_TEMPO)
        return false;
    aberto = false;
    return true;
}

void controles_jogo_desenhar(void)
{
    desenhar_fundo();
    desenhar_topo(MAPAS[sistema].nome, NULL);
    desenhar_mapa_controles(sistema);
    desenhar_acoes("A", "Jogar", COR_ACAO, "B", "Voltar");

    // Contagem: a barra encolhe ate o jogo abrir. Parada, ela some.
    if (contando) {
        Uint32 passou = SDL_GetTicks() - inicio;
        double resta = passou >= CONTROLES_JOGO_TEMPO ? 0 : 1 - (double)passou / CONTROLES_JOGO_TEMPO;
        int x = 320 - CONTROLES_JOGO_BARRA / 2, y = BASE_CY - ESPACO_1 / 2;
        SDL_Rect trilho = {x, y, CONTROLES_JOGO_BARRA, ESPACO_1};
        SDL_Rect cheio = {x, y, (Uint16)(CONTROLES_JOGO_BARRA * resta), ESPACO_1};
        SDL_FillRect(screen, &trilho, mapear(screen, COR_BORDA));
        SDL_FillRect(screen, &cheio, mapear(screen, COR_TEXTO_SECUNDARIO));
    }
}
