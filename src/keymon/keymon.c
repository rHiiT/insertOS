#include <SDL/SDL.h>
#include <SDL/SDL_ttf.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "system/axp.h"
#include "system/battery.h"
#include "system/device_model.h"
#include "system/display.h"
#include "system/keymap_hw.h"
#include "system/osd.h"
#include "system/rumble.h"
#include "system/screenshot.h"
#include "system/settings.h"
#include "system/settings_sync.h"
#include "system/state.h"
#include "system/system.h"
#include "system/system_utils.h"
#include "system/volume.h"
#include "theme/config.h"
#include "theme/render.h"
#include "theme/resources.h"
#include "utils/config.h"
#include "utils/file.h"
#include "utils/flags.h"
#include "utils/log.h"
#include "utils/msleep.h"
#include "utils/process.h"
#include "utils/str.h"

#include "registro/registro.h"

#include "./input_fd.h"
#include "./menuButtonAction.h"
#include "./menu_rapido_jogo.h"

#define FAVORITES_PATH "/mnt/SDCARD/Roms/favourite.json"

// for proc_stat flags
#define PF_KTHREAD 0x00200000

// for suspend / hibernate
#define CHECK_SEC 15   // Interval sec to check hibernate/adc
#define SHUTDOWN_MIN 1 // Minutes to power off after hibernate
#define REPEAT_SEC(val) ((val * 1000 - 250) / 50)
#define PIDMAX 32

uint32_t suspendpid[PIDMAX];

const int KONAMI_CODE[] = {HW_BTN_UP, HW_BTN_UP, HW_BTN_DOWN, HW_BTN_DOWN,
                           HW_BTN_LEFT, HW_BTN_RIGHT, HW_BTN_LEFT, HW_BTN_RIGHT,
                           HW_BTN_B, HW_BTN_A};
const int KONAMI_CODE_LENGTH = sizeof(KONAMI_CODE) / sizeof(KONAMI_CODE[0]);

// Registro de uso (docs/registro.md): onde o sistema estava, e por que
// suspendeu ou desligou (quem chama troca antes; o padrao e o botao)
static const char *reg_estado(void)
{
    // Por nome, nao por posicao: ao sair o MODE_SWITCHER do enum (GameSwitcher removido) a lista
    // por indice ficou deslocada e o jogo aparecia como "switcher" e o launcher como "drastic".
    switch (system_state) {
    case MODE_MAIN_UI:
        return "mainui";
    case MODE_GAME:
        return "jogo";
    case MODE_APPS:
        return "apps";
    case MODE_ADVMENU:
        return "advmenu";
    case MODE_DRASTIC:
        return "drastic";
    case MODE_LAUNCHER:
        return "biblioteca";
    default:
        return "desconhecido";
    }
}

// Bateria para o registro de uso: nivel, tensao (mV) e se esta carregando, lidos do axp_test
// (o mesmo do diagnostico). Gasta um processo curto: so em momentos raros (suspender, acordar, desligar).
// Sem o axp_test, fica so o nivel do batmon. Serve para calcular %/hora jogando, parado e suspenso.
static void reg_bateria(const char *momento)
{
    int nivel = -1, tensao = -1, carregando = -1;
    FILE *p = popen("cd /customer/app && ./axp_test 2> /dev/null", "r");
    if (p) {
        char linha[160] = "";
        if (fgets(linha, sizeof(linha), p)) {
            const char *c = strstr(linha, "\"battery\":");
            if (c)
                nivel = atoi(c + 10);
            c = strstr(linha, "\"voltage\":");
            if (c)
                tensao = atoi(c + 10);
            c = strstr(linha, "\"charging\":");
            if (c)
                carregando = atoi(c + 11);
        }
        pclose(p);
    }
    if (nivel < 0)
        nivel = battery_getPercentage();
    registro_evento("keymon", "bateria", "momento=%s nivel=%d tensao_mv=%d carregando=%d estado=%s", momento, nivel,
                    tensao, carregando, reg_estado());
}
static const char *reg_suspensao = "botao";
static const char *reg_desligar = "botao";

