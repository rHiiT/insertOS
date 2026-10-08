// Menu rapido (MENU + A). Ver menu_rapido.h e docs/ux/menu-rapido.md.
//
// Desempenho: tres perfis do processador (economia, equilibrado, maximo).
// Os valores de cada um (governor e frequencia maxima) moram so no
// desempenho.sh, que tambem os aplica ao abrir um jogo e ao voltar a
// biblioteca (runtime.sh); a tela grava a escolha e chama o script para
// valer na hora. Escolhas em "<estado>.desempenho", uma por linha:
// "<chave><TAB><perfil>", chave "*" para o perfil geral ou o caminho da ROM
// para um jogo com perfil proprio ("Perfil por jogo", como no SteamOS).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "interface.h"
#include "keymap.h"
#include "menu_rapido.h"
#include "registro_launcher.h"
#include "sistema.h"
#include "wifi.h"

#define DESEMPENHO_SCRIPT "/mnt/SDCARD/.tmp_update/script/desempenho.sh"
#define ESCOLHA_GERAL "*"
#define MR_ACORDAR 500 // ms: na biblioteca, redesenha enquanto o Wi-Fi liga e a bateria muda

typedef enum { PERFIL_ECONOMIA,
               PERFIL_EQUILIBRADO,
               PERFIL_MAXIMO,
               NUM_PERFIS } perfil_t;
static const char *PERFIL_CHAVE[NUM_PERFIS] = {"economia", "equilibrado", "maximo"};
static const char *PERFIL_ROTULO[NUM_PERFIS] = {"Economia", "Equilibrado", "Máximo"};
#define PERFIL_PADRAO PERFIL_EQUILIBRADO // o que o Onion ja fazia: ondemand ate o maximo de fabrica

typedef enum { MR_DESEMPENHO,
               MR_POR_JOGO,
               MR_BRILHO,
               MR_VOLUME,
               MR_BORDAS,
               MR_WIFI,
               MR_AJUSTES_RA,
               NUM_ITENS } item_mr_t;

static bool aberto, no_jogo, menu_segurado;
static item_mr_t itens[NUM_ITENS];
static int num_itens, sel;
static char arq_estado[MAX_CAMINHO], arq_desempenho[MAX_CAMINHO + 16], rom[MAX_CAMINHO];
static int brilho, volume;
static perfil_t perfil_geral, perfil_jogo;
static bool por_jogo; // o jogo tem perfil proprio
static bool carregando;
static Uint32 carga_lida;
static SDL_TimerID timer;
static long long aberto_desde; // registro de uso: quanto tempo ficou aberto

// ------------------------------------------------------------ desempenho

// Perfil gravado para `chave`, ou -1 se nao ha (ou se a linha e invalida).
static int ler_escolha(const char *chave)
{
    FILE *f = fopen(arq_desempenho, "r");
    if (!f)
        return -1;
    char linha[MAX_CAMINHO + 32];
    size_t n = strlen(chave);
    int achado = -1;
    while (fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        if (strncmp(linha, chave, n) != 0 || linha[n] != '\t')
            continue;
        for (int p = 0; p < NUM_PERFIS; p++)
            if (strcmp(linha + n + 1, PERFIL_CHAVE[p]) == 0)
                achado = p;
    }
    fclose(f);
    return achado;
}

// Troca (perfil >= 0) ou apaga (perfil < 0) a linha de `chave`. Arquivo
// novo inteiro e rename: um desligamento no meio nao deixa o antigo pela metade.
static void gravar_escolha(const char *chave, int perfil)
{
    char tmp[sizeof(arq_desempenho) + 8];
    snprintf(tmp, sizeof(tmp), "%s.novo", arq_desempenho);
    FILE *ent = fopen(arq_desempenho, "r"), *sai = fopen(tmp, "w");
    if (!sai) {
        if (ent)
            fclose(ent);
        return;
    }
    char linha[MAX_CAMINHO + 32];
    size_t n = strlen(chave);
    while (ent && fgets(linha, sizeof(linha), ent)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        if (!linha[0] || (strncmp(linha, chave, n) == 0 && linha[n] == '\t'))
            continue;
        fprintf(sai, "%s\n", linha);
    }
    if (ent)
        fclose(ent);
    if (perfil >= 0)
        fprintf(sai, "%s\t%s\n", chave, PERFIL_CHAVE[perfil]);
    if (fclose(sai) == 0)
        rename(tmp, arq_desempenho);
    else
        remove(tmp);
}

// Aplica no processador agora. INSERT_DESEMPENHO troca o script (simulador,
// com INSERT_CPUFREQ numa pasta falsa); sem o script, nada acontece.
static void aplicar_perfil(perfil_t p)
{
    const char *script = getenv("INSERT_DESEMPENHO");
    if (!script)
        script = DESEMPENHO_SCRIPT;
    if (access(script, R_OK) != 0)
        return;
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/bin/sh", "sh", script, "perfil", PERFIL_CHAVE[p], (char *)NULL);
        _exit(127);
    }
    if (pid > 0)
        waitpid(pid, NULL, 0); // so escreve dois arquivos do cpufreq
}

static perfil_t perfil_atual(void) { return por_jogo ? perfil_jogo : perfil_geral; }

static void mudar_perfil(int dir, bool circular)
{
    int p = (int)perfil_atual() + dir;
    if (circular)
        p = (p + NUM_PERFIS) % NUM_PERFIS;
    if (p < 0 || p >= NUM_PERFIS || p == (int)perfil_atual())
        return;
    if (por_jogo) {
        perfil_jogo = p;
        gravar_escolha(rom, p);
    }
    else {
        perfil_geral = p;
        gravar_escolha(ESCOLHA_GERAL, p);
    }
    aplicar_perfil(p);
}

