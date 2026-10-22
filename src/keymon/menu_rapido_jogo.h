#ifndef KEYMON_MENU_RAPIDO_JOGO_H__
#define KEYMON_MENU_RAPIDO_JOGO_H__

// Menu rapido no jogo (docs/ux/menu-rapido.md): MENU + A abre o painel de
// brilho, volume, imagem do jogo e Wi-Fi por cima do jogo.
//
// Como a tela de atalhos (atalhos_jogo.h), o jogo fica pausado (PAUSE pela
// rede: o som para) e parado (SIGSTOP: ninguem troca o buffer de video por
// baixo do painel), o som fica mudo e a tela do jogo (todos os buffers do
// /dev/fb0) fica guardada e volta igual ao fechar, antes de o RetroArch
// continuar. A diferenca: quem desenha e o launcher, num modo proprio
// (`insertLauncher --menu-rapido ... --fb /dev/fb0`), direto no fb, sem
// iniciar o video do SDL (o mesmo caminho do infoPanel e do bootScreen do
// Onion: nada de MI_GFX/MI_SYS num segundo processo).
//
// O controle segue preso no keymon (EVIOCGRAB, feito pelo MENU apertado):
// cada evento vai para o painel pela entrada padrao dele, como uma linha
// "<codigo> <valor>". Assim nada chega ao jogo parado (ele leria tudo de uma
// vez ao voltar) e o keymon continua vendo o MENU (o soltar dele nao vira o
// "salva e volta"). POWER fecha o painel.

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "system/display.h"
#include "system/osd.h"
#include "system/settings.h"
#include "system/volume.h"
#include "utils/msleep.h"
#include "utils/process.h"
#include "utils/retroarch_cmd.h"

#include "./atalhos_jogo.h"
#include "./input_fd.h"

#ifndef MENU_RAPIDO_BIN // o teste no PC aponta para outro lugar
#define MENU_RAPIDO_BIN "/mnt/SDCARD/.tmp_update/bin/insertLauncher"
#define MENU_RAPIDO_RES "/mnt/SDCARD/.tmp_update/res"
#define MENU_RAPIDO_ESTADO "/mnt/SDCARD/.tmp_update/config/insertLauncher.state"
#endif
#define MENU_RAPIDO_FONTE MENU_RAPIDO_RES "/fonts/DepartureMono-Regular.otf"
// Sons do painel, em teste (docs/ux/sons.md): so com este arquivo o jogo pausado nao e calado e o painel toca
#define MENU_RAPIDO_SOM_MARCA "/mnt/SDCARD/.tmp_update/config/.somMenuRapido"
#define SOM_LIBPADSP "/mnt/SDCARD/miyoo/lib/libpadsp.so"
#define MENU_RAPIDO_ESPERA_MS 100 // entre olhadas no painel enquanto nenhum botao chega
#define MENU_RAPIDO_FIM_MS 2000   // o painel tem isso para sair sozinho; depois, SIGKILL

// Espera o painel sair ate `ms`; depois encerra a forca.
static void _menu_rapido_esperar(pid_t pid, int ms)
{
    for (int t = 0; t < ms; t += 50) {
        if (waitpid(pid, NULL, WNOHANG) != 0)
            return;
        msleep(50);
    }
    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
}

// Abre o painel e so volta quando ele fecha. Devolve se o MENU ainda esta
// apertado: o soltar dele chega depois, no laco do keymon, como fim de combo.
// Sem RetroArch ou com um fb fora do comum, nada acontece (true: o MENU segue).
// Sons do sistema que nao tem o launcher aberto (suspender e acordar aqui; boot e desligar no runtime.sh):
// o launcher no modo --som, com o libpadsp no LD_PRELOAD. Com `esperar`, bloqueia no maximo `espera_ms`
// ate o dispositivo abrir mais a duracao do som; sem, vai para segundo plano. Respeita Ajustes > Sons.
static void tocar_som(const char *nome, bool esperar, int espera_ms)
{
    if (access(MENU_RAPIDO_BIN, X_OK) != 0)
        return;
    char cmd[640];
    snprintf(cmd, sizeof(cmd),
             "LD_PRELOAD=" SOM_LIBPADSP " " MENU_RAPIDO_BIN " --som %s " MENU_RAPIDO_RES " " MENU_RAPIDO_ESTADO
             " %d > /dev/null 2>&1%s",
             nome, espera_ms, esperar ? "" : " &");
    system(cmd);
}

