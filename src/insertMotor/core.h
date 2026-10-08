// Core libretro carregado com dlopen: so as funcoes que o motor usa.
#ifndef INSERT_MOTOR_CORE_H
#define INSERT_MOTOR_CORE_H

#include <stdbool.h>
#include <stddef.h>

#include "libretro.h"

typedef struct {
    void *so;
    void (*init)(void);
    void (*deinit)(void);
    unsigned (*api_version)(void);
    void (*get_system_info)(struct retro_system_info *info);
    void (*get_system_av_info)(struct retro_system_av_info *info);
    void (*set_environment)(retro_environment_t);
    void (*set_video_refresh)(retro_video_refresh_t);
    void (*set_audio_sample)(retro_audio_sample_t);
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
    void (*set_input_poll)(retro_input_poll_t);
    void (*set_input_state)(retro_input_state_t);
    void (*set_controller_port_device)(unsigned port, unsigned device);
    void (*run)(void);
    size_t (*serialize_size)(void);
    bool (*serialize)(void *data, size_t size);
    bool (*unserialize)(const void *data, size_t size);
    bool (*load_game)(const struct retro_game_info *game);
    void (*unload_game)(void);
    void *(*get_memory_data)(unsigned id);
    size_t (*get_memory_size)(unsigned id);
} core_t;

// Abre o .so e resolve os simbolos. Falha (false) se faltar algum.
bool core_abrir(core_t *c, const char *caminho);
void core_fechar(core_t *c);

#endif // INSERT_MOTOR_CORE_H
