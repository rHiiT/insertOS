// Menu rapido (MENU + A). Ver menu_rapido.h e docs/ux/menu-rapido.md.
//
// O processador fica sempre no perfil de economia (desempenho.sh, aplicado
// pelo runtime.sh ao abrir um jogo e ao voltar a biblioteca): sem escolha aqui.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "interface.h"
#include "keymap.h"
#include "menu_rapido.h"
#include "registro_launcher.h"
#include "sistema.h"
#include "wifi.h"

#define MR_ACORDAR 500 // ms: na biblioteca, redesenha enquanto o Wi-Fi liga e a bateria muda

typedef enum { MR_BRILHO,
               MR_VOLUME,
               MR_IMAGEM,
               MR_WIFI,
               MR_AJUSTES_RA,
               NUM_ITENS } item_mr_t;

static bool aberto, no_jogo, menu_segurado;
static bool dica_aberta; // X no item Imagem do jogo (so no jogo): por que a troca vale ao reabrir
static item_mr_t itens[NUM_ITENS];
static int num_itens, sel;
static char arq_estado[MAX_CAMINHO];
static int brilho, volume;
static bool carregando;
static Uint32 carga_lida;
static SDL_TimerID timer;
static long long aberto_desde; // registro de uso: quanto tempo ficou aberto

// ----------------------------------------------------------------- imagem

// No jogo, o launcher (que grava o estado) nao esta aberto: a troca vai
// direto para a linha "imagem" do estado, sem mexer nas outras.
static void gravar_imagem(void)
{
    char tmp[sizeof(arq_estado) + 8], linha[MAX_CAMINHO + 16];
    snprintf(tmp, sizeof(tmp), "%s.novo", arq_estado);
    FILE *ent = fopen(arq_estado, "r"), *sai = fopen(tmp, "w");
    if (!sai) {
        if (ent)
            fclose(ent);
        return;
    }
    bool gravou = false;
    while (ent && fgets(linha, sizeof(linha), ent)) {
        if (strncmp(linha, "imagem\t", 7) == 0) {
            if (gravou)
                continue;
            snprintf(linha, sizeof(linha), "imagem\t%s\n", imagem_cheia ? "cheia" : "pixel");
            gravou = true;
        }
        fputs(linha, sai);
    }
    if (ent)
        fclose(ent);
    if (!gravou)
        fprintf(sai, "imagem\t%s\n", imagem_cheia ? "cheia" : "pixel");
    if (fclose(sai) == 0)
        rename(tmp, arq_estado);
    else
        remove(tmp);
}

// ------------------------------------------------------------------ tela

static Uint32 acordar(Uint32 intervalo, void *param)
{
    (void)param;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
    return intervalo;
}

void menu_rapido_abrir(const char *estado, bool jogo, const char *caminho_rom)
{
    snprintf(arq_estado, sizeof(arq_estado), "%s", estado ? estado : "");
    (void)caminho_rom; // sem perfil por jogo, o menu nao precisa saber qual e o jogo
    no_jogo = jogo;
    menu_segurado = true; // quem abre e o MENU + A

    sistema_ler(&brilho, &volume);
    carregando = sistema_carregando();
    carga_lida = SDL_GetTicks();

    // Itens: os ajustes do RetroArch (o antigo MENU + A da biblioteca) so na
    // biblioteca, por ultimo e discretos
    num_itens = 0;
    itens[num_itens++] = MR_BRILHO;
    itens[num_itens++] = MR_VOLUME;
    itens[num_itens++] = MR_IMAGEM;
    itens[num_itens++] = MR_WIFI;
    if (!no_jogo)
        itens[num_itens++] = MR_AJUSTES_RA;
    sel = 0;
    dica_aberta = false;
    aberto = true;
    aberto_desde = registro_inicio();
    // Na biblioteca o launcher dorme ate um evento: o temporizador mantem a
    // bateria e o "Ligando..." do Wi-Fi andando. No jogo nao ha SDL_Init (o
    // laco do modo_menu_rapido redesenha sozinho).
    if (!no_jogo)
        timer = SDL_AddTimer(MR_ACORDAR, acordar, NULL);
}

bool menu_rapido_aberto(void) { return aberto; }

void menu_rapido_fechar(void)
{
    if (aberto) // como ficou ao fechar
        registro_resultado(REG_LAUNCHER, "menu_rapido", NULL, registro_fim(aberto_desde),
                           "no_jogo=%d brilho=%d volume=%d imagem_cheia=%d", no_jogo, brilho, volume,
                           imagem_cheia);
    if (timer) {
        SDL_RemoveTimer(timer);
        timer = NULL;
    }
    aberto = false;
}