void takeScreenshot(void)
{
    registro_evento("keymon", "atalho", "atalho=screenshot estado=%s", reg_estado());
    super_short_pulse();
    display_setBrightnessRaw(0);
    msleep(10);
    osd_hideBar();
    screenshot_recent();
    settings_setBrightness(settings.brightness, true, false);
}

//
//    Suspend / Kill processes
//        mode: 0:STOP 1:TERM 2:KILL
//
int suspend(uint32_t mode)
{
    DIR *procdp;
    struct dirent *dir;
    char fname[32];
    pid_t suspend_pid = getpid();
    pid_t pid;
    pid_t ppid;
    char state;
    uint32_t flags;
    char comm[128];
    int ret = 0;

    // terminate retroarch before kill
    if (mode == 2) {
        screenshot_system();
        terminate_retroarch();
        terminate_drastic();
    }

    sync();
    procdp = opendir("/proc");

    // Pick active processes to suspend and send SIGSTOP
    // Cond:1. PID is greater than 2(kthreadd) and not myself
    //    2. PPID is greater than 2(kthreadd)
    //    3. state is "R" or "S" or "D"
    //    4. comm is not "(sh)" / "(MainUI)" when AudioFix:OFF
    //    5. flags does not contain PF_KTHREAD (0x200000) (just in case)
    //    6. comm is not "(updater)" "(MainUI)" "(tee)" "(audioserver*" when
    //    kill mode
    if (!mode)
        suspendpid[0] = 0;
    while ((dir = readdir(procdp))) {
        if (dir->d_type == DT_DIR) {
            pid = atoi(dir->d_name);
            if ((pid > 2) && (pid != suspend_pid)) {
                sprintf(fname, "/proc/%d/stat", pid);
                FILE *fp = fopen(fname, "r");
                if (fp) {
                    fscanf(fp, "%*d %127s %c %d %*d %*d %*d %*d %u",
                           (char *)&comm, &state, &ppid, &flags);
                    fclose(fp);
                }
                if ((ppid > 2) &&
                    ((state == 'R') || (state == 'S') || (state == 'D')) &&
                    (strcmp(comm, "(sh)")) && (!(flags & PF_KTHREAD))) {
                    if (mode) {
                        if ((strcmp(comm, "(runtime.sh)")) &&
                            (strcmp(comm, "(updater)")) &&
                            (strcmp(comm, "(MainUI)")) &&
                            (strcmp(comm, "(tee)")) &&
                            (strncmp(comm, "(audioserver", 12)) &&
                            (strcmp(comm, "(batmon)"))) {
                            kill(pid, (mode == 1) ? SIGTERM : SIGKILL);
                            ret++;
                        }
                    }
                    else {
                        if (suspendpid[0] < PIDMAX) {
                            suspendpid[++suspendpid[0]] = pid;
                            kill(pid, SIGSTOP);
                            ret++;
                        }
                    }
                }
            }
        }
    }
    closedir(procdp);

    // reset display when anything killed
    if (mode == 2 && ret)
        display_reset();

    return ret;
}

//
//    Resume
//
void resume(void)
{
    // Send SIGCONT to suspended processes
    if (suspendpid[0]) {
        for (uint32_t i = 1; i <= suspendpid[0]; i++)
            kill(suspendpid[i], SIGCONT);
        suspendpid[0] = 0;
    }
}

//
//    Quit
//
void quit(int exitcode)
{
    atalhos_jogo_fechar(); // o jogo nao pode ficar parado
    display_close();
    if (input_fd > 0)
        close(input_fd);
    system_clock_get();
    system_rtc_set();
    system_clock_save();
    exit(exitcode);
}

//
//    Shutdown
//
void force_shutdown(void)
{
    registro_evento("keymon", "desligar", "motivo=forcado estado=%s", reg_estado());
    registro_sincronizar();
    set_system_shutdown();
    screenshot_system();
    terminate_retroarch();
    terminate_drastic();
    system_clock_get();
    system_clock_save();
    sync();
    system("shutdown");
    while (1)
        pause();
    exit(0);
}

