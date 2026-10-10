// Teste do remapeamento de controles (entrada.c) sem aparelho: make test.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "entrada.h"
#include "keymap.h"
#include "libretro.h"

static int falhas;

static void confere(const char *nome, bool ok)
{
    printf("%s %s\n", ok ? "ok    " : "FALHOU", nome);
    falhas += !ok;
}

static int16_t core_le(unsigned id) { return entrada_estado(0, RETRO_DEVICE_JOYPAD, 0, id); }
static void aperta(SDLKey k) { entrada_tecla(k, true); }
static void solta(SDLKey k) { entrada_tecla(k, false); }

static void escreve(const char *pasta, const char *nome, const char *texto)
{
    char caminho[600];
    snprintf(caminho, sizeof(caminho), "%s/config/remaps/Teste", pasta);
    char cmd[700];
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s'", caminho);
    if (system(cmd) != 0)
        exit(2);
    snprintf(caminho, sizeof(caminho), "%s/config/remaps/Teste/%s", pasta, nome);
    FILE *f = fopen(caminho, "w");
    if (!f)
        exit(2);
    fputs(texto, f);
    fclose(f);
}

int main(void)
{
    char base[] = "/tmp/teste_entrada_XXXXXX";
    if (!mkdtemp(base))
        return 2;

    // Sem arquivo: cada botao e ele mesmo
    entrada_iniciar(base, "Teste", "jogo");
    aperta(BTN_A);
    confere("sem arquivo: A e A", core_le(RETRO_DEVICE_ID_JOYPAD_A) && !core_le(RETRO_DEVICE_ID_JOYPAD_B));
    solta(BTN_A);

    // Apelidos: dois botoes fisicos no mesmo botao do core
    escreve(base, "Teste.btn",
            "# GBA\ny = b\nx = a\nl2 = l\nr2 = r\n  r3 = none   \nmenu = a\nbotao_errado = a\nb = nada\n");
    entrada_iniciar(base, "Teste", "jogo");
    aperta(BTN_Y);
    confere("y vira B", core_le(RETRO_DEVICE_ID_JOYPAD_B) && !core_le(RETRO_DEVICE_ID_JOYPAD_Y));
    aperta(BTN_B);
    solta(BTN_Y);
    confere("soltar o apelido nao solta o B apertado", core_le(RETRO_DEVICE_ID_JOYPAD_B));
    solta(BTN_B);
    confere("tudo solto", !core_le(RETRO_DEVICE_ID_JOYPAD_B));
    aperta(BTN_X);
    confere("x vira A", core_le(RETRO_DEVICE_ID_JOYPAD_A));
    solta(BTN_X);
    aperta(BTN_L2);
    confere("l2 vira L", core_le(RETRO_DEVICE_ID_JOYPAD_L) && !core_le(RETRO_DEVICE_ID_JOYPAD_L2));
    solta(BTN_L2);
    aperta(BTN_R2);
    aperta(BTN_R1);
    solta(BTN_R2);
    confere("R1 e R2 no mesmo R: soltar um mantem", core_le(RETRO_DEVICE_ID_JOYPAD_R));
    solta(BTN_R1);
    confere("MENU nao e remapeavel (linha 'menu = a' ignorada)", entrada_tecla(BTN_MENU, true) && !core_le(RETRO_DEVICE_ID_JOYPAD_A));
    entrada_tecla(BTN_MENU, false);
    aperta(BTN_A);
    aperta(BTN_Y);
    int16_t mascara = core_le(RETRO_DEVICE_ID_JOYPAD_MASK);
    confere("mascara de bits = A e B", mascara == ((1 << RETRO_DEVICE_ID_JOYPAD_A) | (1 << RETRO_DEVICE_ID_JOYPAD_B)));
    solta(BTN_A);
    solta(BTN_Y);

    // none desliga o botao
    escreve(base, "Teste.btn", "l = none\nr = none\nl2 = none\nr2 = none\n");
    entrada_iniciar(base, "Teste", "jogo");
    aperta(BTN_L1);
    confere("none desliga o ombro", !core_le(RETRO_DEVICE_ID_JOYPAD_L) && !core_le(RETRO_DEVICE_ID_JOYPAD_MASK));
    solta(BTN_L1);

    // O .btn do jogo vale mais que o do core, e os dois mais que o .rmp
    escreve(base, "Teste.rmp", "input_player1_btn_a = \"-1\"\n");
    escreve(base, "Teste.btn", "x = a\n");
    escreve(base, "jogo.btn", "x = b\n");
    entrada_iniciar(base, "Teste", "jogo");
    aperta(BTN_X);
    confere(".btn do jogo vence o do core", core_le(RETRO_DEVICE_ID_JOYPAD_B) && !core_le(RETRO_DEVICE_ID_JOYPAD_A));
    solta(BTN_X);
    entrada_iniciar(base, "Teste", "outro");
    aperta(BTN_X);
    confere(".btn do core vale sem .btn do jogo", core_le(RETRO_DEVICE_ID_JOYPAD_A));
    aperta(BTN_A);
    confere(".btn presente: o .rmp nao entra (A nao foi desligado)", core_le(RETRO_DEVICE_ID_JOYPAD_A));
    solta(BTN_X);
    solta(BTN_A);

    // Sem nenhum .btn, o .rmp do RA segue valendo
    char cmd[700];
    snprintf(cmd, sizeof(cmd), "rm -f %s/config/remaps/Teste/*.btn", base);
    if (system(cmd) != 0)
        return 2;
    entrada_iniciar(base, "Teste", "outro");
    aperta(BTN_A);
    confere("sem .btn: o .rmp desliga o A", !core_le(RETRO_DEVICE_ID_JOYPAD_A));
    solta(BTN_A);

    snprintf(cmd, sizeof(cmd), "rm -rf %s", base);
    if (system(cmd) != 0)
        return 2;
    printf("%s\n", falhas ? "FALHAS" : "tudo certo");
    return falhas != 0;
}
