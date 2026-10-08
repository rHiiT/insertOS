// Registro de uso no insertServidor (registro_servidor.h).
#include "registro_servidor.h"

#include <stdbool.h>
#include <string.h>

#define ORIGEM "servidor"

// Rotas que viram evento. POST de /api/ fora da lista vira "pedido" (com a
// rota): rotas novas aparecem no registro sem mexer aqui.
static const struct {
    const char *metodo, *uri, *evento;
} ROTAS[] = {
    {"POST", "/api/entrar", "sessao_aberta"},
    {"POST", "/api/jogos", "jogos_enviados"},
    {"POST", "/api/imagem", "imagem_enviada"},
    {"POST", "/api/save", "save_enviado"},
    {"POST", "/api/apagar", "jogo_apagado"},
    {"POST", "/api/imagem/remover", "imagem_removida"},
    {"POST", "/api/save/restaurar", "save_restaurado"},
    {"POST", "/api/capa", "capa_escolhida"},
    {"POST", "/api/sgdb", "chave_sgdb_salva"},
    {"POST", "/api/relogio", "relogio"},
    {"POST", "/api/redes", "rede_salva"},
    {"POST", "/api/redes/esquecer", "rede_esquecida"},
    {"POST", "/api/foto/apagar", "foto_apagada"},
    {"GET", "/api/diagnostico", "diagnostico_baixado"},
    {"GET", "/api/save", "save_baixado"},
};

static __thread registro_dados_t dados;
static __thread long long desde;
static __thread const char *resultado;
static __thread bool ativo;
static long long aberto_desde;

void reg_pedido_comecar(void)
{
    registro_dados_iniciar(&dados);
    desde = registro_inicio();
    resultado = NULL;
    ativo = true;
}

void reg_pedido_texto(const char *chave, const char *valor)
{
    if (ativo)
        registro_dados_texto(&dados, chave, valor);
}

void reg_pedido_int(const char *chave, long long valor)
{
    if (ativo)
        registro_dados_int(&dados, chave, valor);
}

void reg_pedido_resultado(const char *r)
{
    if (ativo)
        resultado = r;
}

void reg_pedido_terminar(const char *metodo, const char *uri, int status)
{
    if (!ativo)
        return;
    ativo = false;
    const char *evento = NULL;
    for (size_t i = 0; i < sizeof(ROTAS) / sizeof(ROTAS[0]) && !evento; i++)
        if (strcmp(metodo, ROTAS[i].metodo) == 0 && strcmp(uri, ROTAS[i].uri) == 0)
            evento = ROTAS[i].evento;
    if (!evento && strcmp(metodo, "POST") == 0 && strncmp(uri, "/api/", 5) == 0) {
        evento = "pedido";
        registro_dados_texto(&dados, "rota", uri);
    }
    if (!evento)
        return; // paginas, imagens, listas: so leitura, muitas por sessao
    if (!resultado) {
        if (status == 200)
            resultado = "ok";
        else if (status == 401)
            resultado = "sem_sessao"; // cookie de uma sessao que acabou (servidor reiniciado)
        else if (status == 403 && strcmp(evento, "sessao_aberta") == 0)
            resultado = "pin_errado";
        else
            resultado = "falha";
    }
    if (status != 200)
        registro_dados_int(&dados, "status", status);
    registro_escrever(ORIGEM, evento, resultado, registro_fim(desde), &dados);
}

void reg_servidor_aberto(const char *porta)
{
    aberto_desde = registro_inicio();
    registro_evento(ORIGEM, "servidor_aberto", "porta=%s", porta);
}

void reg_servidor_fechado(int jogos, int capas, int saves, int apagados)
{
    registro_resultado(ORIGEM, "servidor_fechado", NULL, registro_fim(aberto_desde),
                       "jogos=%d capas=%d saves=%d apagados=%d", jogos, capas, saves, apagados);
}