void wait_seconds(int seconds) // "wait" colidia com o de sys/wait.h (menu_rapido_jogo.h)
{
    time_t t = time(NULL);
    while ((time(NULL) - t) < seconds) {
        sleep(1);
    }
}

void showBootScreen(const char *type)
{
    char cmd[256];
    sprintf(cmd, "bootScreen \"%s\" &", type);
    system(cmd);
}

//
//    [onion] deepsleep if MainUI/gameSwitcher/retroarch is running
//
void deepsleep(void)
{
    system_state_update();

    if (system_state == MODE_GAME && !check_autosave()) {
        return;
    }

    registro_evento("keymon", "desligar", "motivo=%s estado=%s", reg_desligar, reg_estado());
    reg_bateria("desligar");
    registro_sincronizar();
    short_pulse();
    set_system_shutdown();

    if (system_state == MODE_MAIN_UI) {
        kill_mainUI();
    }
    else if (system_state == MODE_LAUNCHER) {
        // SIGTERM vira SDL_QUIT: o launcher salva o estado e sai sozinho
        kill(system_state_pid, SIGTERM);
    }
    else if (system_state == MODE_GAME) {
        screenshot_system();
        retroarch_pause();
        showBootScreen("End_Save");
        terminate_retroarch();
    }
    else if (system_state == MODE_ADVMENU) {
        kill(system_state_pid, SIGQUIT);
    }
    else if (system_state == MODE_APPS) {
        remove(CMD_TO_RUN_PATH);
        suspend(1);
    }
    else if (system_state == MODE_DRASTIC) {
        screenshot_system();
        terminate_drastic();
    }

    // Wait 30s before forcing a shutdown
    wait_seconds(30);
    if (!temp_flag_get("shutting_down")) {
        force_shutdown();
    }
}

//
//    Suspend interface
//
void suspend_exec(int timeout)
{
    keyinput_disable();
    long long reg_t0 = registro_inicio();
    const char *reg_acordou = "botao";
    reg_bateria("suspender");

    // pause playActivity
    system("playActivity stop_all");

    if (temp_flag_get("stay_awake")) {
        // stay awake (keep processes running and volume on)
        timeout = -1; // no timeout
    }
    else {
        // suspend processes
        suspend(0);
        setVolume(0);
    }
    rumble(0);
    display_setBrightnessRaw(0);
    display_off();
    system_powersave_on();

    uint32_t repeat_power = 0;
    uint32_t killexit = 0;

    while (1) {
        int ready = poll(fds, 1, timeout);

        if (ready > 0) {
            read(input_fd, &ev, sizeof(ev));
            if ((ev.type != EV_KEY) || (ev.value > REPEAT))
                continue;
            if (ev.code == HW_BTN_POWER) {
                if (ev.value == RELEASED)
                    break;
                else if (ev.value == PRESSED)
                    repeat_power = 0;
                else if (ev.value == REPEAT) {
                    if (++repeat_power >= REPEAT_SEC(5)) {
                        short_pulse();
                        killexit = 1;
                        reg_acordou = "forcado";
                        break;
                    }
                }
            }
            else if (ev.value == RELEASED) {
                if (ev.code == HW_BTN_MENU) {
                    // screenshot
                    reg_acordou = "screenshot";
                    system_powersave_off();
                    display_on();
                    takeScreenshot();
                    break;
                }
            }
        }
        else if (!ready && !battery_isCharging()) {
            // shutdown
            system_powersave_off();
            resume();
            usleep(150000);
            reg_desligar = "inatividade";
            deepsleep();
            reg_desligar = "botao";
        }
    }

    // resume
    system_powersave_off();
    if (killexit) {
        resume();
        usleep(150000);
        suspend(2);
        usleep(400000);
    }
    display_on();
    display_setBrightness(settings.brightness);
    setVolume(settings.mute ? 0 : settings.volume);
    if (!killexit) {
        // resume processes
        resume();
        // resume playActivity
        system("playActivity resume");
    }
    registro_resultado("keymon", "suspenso", NULL, registro_fim(reg_t0), "motivo=%s acordou=%s estado=%s",
                       reg_suspensao, reg_acordou, reg_estado());
    reg_bateria("acordar");

    keyinput_enable();
}

