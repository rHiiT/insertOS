#include "boot_animado.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define BOOT_PID "/tmp/boot_animado.pid"
#define ESPERA_MAX_MS 300

static int pid_do_boot(void)
{
    FILE *f = fopen(BOOT_PID, "r");
    int pid = 0;
    if (!f)
        return 0;
    if (fscanf(f, "%d", &pid) != 1)
        pid = 0;
    fclose(f);
    // so se o pid ainda for o bootScreen (um arquivo velho apontaria para outro processo)
    char caminho[32], nome[32] = "";
    snprintf(caminho, sizeof(caminho), "/proc/%d/comm", pid);
    f = pid > 1 ? fopen(caminho, "r") : NULL;
    if (!f)
        return 0;
    if (!fgets(nome, sizeof(nome), f))
        nome[0] = '\0';
    fclose(f);
    return strncmp(nome, "bootScreen", 10) == 0 ? pid : 0;
}

bool boot_animado_ativo(void)
{
    return pid_do_boot() != 0;
}

int boot_animado_parar(void)
{
    int pid = pid_do_boot();
    if (!pid || kill(pid, SIGUSR1) != 0)
        return 0;
    int ms = 0;
    struct timespec cinco_ms = {0, 5 * 1000 * 1000};
    for (; ms < ESPERA_MAX_MS && kill(pid, 0) == 0; ms += 5)
        nanosleep(&cinco_ms, NULL);
    return ms;
}
