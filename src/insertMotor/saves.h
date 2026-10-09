// Saves do motor, compativeis com os do RetroArch 1.22.2 do insertOS
// (docs/motor/levantamento.md, "Saves e estados"):
//  - .srm e .rtc: o buffer do core, cru;
//  - .state.auto: RASTATE v1 (blocos "MEM " e "END ") dentro de RZIP
//    (zlib nivel 6, pedacos de 128 KiB). Le tambem RASTATE cru e o formato
//    antigo (so os dados do core).
// Toda gravacao vai para <arquivo>.tmp e e renomeada: energia cortada no
// meio nao deixa um save pela metade.
#ifndef INSERT_MOTOR_SAVES_H
#define INSERT_MOTOR_SAVES_H

#include <stdbool.h>

#include "core.h"

// Copia o .srm e o .rtc de amb para a memoria do core (como o RA: arquivo
// maior que o buffer e truncado). Sem arquivo, nao faz nada.
void saves_carregar_sram(const core_t *c);
// Grava a SRAM e o RTC do core inteiros. false se alguma gravacao falhou.
bool saves_gravar_sram(const core_t *c);

// false se o arquivo nao existe ou o core recusou o estado.
bool saves_carregar_estado(const core_t *c, const char *caminho);
bool saves_gravar_estado(const core_t *c, const char *caminho);

#endif // INSERT_MOTOR_SAVES_H