void turnOffScreen(void)
{
    if (settings.sleep_timer == 0) {
        suspend_exec(-1); // no sleep timeout
    }
    else {
        int timeout = (settings.sleep_timer + SHUTDOWN_MIN) * 60000;
        suspend_exec(timeout);
    }
}

static void signal_refresh(int sig)
{
    display_getRenderResolution();
}

//
//    Main
//
int main(void)
{
    // Initialize
    signal(SIGTERM, quit);
    signal(SIGSEGV, quit);
    signal(SIGUSR1, signal_refresh);
    log_setName("keymon");

    getDeviceModel();

    if (DEVICE_ID == MIYOO354) {
        // set hardware poweroff time to 10s
        axp_write(0x36, axp_read(0x36) | 3);
    }

    settings_init();

    // Set Initial Volume / Brightness
    setVolume(settings.mute ? 0 : settings.volume);
    display_setBrightness(settings.brightness);
    printf_debug("Settings loaded. Brightness set to: %d\n",
                 settings.brightness);

    display_init(true);

    // Prepare for Poll button input
    input_fd = open("/dev/input/event0", O_RDONLY);
    memset(&fds, 0, sizeof(fds));
    fds[0].fd = input_fd;
    fds[0].events = POLLIN;

    // Main Loop
    uint32_t repeat_power = 0;
    uint32_t val;
    int konamiCodeIndex = 0;
    bool b_BTN_Not_Menu_Pressed = false;
    bool b_BTN_Menu_Pressed = false;
    bool power_pressed = false;
    bool volUp_active = false;
    bool volDown_active = false;
    bool comboKey_menu = false;

    int ticks = getMilliseconds();
    int hibernate_start = ticks;
    int hibernate_time;
    int elapsed_sec = 0;

    bool delete_flag = false;
    bool settings_changed = false;

    int save_settings_timestamp = 0;
    volatile bool needWriteSettings = false;

    time_t fav_last_modified = time(NULL);

    while (1) {
        if (poll(fds, 1, (CHECK_SEC - elapsed_sec) * 1000) > 0) {
            if (!keyinput_isValid())
                continue;
            val = ev.value;

            printf_debug("Keymon input: code=%d, value=%d\n", ev.code,
                         ev.value);

            if (exists("/tmp/settings_changed")) {
                settings_load();
                remove("/tmp/settings_changed");
                sync();
            }

            if (exists("/tmp/state_changed")) {
                system_state_update();

                if (delete_flag) {
                    system_state_update();
                    remove("/tmp/state_changed");
                    sync();
                    delete_flag = false;
                }

                if (system_state == MODE_MAIN_UI)
                    display_setBrightness(settings.brightness);
            }

            settings_changed = false;
            osd_bar_activated = false;

            if (val != REPEAT) {

                if (ev.code == HW_BTN_MENU)
                    b_BTN_Menu_Pressed = val == PRESSED;
                else
                    b_BTN_Not_Menu_Pressed = val == PRESSED;

                if (b_BTN_Menu_Pressed && b_BTN_Not_Menu_Pressed)
                    comboKey_menu = true;
            }

            if (system_state == MODE_MAIN_UI && (ev.code == HW_BTN_B || ev.code == HW_BTN_X) && val == RELEASED) {
                // Check if favorite file changed
                if (file_isModified(FAVORITES_PATH, &fav_last_modified)) {
                    system("tools favfix");
                    sync();
                }
            }

            // Outro botao com a tela de atalhos aberta: ela fecha (o jogo volta)
            // e o botao segue como combo do MENU (brilho, screenshot do jogo...).
            if (val == PRESSED && ev.code != HW_BTN_MENU && atalhos_jogo_aberto())
                atalhos_jogo_fechar();

            switch (ev.code) {
            case HW_BTN_POWER:
                if (val == PRESSED)
                    power_pressed = true;
                if (!comboKey_menu && val == REPEAT) {
                    repeat_power++;
                    if (repeat_power == 7) {
                        deepsleep(); // 0.5sec deepsleep
                    }
                    else if (repeat_power >= REPEAT_SEC(5)) {
                        short_pulse();
                        remove(CMD_TO_RUN_PATH);
                        force_shutdown(); // 10sec force shutdown
                    }
                    break;
                }
                if (val == RELEASED) {
                    // suspend
                    if (power_pressed && repeat_power < 7) {
                        if (settings.disable_standby) {
                            deepsleep();
                        }
                        else {
                            turnOffScreen();
                        }
                    }
                    power_pressed = false;
                }
                repeat_power = 0;
                break;
            case HW_BTN_SELECT:
                if (val == RELEASED && system_state == MODE_MAIN_UI) {
                    keyinput_send(HW_BTN_MENU, PRESSED);
                    keyinput_send(HW_BTN_MENU, RELEASED);
                }
                break;
            case HW_BTN_A:
                // MENU + A no jogo: menu rapido (menu_rapido_jogo.h). Ele so
                // volta quando o painel fecha; o que o MENU fez enquanto isso
                // ficou com ele.
                if (val == PRESSED && comboKey_menu && b_BTN_Menu_Pressed && system_state == MODE_GAME) {
                    bool menu = menu_rapido_jogo();
                    b_BTN_Menu_Pressed = comboKey_menu = menu; // segue apertado: o soltar e fim de combo
                    b_BTN_Not_Menu_Pressed = false;            // o A ja foi solto la dentro
                    if (!menu)
                        keyinput_enable(); // o MENU foi solto com o painel aberto
                }
                break;
            case HW_BTN_R1:
                // MENU + R1 : screenshot
                if (val == PRESSED && comboKey_menu)
                    takeScreenshot();
                break;
            case HW_BTN_MENU:

                if (!temp_flag_get("disable_menu_button")) {
                    system_state_update();
                    comboKey_menu = menuButtonAction(val, comboKey_menu);
                }

                break;
            case HW_BTN_X:
                if (val == PRESSED && system_state == MODE_MAIN_UI)
                    temp_flag_set("launch_alt", false);
                if (val == PRESSED)
                    applyExtraButtonShortcut(0);
                break;
            case HW_BTN_Y:
                if (val == PRESSED)
                    applyExtraButtonShortcut(1);
                break;
            case HW_BTN_B:
                if (val == PRESSED && system_state == MODE_MAIN_UI)
                    temp_flag_set("launch_alt", false);
                break;
            case HW_BTN_VOLUME_DOWN:
                if (val == PRESSED)
                    volDown_active = true;
                if (!volDown_active)
                    break;
                if (val == RELEASED || val == REPEAT) {
                    if (settings_setVolume(settings.volume - 1, true))
                        settings_changed = true;
                }
                if (val == RELEASED) {
                    volDown_active = false;
                    registro_evento("keymon", "atalho", "atalho=volume nivel=%d estado=%s", settings.volume,
                                    reg_estado());
                }
                osd_showVolumeBar(settings.volume, settings.mute);
                break;
            case HW_BTN_DOWN:
                // MENU + DOWN : brightness down (estilo Steam Deck)
                if (comboKey_menu) {
                    if (val == RELEASED) // o nivel final, depois de segurar
                        registro_evento("keymon", "atalho", "atalho=brilho nivel=%d estado=%s", settings.brightness,
                                        reg_estado());
                    if (val != RELEASED && settings.brightness > 0) {
                        settings_setBrightness(settings.brightness - 1, true, false);
                        settings_changed = true;
                    }
                    osd_showBrightnessBar(settings.brightness);
                }
                break;
            case HW_BTN_VOLUME_UP:
                if (val == PRESSED)
                    volUp_active = true;
                if (!volUp_active)
                    break;
                if (val == RELEASED || val == REPEAT) {
                    if (settings_setMute(0, true)) {
                        settings_changed = true;
                    }
                    else if (settings_setVolume(settings.volume + 1, true))
                        settings_changed = true;
                }
                if (val == RELEASED) {
                    volUp_active = false;
                    registro_evento("keymon", "atalho", "atalho=volume nivel=%d estado=%s", settings.volume,
                                    reg_estado());
                }
                osd_showVolumeBar(settings.volume, settings.mute);
                break;
            case HW_BTN_UP:
                // MENU + UP : brightness up (estilo Steam Deck)
                if (comboKey_menu) {
                    if (val == RELEASED)
                        registro_evento("keymon", "atalho", "atalho=brilho nivel=%d estado=%s", settings.brightness,
                                        reg_estado());
                    if (val != RELEASED && settings.brightness < MAX_BRIGHTNESS) {
                        settings_setBrightness(settings.brightness + 1, true, false);
                        settings_changed = true;
                    }
                    osd_showBrightnessBar(settings.brightness);
                }
                break;
            default:
                break;
            }

            if (val == PRESSED && !osd_bar_activated) {
                osd_hideBar();
            }

            if (settings_changed) {
                settings_shm_write();
                needWriteSettings = true;
                save_settings_timestamp = ticks;
            }

            if (needWriteSettings && (ticks - save_settings_timestamp) > 150) {
                settings_save();
                needWriteSettings = false;
            }

            if ((val == PRESSED) && (system_state == MODE_MAIN_UI)) {
                // Check for Konami code
                if (ev.code == KONAMI_CODE[konamiCodeIndex]) {
                    ++konamiCodeIndex;
                    if (konamiCodeIndex == KONAMI_CODE_LENGTH) {
                        // The entire Konami code was entered!
                        FILE *file =
                            fopen("/mnt/SDCARD/.tmp_update/cmd_to_run.sh", "w");
                        fputs("cd /mnt/SDCARD/.tmp_update/bin; ./easter", file);
                        fclose(file);

                        konamiCodeIndex = 0;
                        kill_mainUI();
                    }
                }
                else {
                    konamiCodeIndex = (ev.code == HW_BTN_UP);
                }
            }

            if (system_state == MODE_MAIN_UI) {
                settings_shm_read();
                display_setBrightness(settings.brightness);
            }

            hibernate_start = getMilliseconds();
            elapsed_sec = (hibernate_start - ticks) / 1000;
            if (elapsed_sec < CHECK_SEC)
                continue;
        }

        // Comes here every CHECK_SEC(def:15) seconds interval
        if (delete_flag) {
            if (exists("/tmp/state_changed")) {
                system_state_update();
                remove("/tmp/state_changed");
                sync();
            }
            delete_flag = false;
        }
        else {
            delete_flag = true;
        }

        // Update ticks
        ticks = getMilliseconds();

        // Check Hibernate
        if (battery_isCharging())
            hibernate_time = 0;
        else
            hibernate_time = settings.sleep_timer;

        if (hibernate_time && !temp_flag_get("stay_awake")) {
            if (ticks - hibernate_start > hibernate_time * 60 * 1000) {
                reg_suspensao = "inatividade";
                suspend_exec(SHUTDOWN_MIN * 60000);
                reg_suspensao = "botao";
                hibernate_start = ticks;
            }
        }

        // Check bluelight filter
        if (settings.blue_light_schedule) {
            system("/mnt/SDCARD/.tmp_update/script/blue_light.sh check");
        }

        // Quit RetroArch / auto-save when battery too low
        if (settings.low_battery_autosave_at && battery_getPercentage() <= settings.low_battery_autosave_at && check_autosave()) {
            temp_flag_set(".lowBat", true);
            registro_evento("keymon", "bateria_baixa", "nivel=%d limite=%d estado=%s", battery_getPercentage(),
                            settings.low_battery_autosave_at, reg_estado());
            screenshot_system();
            terminate_retroarch();
            terminate_drastic();
        }

        elapsed_sec = 0;
    }
}
