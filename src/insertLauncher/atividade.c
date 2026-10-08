#include "atividade.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "biblioteca.h"

// Banco do playActivity (src/playActivity/playActivityDB.h):
//   rom(id, type, name, file_path, image_path, created_at, updated_at)
//   play_activity(rom_id, play_time, created_at, updated_at)
// Uma linha de play_activity por partida: comeca com created_at (inicio) e,
// ao fechar o jogo, ganha play_time (segundos) e updated_at (fim). Partida em
// andamento tem play_time NULL. file_path e relativo a /mnt/SDCARD/Roms.
//
// A libsqlite3 e aberta com dlopen: o launcher e o servidor nao dependem
// dela para abrir (no cartao ela vem em .tmp_update/lib, a mesma que o
// playActivity usa). Sem ela ou sem o banco, nada de horas na tela.

#define ARQ_BANCO "play_activity/play_activity_db.sqlite"
#define SQLITE_OK 0
#define SQLITE_ROW 100
#define SQLITE_OPEN_READONLY 0x00000001

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;

static struct {
    int (*open_v2)(const char *, sqlite3 **, int, const char *);
    int (*prepare_v2)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
    int (*step)(sqlite3_stmt *);
    const unsigned char *(*column_text)(sqlite3_stmt *, int);
    long long (*column_int64)(sqlite3_stmt *, int);
    int (*finalize)(sqlite3_stmt *);
    int (*close)(sqlite3 *);
} sq;

static bool carregar_sqlite(void)
{
    static int estado; // 0: nao tentou, 1: ok, -1: sem a biblioteca
    if (estado)
        return estado > 0;
    estado = -1;
    void *h = dlopen("libsqlite3.so.0", RTLD_NOW);
    if (!h)
        h = dlopen("libsqlite3.so", RTLD_NOW);
    if (!h)
        return false;
    // void* para ponteiro de funcao: o jeito do POSIX (dlsym)
    *(void **)&sq.open_v2 = dlsym(h, "sqlite3_open_v2");
    *(void **)&sq.prepare_v2 = dlsym(h, "sqlite3_prepare_v2");
    *(void **)&sq.step = dlsym(h, "sqlite3_step");
    *(void **)&sq.column_text = dlsym(h, "sqlite3_column_text");
    *(void **)&sq.column_int64 = dlsym(h, "sqlite3_column_int64");
    *(void **)&sq.finalize = dlsym(h, "sqlite3_finalize");
    *(void **)&sq.close = dlsym(h, "sqlite3_close");
    if (!sq.open_v2 || !sq.prepare_v2 || !sq.step || !sq.column_text || !sq.column_int64 || !sq.finalize ||
        !sq.close)
        return false;
    estado = 1;
    return true;
}

bool atividade_listar(cada_atividade_fn cb, void *dados)
{
    char banco[MAX_CAMINHO];
    snprintf(banco, sizeof(banco), "%s/%s", pasta_saves(), ARQ_BANCO);
    if (!existe(banco) || !carregar_sqlite())
        return false;
    sqlite3 *db = NULL;
    if (sq.open_v2(banco, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        if (db)
            sq.close(db);
        return false;
    }
    static const char *SQL =
        "SELECT rom.file_path, SUM(play_activity.play_time), "
        "MAX(COALESCE(play_activity.updated_at, play_activity.created_at)) "
        "FROM rom JOIN play_activity ON rom.id = play_activity.rom_id "
        "WHERE rom.file_path IS NOT NULL AND rom.file_path <> '' AND play_activity.play_time > 0 "
        "GROUP BY rom.id";
    sqlite3_stmt *st = NULL;
    bool ok = sq.prepare_v2(db, SQL, -1, &st, NULL) == SQLITE_OK;
    while (ok && sq.step(st) == SQLITE_ROW) {
        const char *id = (const char *)sq.column_text(st, 0);
        if (!id)
            continue;
        // Caminhos antigos, antes do play_activity_fix_paths do Onion
        static const char *PREFIXOS[] = {"/mnt/SDCARD/Roms/", "../../Roms/"};
        for (size_t i = 0; i < sizeof(PREFIXOS) / sizeof(PREFIXOS[0]); i++)
            if (strncmp(id, PREFIXOS[i], strlen(PREFIXOS[i])) == 0)
                id += strlen(PREFIXOS[i]);
        cb(id, sq.column_int64(st, 1), sq.column_int64(st, 2), dados);
    }
    if (st)
        sq.finalize(st);
    sq.close(db);
    return ok;
}

typedef struct {
    const char *id;
    long long segundos, ultima;
} um_jogo_t;

static void somar(const char *id, long long segundos, long long ultima, void *dados)
{
    um_jogo_t *u = dados;
    if (strcmp(id, u->id) != 0)
        return;
    u->segundos += segundos;
    if (ultima > u->ultima)
        u->ultima = ultima;
}

bool atividade_do_jogo(const char *id, long long *segundos, long long *ultima)
{
    um_jogo_t u = {id, 0, 0};
    atividade_listar(somar, &u);
    *segundos = u.segundos;
    *ultima = u.ultima;
    return u.segundos > 0;
}

void formatar_horas(long long segundos, char *saida, size_t n)
{
    long long min = segundos / 60, h = min / 60;
    if (min < 1)
        *saida = '\0';
    else if (h < 1)
        snprintf(saida, n, "%lld min", min);
    else if (h < 10 && min % 60)
        snprintf(saida, n, "%lld h %lld min", h, min % 60);
    else
        snprintf(saida, n, "%lld h", h);
}

// Dias de calendario entre duas datas, na hora local
static long dias_entre(time_t de, time_t ate)
{
    struct tm a, b;
    localtime_r(&de, &a);
    localtime_r(&ate, &b);
    a.tm_hour = b.tm_hour = 12; // meio-dia: o horario de verao nao muda o dia
    a.tm_min = b.tm_min = a.tm_sec = b.tm_sec = 0;
    a.tm_isdst = b.tm_isdst = -1;
    double s = difftime(mktime(&b), mktime(&a));
    return (long)(s / 86400 + (s >= 0 ? 0.5 : -0.5));
}

void formatar_ultima(long long ultima, long long agora, char *saida, size_t n)
{
    long d = dias_entre((time_t)ultima, (time_t)agora);
    if (d <= 0) // hoje, ou o relogio voltou
        snprintf(saida, n, "jogado hoje");
    else if (d == 1)
        snprintf(saida, n, "jogado ontem");
    else if (d < 30)
        snprintf(saida, n, "jogado há %ld dias", d);
    else if (d < 60)
        snprintf(saida, n, "jogado há 1 mês");
    else if (d < 365)
        snprintf(saida, n, "jogado há %ld meses", d / 30);
    else if (d < 730)
        snprintf(saida, n, "jogado há 1 ano");
    else
        snprintf(saida, n, "jogado há %ld anos", d / 365);
}