void menu_rapido_menu(bool apertado) { menu_segurado = apertado; }

void menu_rapido_volume(int passo)
{
    volume += passo;
    volume = volume < 0 ? 0 : volume > SISTEMA_VOLUME_MAX ? SISTEMA_VOLUME_MAX
                                                          : volume;
    sistema_volume(volume, !no_jogo); // no jogo o keymon aplica ao fechar (o som fica mudo com o menu)
    for (int i = 0; i < num_itens; i++)
        if (itens[i] == MR_VOLUME)
            sel = i; // o painel mostra o que o botao mudou
}

// Esquerda/direita (dir = -1/+1) ou A (dir = 0: alterna)
static void ajustar(item_mr_t it, int dir)
{
    switch (it) {
    case MR_BRILHO:
        if (dir && brilho + dir >= 0 && brilho + dir <= SISTEMA_BRILHO_MAX) {
            brilho += dir;
            sistema_brilho(brilho);
        }
        break;
    case MR_VOLUME:
        if (dir && volume + dir >= 0 && volume + dir <= SISTEMA_VOLUME_MAX)
            menu_rapido_volume(dir);
        break;
    case MR_IMAGEM:
        imagem_cheia = !imagem_cheia;
        if (no_jogo)
            gravar_imagem(); // na biblioteca o launcher grava o estado ao sair
        break;
    case MR_WIFI: {
        bool ligado, mudando;
        wifi_rapido(&ligado, &mudando);
        if (!mudando)
            wifi_alternar();
        break;
    }
    default:
        break;
    }
}

mr_resultado_t menu_rapido_tecla(SDLKey k)
{
    if (!aberto)
        return MR_FECHOU;
    if (menu_segurado) { // MENU + A fecha; os outros combos do MENU nao valem aqui
        if (k != BTN_A)
            return MR_SEGUE;
        menu_rapido_fechar();
        return MR_FECHOU;
    }
    item_mr_t it = itens[sel];
    if (dica_aberta) { // B, A e X fecham so o aviso, nao o painel
        if (k == BTN_B || k == BTN_A || k == BTN_X)
            dica_aberta = false;
        return MR_SEGUE;
    }
    if (k == BTN_X && it == MR_IMAGEM && no_jogo) {
        dica_aberta = true;
        return MR_SEGUE;
    }
    if (k == BTN_B) {
        menu_rapido_fechar();
        return MR_FECHOU;
    }
    if (k == BTN_UP && sel > 0)
        sel--;
    else if (k == BTN_DOWN && sel < num_itens - 1)
        sel++;
    else if ((k == BTN_LEFT || k == BTN_RIGHT) && it != MR_AJUSTES_RA)
        ajustar(it, k == BTN_LEFT ? -1 : 1);
    else if (k == BTN_A && it == MR_AJUSTES_RA) {
        menu_rapido_fechar();
        return MR_RETROARCH;
    }
    else if (k == BTN_A && it != MR_BRILHO && it != MR_VOLUME)
        ajustar(it, 0);
    return MR_SEGUE;
}

// ---------------------------------------------------------------- desenho

#define MR_X (640 - MR_LARGURA)

// O que fica atras do painel escurece pela metade (deslocar um bit e o mais
// barato no ARM; uma vez por quadro, e so ha quadro quando algo muda)
static void escurecer_atras(void)
{
    SDL_LockSurface(screen);
    for (int y = 0; y < screen->h; y++) {
        Uint32 *px = (Uint32 *)((Uint8 *)screen->pixels + y * screen->pitch);
        for (int x = 0; x < MR_X; x++)
            px[x] = (px[x] >> 1) & 0x7F7F7F; // cada canal de 8 bits pela metade
    }
    SDL_UnlockSurface(screen);
}

static void barra(int x, int cy, int w, int valor, int max)
{
    int gap = MR_BARRA_ESPACO;
    for (int i = 0; i < max; i++) {
        int x0 = x + i * (w + gap) / max, x1 = x + (i + 1) * (w + gap) / max - gap;
        SDL_Rect r = {x0, cy - MR_BARRA_ALTURA / 2, x1 - x0, MR_BARRA_ALTURA};
        SDL_FillRect(screen, &r, mapear(screen, i < valor ? COR_ACAO : COR_TEXTO_DESABILITADO));
    }
}

