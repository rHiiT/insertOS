// Brilho e volume do console com as mesmas rotinas do keymon (src/common:
// settings.h, display.h, volume.h), nos mesmos limites: brilho 0 a
// SISTEMA_BRILHO_MAX, volume 0 a SISTEMA_VOLUME_MAX. O valor vale na hora e
// fica no /mnt/SDCARD/system.json; /tmp/settings_changed avisa o keymon, que
// rele os ajustes no proximo botao (como depois do Tweaks do Onion).
//
// No PC (sem PLATFORM_MIYOOMINI) nada toca no hardware nem no cartao: os
// valores ficam so na memoria, para o simulador.
#ifndef INSERT_SISTEMA_H
#define INSERT_SISTEMA_H

#include <stdbool.h>

#define SISTEMA_BRILHO_MAX 10 // MAX_BRIGHTNESS de settings.h
#define SISTEMA_VOLUME_MAX 20 // MAX_VOLUME de volume.h

// Le o system.json (de novo a cada chamada).
void sistema_ler(int *brilho, int *volume);

// Muda e grava. `aplicar` falso so grava: no jogo o keymon deixa o som mudo
// com o menu aberto e aplica o volume novo ao fechar.
void sistema_brilho(int valor);
void sistema_volume(int valor, bool aplicar);

// Carregando na tomada? A mesma consulta do keymon e do batmon
// (battery_isCharging: o axp_test no Mini Plus, o GPIO no Mini). No PC,
// INSERT_CARREGANDO=1. Lenta no aparelho (abre um processo): quem chama
// guarda o resultado por alguns segundos.
bool sistema_carregando(void);

#endif