// Perfil por jogo: ligar copia o perfil geral para o jogo (nada muda ate a
// pessoa escolher outro); desligar apaga o do jogo e volta ao geral.
static void alternar_por_jogo(void)
{
    por_jogo = !por_jogo;
    if (por_jogo) {
        perfil_jogo = perfil_geral;
        gravar_escolha(rom, perfil_jogo);
    }
    else {
        gravar_escolha(rom, -1);
        aplicar_perfil(perfil_geral);
    }
}

// ----------------------------------------------------------------- bordas

// No jogo, o launcher (que grava o estado) nao esta aberto: a troca vai
// direto para a linha "bordas" do estado, sem mexer nas outras.
static void gravar_bordas(void)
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
        if (strncmp(linha, "bordas\t", 7) == 0) {
            if (gravou)
                continue;
            snprintf(linha, sizeof(linha), "bordas\t%s\n", bordas_desfoque ? "desfoque" : "pretas");
            gravou = true;
        }
        fputs(linha, sai);
    }
    if (ent)
        fclose(ent);
    if (!gravou)
        fprintf(sai, "bordas\t%s\n", bordas_desfoque ? "desfoque" : "pretas");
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
    snprintf(arq_desempenho, sizeof(arq_desempenho), "%s.desempenho", arq_estado);
    snprintf(rom, sizeof(rom), "%s", caminho_rom ? caminho_rom : "");
    no_jogo = jogo;
    menu_segurado = true; // quem abre e o MENU + A

    int p = arq_estado[0] ? ler_escolha(ESCOLHA_GERAL) : -1;
    perfil_geral = p >= 0 ? p : PERFIL_PADRAO;
    p = rom[0] ? ler_escolha(rom) : -1;
    por_jogo = p >= 0;
    perfil_jogo = por_jogo ? (perfil_t)p : perfil_geral;
    sistema_ler(&brilho, &volume);
    carregando = sistema_carregando();
    carga_lida = SDL_GetTicks();

    // Itens: o perfil por jogo so com um jogo aberto; os ajustes do RetroArch
    // (o antigo MENU + A da biblioteca) so na biblioteca, por ultimo e discretos
    num_itens = 0;
    itens[num_itens++] = MR_DESEMPENHO;
    if (no_jogo && rom[0])
        itens[num_itens++] = MR_POR_JOGO;
    itens[num_itens++] = MR_BRILHO;
    itens[num_itens++] = MR_VOLUME;
    itens[num_itens++] = MR_BORDAS;
    itens[num_itens++] = MR_WIFI;
    if (!no_jogo)
        itens[num_itens++] = MR_AJUSTES_RA;
    sel = 0;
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
    if (aberto) // como ficou ao fechar; o perfil aplicado o desempenho.sh tambem registra
        registro_resultado(REG_LAUNCHER, "menu_rapido", NULL, registro_fim(aberto_desde),
                           "no_jogo=%d perfil=%s por_jogo=%d brilho=%d volume=%d bordas_desfoque=%d", no_jogo,
                           PERFIL_CHAVE[perfil_atual()], por_jogo, brilho, volume, bordas_desfoque);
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

// Esquerda/direita (dir = -1/+1) ou A (dir = 0: alterna, ou o proximo perfil em volta)
static void ajustar(item_mr_t it, int dir)
{
    switch (it) {
    case MR_DESEMPENHO:
        mudar_perfil(dir ? dir : 1, dir == 0);
        break;
    case MR_POR_JOGO:
        alternar_por_jogo();
        break;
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
    case MR_BORDAS:
        bordas_desfoque = !bordas_desfoque;
        if (no_jogo)
            gravar_bordas(); // na biblioteca o launcher grava o estado ao sair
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
    case MR_DESEMPENHO:
        desenhar_icone(IC_DESEMPENHO, xi + 12, c1, COR_TEXTO);
        texto(fonte_body, "Desempenho", COR_TEXTO, xl, c1, false);
        if (no_jogo && rom[0]) {
            const char *alcance = por_jogo ? "Este jogo" : "Geral";
            texto(fonte_body, alcance, COR_TEXTO_SECUNDARIO, xr - largura_texto(fonte_body, alcance), c1, false);
        }
        escolha(PERFIL_ROTULO[perfil_atual()], xl, c2, focado);
        return;
    case MR_POR_JOGO:
        desenhar_icone(IC_CONTROLE, xi + 12, c1, COR_TEXTO);
        texto(fonte_body, "Perfil por jogo", COR_TEXTO, xl, c1, false);
        escolha(por_jogo ? "Sim" : "Não", xl, c2, focado);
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
    case MR_BORDAS:
        desenhar_icone(IC_BORDAS, xi + 12, c1, COR_TEXTO);
        // No jogo o rotulo curto da lugar ao aviso: o RetroArch so le o fundo ao abrir o jogo
        texto(fonte_body, no_jogo ? "Bordas" : "Bordas do jogo", COR_TEXTO, xl, c1, false);
        if (no_jogo)
            texto(fonte_body, "Ao reabrir", COR_TEXTO_SECUNDARIO, xr - largura_texto(fonte_body, "Ao reabrir"), c1, false);
        escolha(bordas_desfoque ? "Desfoque" : "Pretas", xl, c2, focado);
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