// "< Valor >" na segunda linha: as setas dizem que esquerda/direita mudam
static void escolha(const char *v, int x, int cy, bool focado)
{
    char s[64];
    snprintf(s, sizeof(s), "< %s >", v);
    texto(fonte_body, s, focado ? COR_TEXTO : COR_TEXTO_SECUNDARIO, x, cy, false);
}

static void desenhar_topo_painel(void)
{
    // Bateria: icone, numero e "Carregando" na tomada. Sem estimativa de tempo:
    // o console so sabe a porcentagem (ver docs/ux/menu-rapido.md). Sem
    // relogio: a biblioteca ja mostra a hora, e o jogo nao precisa dela
    if (SDL_GetTicks() - carga_lida >= MR_CARGA_RELEITURA) {
        carregando = sistema_carregando();
        carga_lida = SDL_GetTicks();
    }
    int x = MR_X + ESPACO_2 + PILULA_PADDING;
    int nivel = ler_bateria();
    if (nivel >= 0) {
        bool alerta = nivel < BATERIA_ALERTA && !carregando;
        icone_t ic = carregando    ? IC_BATERIA_CARREGANDO
                     : alerta      ? IC_BATERIA_ALERTA
                     : nivel >= 70 ? IC_BATERIA_CHEIA
                     : nivel >= 30 ? IC_BATERIA_MEDIA
                                   : IC_BATERIA_BAIXA;
        Uint32 cor = alerta ? COR_PERIGO : COR_TEXTO;
        char pct[16];
        snprintf(pct, sizeof(pct), "%d%%", nivel);
        desenhar_icone(ic, x + 12, TOPO_CY, cor);
        texto(fonte_body, pct, cor, x + 24 + ESPACO_2, TOPO_CY, false);
        if (carregando)
            texto(fonte_body, "Carregando", COR_TEXTO_SECUNDARIO,
                  x + 24 + ESPACO_2 + largura_texto(fonte_body, pct) + ESPACO_4, TOPO_CY, false);
    }
}

static void desenhar_item(item_mr_t it, int y, bool focado)
{
    int x0 = MR_X + ESPACO_2, w = 640 - ESPACO_2 - x0;
    int h = it == MR_AJUSTES_RA ? MR_ITEM_CURTO : MR_ITEM;
    if (focado)
        faixa_foco(x0, y, w, h);
    int xi = x0 + PILULA_PADDING, xl = xi + 24 + ESPACO_2, xr = x0 + w - PILULA_PADDING;
    int c1 = y + MR_LINHA1, c2 = y + MR_LINHA2;
    char v[32];

    switch (it) {
    case MR_AJUSTES_RA: // discreto: sem icone, texto secundario, como um link no rodape
        texto(fonte_body, "Ajustes do RetroArch", focado ? COR_TEXTO : COR_TEXTO_SECUNDARIO, xi, y + h / 2, false);
        texto(fonte_body, ">", focado ? COR_TEXTO : COR_TEXTO_SECUNDARIO, xr - largura_texto(fonte_body, ">"), y + h / 2,
              false);
        return;
    case MR_BRILHO:
    case MR_VOLUME: {
        bool b = it == MR_BRILHO;
        desenhar_icone(b ? IC_SOL : IC_VOLUME, xi + 12, c1, COR_TEXTO);
        texto(fonte_body, b ? "Brilho" : "Volume", COR_TEXTO, xl, c1, false);
        snprintf(v, sizeof(v), "%d", b ? brilho : volume);
        texto(fonte_body, v, focado ? COR_TEXTO : COR_TEXTO_SECUNDARIO, xr - largura_texto(fonte_body, v), c1, false);
        barra(xl, c2, xr - xl, b ? brilho : volume, b ? SISTEMA_BRILHO_MAX : SISTEMA_VOLUME_MAX);
        return;
    }
    case MR_IMAGEM:
        desenhar_icone(IC_BORDAS, xi + 12, c1, COR_TEXTO);
        texto(fonte_body, "Imagem do jogo", COR_TEXTO, xl, c1, false);
        if (no_jogo) { // o RetroArch so le o fundo ao abrir o jogo: o icone avisa e X explica
            desenhar_icone(IC_SOBRE, xr - 12, c1, focado ? COR_TEXTO : COR_TEXTO_SECUNDARIO);
            if (focado)
                botao_redondo(xr - 24 - ESPACO_2 - BOTAO_TAM, c1, "X", COR_TEXTO, COR_SUPERFICIE);
        }
        escolha(imagem_cheia ? "Tela cheia" : "Pixel perfect", xl, c2, focado);
        return;
    case MR_WIFI: {
        bool ligado, mudando;
        wifi_rapido(&ligado, &mudando);
        desenhar_icone(ligado ? IC_WIFI : IC_WIFI_DESLIGADO, xi + 12, c1, COR_TEXTO);
        texto(fonte_body, "Wi-Fi", COR_TEXTO, xl, c1, false);
        if (mudando)
            texto_cortado(fonte_body, ligado ? "Ligando..." : "Desligando...", COR_TEXTO_SECUNDARIO, xl, c2, xr - xl, false);
        else
            escolha(ligado ? "Ligado" : "Desligado", xl, c2, focado);
        if (ligado && !mudando && wifi_conectado()) { // nome da rede na linha do rotulo
            char rede[48];
            wifi_resumo(rede, sizeof(rede));
            int x_rede = xl + largura_texto(fonte_body, "Wi-Fi") + ESPACO_4;
            int w_rede = largura_texto(fonte_body, rede) < xr - x_rede ? largura_texto(fonte_body, rede) : xr - x_rede;
            texto_cortado(fonte_body, rede, COR_TEXTO_SECUNDARIO, xr - w_rede, c1, w_rede, false);
        }
        return;
    }
    default:
        return;
    }
}

