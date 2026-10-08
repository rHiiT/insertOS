// Registro de uso do insertOS: o que foi feito, como e o que resultou, para
// guiar melhorias (o que mais e menos se usa, erros, tempos). Fica so no
// cartao; sai do console apenas no zip "Baixar diagnostico" da pagina do
// celular, quando a pessoa baixa. Ver docs/registro.md.
//
// Formato JSONL, uma linha por evento:
//   {"t":"2026-10-08T12:34:56Z","mono":123456,"origem":"launcher",
//    "evento":"jogo_inserido","dados":{"sistema":"GBA"},"resultado":"ok","ms":1830}
// t: hora UTC do relogio; mono: ms desde que o aparelho ligou (CLOCK_BOOTTIME,
// o mesmo do /proc/uptime que o registro.sh usa); resultado e ms sao opcionais.
//
// Escrita barata e a prova de falhas: cada evento e uma linha montada na
// pilha e gravada com um write() so (O_APPEND: varios programas no mesmo
// arquivo), sem fsync; registro_sincronizar() so ao desligar. Se nao der
// para gravar, nada acontece (nem o errno muda). Passou de 1 MiB: o arquivo
// vira uso.1.jsonl (o anterior sai) e outro comeca.
//
// INSERT_REGISTRO troca o arquivo (PC e simulador); vazio desliga.
// INSERT_REGISTRO_MAX troca o limite da rotacao, em bytes (testes).
//
// Sem dependencias alem da libc: launcher, keymon e servidor compilam junto.
#ifndef INSERT_REGISTRO_H
#define INSERT_REGISTRO_H

#include <stdbool.h>
#include <stddef.h>

#define REGISTRO_ARQUIVO "/mnt/SDCARD/.tmp_update/logs/uso.jsonl"
#define REGISTRO_MAX_BYTES (1L << 20)
#define REGISTRO_MAX_DADOS 2048 // JSON dos dados de um evento
#define REGISTRO_MAX_TEXTO 256  // bytes de cada texto (o resto e cortado)
#define REGISTRO_SEM_MS (-1LL)  // registro_resultado sem duracao

// Dados de um evento montados aos poucos (quando os campos variam). Para
// campos fixos, registro_evento/registro_resultado com formato e mais curto.
typedef struct {
    char json[REGISTRO_MAX_DADOS]; // pares "chave":valor separados por virgula, sem as chaves {}
    size_t n;
    bool cortado; // nao coube tudo: o evento leva "_cortado":true
} registro_dados_t;

void registro_dados_iniciar(registro_dados_t *d);
void registro_dados_texto(registro_dados_t *d, const char *chave, const char *valor); // NULL vira null
void registro_dados_int(registro_dados_t *d, const char *chave, long long valor);
void registro_dados_real(registro_dados_t *d, const char *chave, double valor);
void registro_dados_bool(registro_dados_t *d, const char *chave, bool valor);

// Grava o evento. resultado NULL e ms < 0 ficam de fora; d pode ser NULL.
void registro_escrever(const char *origem, const char *evento, const char *resultado, long long ms,
                       const registro_dados_t *d);

// Dados por formato: pares "chave=%conv" separados por espaco, com as
// conversoes do printf %s %d %i %u %ld %lu %lld %llu %zu %f %g (o compilador
// confere os tipos). Texto vai entre aspas e escapado; "chave=valor" sem %
// grava o valor como texto. Ex.: registro_evento("launcher", "tela_aberta",
// "tela=ajustes anterior=%s", anterior).
void registro_evento(const char *origem, const char *evento, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
void registro_resultado(const char *origem, const char *evento, const char *resultado, long long ms,
                        const char *fmt, ...) __attribute__((format(printf, 5, 6)));
// Sem dados (o formato vazio "" daria aviso do compilador)
void registro_evento_simples(const char *origem, const char *evento);

// Medir: long long t0 = registro_inicio(); ...; registro_fim(t0) da os ms.
long long registro_inicio(void); // ms desde que o aparelho ligou (o "mono")
long long registro_fim(long long inicio);

// Forca o arquivo para o cartao (fsync). So em eventos de saida/desligar.
void registro_sincronizar(void);

// Arquivo e limite da rotacao (testes). NULL/0 voltam ao INSERT_REGISTRO,
// INSERT_REGISTRO_MAX ou ao padrao.
void registro_configurar(const char *caminho, long max_bytes);

#endif
