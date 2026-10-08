#include "core.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

// dlsym devolve void*; a conversao para ponteiro de funcao passa por memcpy
// para nao depender de extensao do compilador (-Wpedantic reclama do cast).
static bool simbolo(void *so, const char *nome, void *destino)
{
    void *p = dlsym(so, nome);
    if (!p) {
        fprintf(stderr, "[motor] core sem o simbolo %s\n", nome);
        return false;
    }
    memcpy(destino, &p, sizeof(p));
    return true;
}

bool core_abrir(core_t *c, const char *caminho)
{
    memset(c, 0, sizeof(*c));
    c->so = dlopen(caminho, RTLD_NOW | RTLD_LOCAL);
    if (!c->so) {
        fprintf(stderr, "[motor] dlopen: %s\n", dlerror());
        return false;
    }
    bool ok = simbolo(c->so, "retro_init", &c->init) && simbolo(c->so, "retro_deinit", &c->deinit) &&
              simbolo(c->so, "retro_api_version", &c->api_version) &&
              simbolo(c->so, "retro_get_system_info", &c->get_system_info) &&
              simbolo(c->so, "retro_get_system_av_info", &c->get_system_av_info) &&
              simbolo(c->so, "retro_set_environment", &c->set_environment) &&
              simbolo(c->so, "retro_set_video_refresh", &c->set_video_refresh) &&
              simbolo(c->so, "retro_set_audio_sample", &c->set_audio_sample) &&
              simbolo(c->so, "retro_set_audio_sample_batch", &c->set_audio_sample_batch) &&
              simbolo(c->so, "retro_set_input_poll", &c->set_input_poll) &&
              simbolo(c->so, "retro_set_input_state", &c->set_input_state) &&
              simbolo(c->so, "retro_set_controller_port_device", &c->set_controller_port_device) &&
              simbolo(c->so, "retro_run", &c->run) && simbolo(c->so, "retro_serialize_size", &c->serialize_size) &&
              simbolo(c->so, "retro_serialize", &c->serialize) &&
              simbolo(c->so, "retro_unserialize", &c->unserialize) &&
              simbolo(c->so, "retro_load_game", &c->load_game) &&
              simbolo(c->so, "retro_unload_game", &c->unload_game) &&
              simbolo(c->so, "retro_get_memory_data", &c->get_memory_data) &&
              simbolo(c->so, "retro_get_memory_size", &c->get_memory_size);
    if (!ok) {
        dlclose(c->so);
        memset(c, 0, sizeof(*c));
        return false;
    }
    if (c->api_version() != RETRO_API_VERSION) {
        fprintf(stderr, "[motor] core com API libretro %u (esperada %d)\n", c->api_version(), RETRO_API_VERSION);
        dlclose(c->so);
        memset(c, 0, sizeof(*c));
        return false;
    }
    return true;
}

// Sem dlclose: o motor roda um jogo por processo e sai logo depois. Fechar o
// .so so tiraria da vista do LeakSanitizer memoria que o proprio core nao
// libera no retro_deinit (o gpSP deixa um buffer de 2 KB) e viraria um
// "vazamento" sem nome de modulo.
void core_fechar(core_t *c) { memset(c, 0, sizeof(*c)); }
