// Brilho e volume com as rotinas do keymon. Ver sistema.h.
#include "sistema.h"

// Cabecalhos do Onion (so -Wall): os avisos extras do launcher ficam de fora
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-result"
#include "system/battery.h"
#include "system/settings.h"
#pragma GCC diagnostic pop

#if SISTEMA_BRILHO_MAX != MAX_BRIGHTNESS || SISTEMA_VOLUME_MAX != MAX_VOLUME
#error "limites de brilho/volume diferentes dos do keymon"
#endif

static bool lido = false;

void sistema_ler(int *brilho, int *volume)
{
#ifdef PLATFORM_MIYOOMINI
    settings_load();
#else
    if (!lido) // PC: os padroes do Onion, depois o que o simulador mudou
        settings_load();
#endif
    lido = true;
    *brilho = settings.brightness;
    *volume = settings.volume;
}

void sistema_brilho(int valor)
{
    if (valor < 0)
        valor = 0;
    if (valor > SISTEMA_BRILHO_MAX)
        valor = SISTEMA_BRILHO_MAX;
#ifdef PLATFORM_MIYOOMINI
    settings_setBrightness(valor, true, true); // como o MENU + cima/baixo do keymon
#else
    settings.brightness = valor;
#endif
}

bool sistema_carregando(void)
{
#ifdef PLATFORM_MIYOOMINI
    getDeviceModel(); // /tmp/deviceModel, gravado pelo runtime.sh no boot
    return battery_isCharging();
#else
    const char *e = getenv("INSERT_CARREGANDO");
    return e && strcmp(e, "1") == 0;
#endif
}

void sistema_volume(int valor, bool aplicar)
{
#ifdef PLATFORM_MIYOOMINI
    // Como o VOL+ do keymon: mexer no volume tira o mudo
    if (settings.mute) {
        settings_setMute(0, false);
        config_flag_set(".muteVolume", false);
        settings_saveSystemProperty("mute", 0);
    }
    settings_setVolume(valor, aplicar); // corta em 0..20
    settings_saveSystemProperty("vol", settings.volume);
#else
    (void)aplicar;
    settings.volume = valor < 0 ? 0 : valor > SISTEMA_VOLUME_MAX ? SISTEMA_VOLUME_MAX
                                                                 : valor;
#endif
}