bool menu_rapido_jogo(void)
{
    pid_t ra = jogo_pid(); // RetroArch ou insertMotor (SIGSTOP/SIGCONT valem nos dois)
    if (!ra || !g_display.fb_addr)
        return true;

    struct fb_var_screeninfo *v = &g_display.vinfo;
    ioctl(fb_fd, FBIOGET_VSCREENINFO, v);
    size_t tam = (size_t)g_display.finfo.line_length * v->yres_virtual;
    uint8_t *salvo = NULL;
    if (v->bits_per_pixel != 32 || g_display.finfo.line_length != v->xres * 4 || tam > (size_t)g_display.fb_size ||
        !(salvo = malloc(tam)))
        return true;
    int cano[2];
    if (pipe(cano) != 0) {
        free(salvo);
        return true;
    }

    int t_abrir = getMilliseconds();
    bool motor = process_searchpid("insertMotor") == ra;
    osd_hideBar(); // a barra de volume/brilho devolve o pedaco dela antes de guardarmos a tela
    if (!motor) {  // o RetroArch pausa pela rede e precisa de um instante; o motor para direto com o SIGSTOP
        retroarch_pause();
        msleep(ATALHOS_PAUSA_MS);
    }
    // O jogo pausado fica mudo; com o arquivo de teste o painel toca os sons da interface por cima dele
    bool som_painel = access(MENU_RAPIDO_SOM_MARCA, F_OK) == 0;
    kill(ra, SIGSTOP);
    if (!som_painel)
        setVolume(0);
    memcpy(salvo, g_display.fb_addr, tam);
    print_debug("Menu rapido: aberto");

    int t_pausado = getMilliseconds();
    fflush(NULL);
    pid_t painel = fork();
    if (painel == 0) {
        dup2(cano[0], STDIN_FILENO);
        close(cano[0]);
        close(cano[1]);
        close(input_fd); // a trava do controle fica so com o keymon
        if (som_painel) {
            setenv("LD_PRELOAD", SOM_LIBPADSP, 1); // o launcher tira a variavel do ambiente ao abrir
            setenv("INSERT_SOM_MR", "1", 1);
        }
        execl(MENU_RAPIDO_BIN, "insertLauncher", "--menu-rapido", MENU_RAPIDO_RES, MENU_RAPIDO_FONTE,
              MENU_RAPIDO_ESTADO, "--fb", "/dev/fb0", (char *)NULL);
        _exit(127);
    }
    close(cano[0]);
    // Escrever no cano de um painel que ja saiu nao pode derrubar o keymon
    void (*sigpipe)(int) = signal(SIGPIPE, SIG_IGN);

    bool menu = true; // foi o MENU + A que abriu
    while (painel > 0) {
        if (waitpid(painel, NULL, WNOHANG) == painel) {
            painel = 0; // fechou (B, MENU + A) ou caiu
            break;
        }
        if (poll(fds, 1, MENU_RAPIDO_ESPERA_MS) <= 0 || !keyinput_isValid())
            continue;
        if (ev.code == HW_BTN_MENU && ev.value != REPEAT)
            menu = ev.value == PRESSED;
        char linha[32];
        int n = snprintf(linha, sizeof(linha), "%d %d\n", ev.code, ev.value);
        if (write(cano[1], linha, n) != n)
            continue; // o painel saiu: o waitpid acima percebe
        if (ev.code == HW_BTN_POWER && ev.value == PRESSED) {
            print_debug("Menu rapido: POWER");
            break;
        }
    }
    close(cano[1]); // fim da entrada: o painel fecha se ainda estiver aberto
    if (painel > 0)
        _menu_rapido_esperar(painel, MENU_RAPIDO_FIM_MS);
    signal(SIGPIPE, sigpipe);

    // A tela do jogo volta antes de ele seguir. Se o RetroArch ja saiu (ex.:
    // bateria no fim), nao escreve no fb.
    if (kill(ra, 0) == 0) {
        memcpy(g_display.fb_addr, salvo, tam);
        kill(ra, SIGCONT);
        if (!motor)
            retroarch_unpause();
    }
    registro_evento("keymon", "menu_rapido_jogo", "motor=%d pausar_ms=%d painel_ms=%d", motor,
                    t_pausado - t_abrir, getMilliseconds() - t_pausado);
    free(salvo);
    settings_load(); // brilho e volume que o painel gravou no system.json
    setVolume(settings.mute ? 0 : settings.volume);
    print_debug("Menu rapido: fechado");
    return menu;
}

#endif // KEYMON_MENU_RAPIDO_JOGO_H__