// Aviso por cima do painel (X no item Imagem do jogo, no jogo)
static void desenhar_dica(void)
{
    // Apaga os itens (e a faixa de foco) e desenha o aviso no lugar deles
    SDL_Rect fundo = {MR_X + BORDA, MR_TOPO - ESPACO_2, MR_LARGURA - BORDA, BASE_CY - MR_TOPO - 30};
    SDL_FillRect(screen, &fundo, mapear(screen, COR_SUPERFICIE));
    int x = MR_X + ESPACO_2 + PILULA_PADDING, w = MR_LARGURA - 2 * (ESPACO_2 + PILULA_PADDING);
    int y = MR_TOPO + MR_ITEM, h = 160;
    pilula(x, y, w, h, 0);
    desenhar_icone(IC_SOBRE, x + 12 + ESPACO_2, y + 24, COR_TEXTO);
    texto(fonte_body, "Imagem do jogo", COR_TEXTO, x + 24 + 2 * ESPACO_2 + 8, y + 24, false);
    static const char *CORPO = "O jogo lê a imagem só quando abre. A escolha vale na próxima vez que você abrir o jogo.";
    char linhas[6][MAX_NOME];
    int n = quebrar(fonte_body, CORPO, w - 2 * PILULA_PADDING, linhas, 6);
    for (int i = 0; i < n; i++)
        texto(fonte_body, linhas[i], COR_TEXTO_SECUNDARIO, x + PILULA_PADDING, y + 60 + i * TIPO_BODY, false);
    item_t fechar[] = {{IT_BOTAO, "B", 0, 0}, {IT_TEXTO, "Fechar", 0, 0}};
    chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, fechar, 2);
}

void menu_rapido_desenhar(void)
{
    if (!aberto)
        return;
    escurecer_atras();
    // Painel: superficie com a borda do tema do lado de dentro da tela
    SDL_Rect borda = {MR_X, 0, BORDA, 480}, painel = {MR_X + BORDA, 0, MR_LARGURA - BORDA, 480};
    SDL_FillRect(screen, &borda, mapear(screen, COR_BORDA));
    SDL_FillRect(screen, &painel, mapear(screen, COR_SUPERFICIE));

    desenhar_topo_painel();
    int y = MR_TOPO;
    for (int i = 0; i < num_itens; i++) {
        desenhar_item(itens[i], y, i == sel);
        y += (itens[i] == MR_AJUSTES_RA ? MR_ITEM_CURTO : MR_ITEM) + ESPACO_1;
    }

    if (dica_aberta) {
        desenhar_dica();
        return;
    }
    // Acoes: o que o item em foco faz e fechar
    item_mr_t it = itens[sel];
    int x = MR_X + ESPACO_2;
    if (it == MR_AJUSTES_RA) {
        item_t abrir[] = {{IT_BOTAO, "A", 0, 0}, {IT_TEXTO, "Abrir", 0, 0}};
        chip(x, BASE_CY, ANCORA_ESQ, COR_ACAO, abrir, 2);
    }
    else {
        item_t ajustar_dica[] = {{IT_TEXTO, "←→", 0, 0}, {IT_TEXTO, "Ajustar", 0, 0}};
        chip(x, BASE_CY, ANCORA_ESQ, 0, ajustar_dica, 2);
    }
    item_t fechar[] = {{IT_BOTAO, "B", 0, 0}, {IT_TEXTO, "Fechar", 0, 0}};
    chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, fechar, 2);
}
