// SHA-256 (FIPS 180-4) incremental, para conferir o zip da atualizacao aos
// poucos, sem travar a tela: sha256_somar recebe um pedaco por quadro.
#ifndef INSERT_SHA256_H
#define INSERT_SHA256_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t h[8];
    uint64_t total; // bytes somados
    uint8_t bloco[64];
    size_t n; // bytes em bloco
} Sha256;

void sha256_iniciar(Sha256 *s);
void sha256_somar(Sha256 *s, const void *dados, size_t n);
// hex: 64 letras minusculas e o '\0'
void sha256_fim(Sha256 *s, char hex[65]);

#ifdef __cplusplus
}
#endif

#endif
