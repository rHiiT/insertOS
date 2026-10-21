// Celulares permitidos e portal cativo. Ver celulares.h.

#define _GNU_SOURCE
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include "celulares.h"
#include "servidor.h"

#define MAX_PERMITIDOS 32 // cheia, o mais antigo sai
#define MAX_SESSAO 16     // celulares distintos numa sessao (visitas e recusas)
#define TAM_NOME 64
#define PEDIDO_VALIDADE 120 // s: pedido sem resposta cai (a pagina pede de novo)

static const char *arq_permitidos, *arq_resposta, *arq_leases, *arq_arp = "/proc/net/arp";

static struct {
    char mac[TAM_MAC], nome[TAM_NOME];
} permitidos[MAX_PERMITIDOS];
static int num_permitidos;

static char visitaram[MAX_SESSAO][TAM_MAC], recusados[MAX_SESSAO][TAM_MAC];
static int num_visitaram, num_recusados;

// Um pedido por vez na tela do console; os outros esperam a vez
static struct {
    char mac[TAM_MAC], nome[TAM_NOME];
    time_t quando;
} pedido;

static bool na_lista(char lista[][TAM_MAC], int n, const char *mac)
{
    for (int i = 0; i < n; i++)
        if (strcasecmp(lista[i], mac) == 0)
            return true;
    return false;
}

static void guardar_na_lista(char lista[][TAM_MAC], int *n, const char *mac)
{
    if (na_lista(lista, *n, mac) || *n == MAX_SESSAO)
        return;
    snprintf(lista[(*n)++], TAM_MAC, "%s", mac);
}

static bool mac_valido(const char *s)
{
    if (strlen(s) != TAM_MAC - 1)
        return false;
    for (int i = 0; i < TAM_MAC - 1; i++)
        if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i]))
            return false;
    return strcmp(s, "00:00:00:00:00:00") != 0;
}

static void gravar_permitidos(void)
{
    if (!arq_permitidos)
        return;
    buf_t b = {0};
    for (int i = 0; i < num_permitidos; i++)
        bput(&b, "%s %s\n", permitidos[i].mac, permitidos[i].nome);
    if (!gravar_arquivo(arq_permitidos, b.p ? b.p : "", b.n, 0600))
        anotar("celulares: nao deu para gravar %s", arq_permitidos);
    free(b.p);
}

void celulares_iniciar(const char *permitidos_arq, const char *resposta_arq, const char *leases_arq)
{
    arq_permitidos = permitidos_arq;
    arq_resposta = resposta_arq;
    arq_leases = leases_arq;
    const char *arp = getenv("INSERT_ARP");
    if (arp && *arp)
        arq_arp = arp;
    if (arq_resposta)
        remove(arq_resposta); // resposta velha de outra sessao
    FILE *f = arq_permitidos ? fopen(arq_permitidos, "r") : NULL;
    if (!f)
        return;
    char linha[128];
    while (fgets(linha, sizeof(linha), f) && num_permitidos < MAX_PERMITIDOS) {
        char mac[TAM_MAC] = "", nome[TAM_NOME] = "";
        if (sscanf(linha, "%17s %63[^\n]", mac, nome) >= 1 && mac_valido(mac)) {
            snprintf(permitidos[num_permitidos].mac, TAM_MAC, "%s", mac);
            snprintf(permitidos[num_permitidos].nome, TAM_NOME, "%s", nome);
            num_permitidos++;
        }
    }
    fclose(f);
}

bool celular_mac(struct mg_connection *conn, char *mac, size_t n)
{
    const char *ip = mg_get_request_info(conn)->remote_addr;
    FILE *f = fopen(arq_arp, "r");
    if (!f)
        return false;
    // IP address  HW type  Flags  HW address  Mask  Device
    char linha[256], l_ip[64], l_flags[16], l_mac[32];
    bool achou = false;
    while (!achou && fgets(linha, sizeof(linha), f))
        achou = sscanf(linha, "%63s %*s %15s %31s", l_ip, l_flags, l_mac) == 3 && strcmp(l_ip, ip) == 0 &&
                strtol(l_flags, NULL, 16) & 0x2 && mac_valido(l_mac);
    fclose(f);
    if (achou)
        snprintf(mac, n, "%s", l_mac);
    return achou;
}

bool celular_permitido(const char *mac)
{
    for (int i = 0; i < num_permitidos; i++)
        if (strcasecmp(permitidos[i].mac, mac) == 0)
            return true;
    return false;
}

// Nome que o celular deu ao pedir IP (dhcp.leases: validade mac ip nome id);
// "" se nao deu ("*").
static void nome_do_celular(const char *mac, char *nome, size_t n)
{
    *nome = '\0';
    FILE *f = arq_leases ? fopen(arq_leases, "r") : NULL;
    if (!f)
        return;
    char linha[256], l_mac[32], l_nome[TAM_NOME];
    while (fgets(linha, sizeof(linha), f))
        if (sscanf(linha, "%*s %31s %*s %63s", l_mac, l_nome) == 2 && strcasecmp(l_mac, mac) == 0 &&
            strcmp(l_nome, "*") != 0)
            snprintf(nome, n, "%s", l_nome);
    fclose(f);
}

void celular_permitir(const char *mac)
{
    if (!mac_valido(mac) || celular_permitido(mac))
        return;
    if (num_permitidos == MAX_PERMITIDOS)
        memmove(&permitidos[0], &permitidos[1], sizeof(permitidos[0]) * --num_permitidos);
    snprintf(permitidos[num_permitidos].mac, TAM_MAC, "%s", mac);
    nome_do_celular(mac, permitidos[num_permitidos].nome, TAM_NOME);
    num_permitidos++;
    gravar_permitidos();
    anotar("celulares: %s permitido", mac);
}

pedido_t celular_pedir(const char *mac)
{
    if (na_lista(recusados, num_recusados, mac))
        return PEDIDO_RECUSADO;
    bool livre = !pedido.mac[0] || time(NULL) - pedido.quando > PEDIDO_VALIDADE;
    if (livre || strcasecmp(pedido.mac, mac) == 0) {
        bool novo = strcasecmp(pedido.mac, mac) != 0;
        snprintf(pedido.mac, TAM_MAC, "%s", mac);
        pedido.quando = time(NULL);
        if (novo) {
            nome_do_celular(mac, pedido.nome, sizeof(pedido.nome));
            escrever_status();
        }
    }
    return PEDIDO_ESPERANDO;
}

bool celular_visitou(const char *mac)
{
    if (na_lista(visitaram, num_visitaram, mac))
        return false;
    guardar_na_lista(visitaram, &num_visitaram, mac);
    return true;
}

int celulares_na_sessao(void) { return num_visitaram; }

void celulares_status(FILE *f)
{
    bool vale = pedido.mac[0] && time(NULL) - pedido.quando <= PEDIDO_VALIDADE;
    fprintf(f, "pedido=%s\npedido_nome=%s\n", vale ? pedido.mac : "", vale ? pedido.nome : "");
}

void celulares_ler_resposta(void)
{
    if (!arq_resposta)
        return;
    FILE *f = fopen(arq_resposta, "r");
    if (!f)
        return;
    char acao[16] = "", mac[TAM_MAC] = "";
    int lidos = fscanf(f, "%15s %17s", acao, mac);
    fclose(f);
    remove(arq_resposta);
    if (lidos != 2 || !mac_valido(mac))
        return;
    pthread_mutex_lock(&trava);
    if (strcmp(acao, "permitir") == 0)
        celular_permitir(mac);
    else if (strcmp(acao, "recusar") == 0) {
        guardar_na_lista(recusados, &num_recusados, mac);
        anotar("celulares: %s recusado", mac);
    }
    if (strcasecmp(pedido.mac, mac) == 0)
        pedido.mac[0] = pedido.nome[0] = '\0';
    escrever_status();
    pthread_mutex_unlock(&trava);
}

// ------------------------------------------------------------ portal cativo

static int sem_corpo(struct mg_connection *conn, int status, const char *local)
{
    mg_response_header_start(conn, status);
    if (local)
        mg_response_header_add(conn, "Location", local, -1);
    mg_response_header_add(conn, "Content-Length", "0", -1);
    mg_response_header_add(conn, "Cache-Control", "no-store", -1);
    mg_response_header_add(conn, "Connection", "close", -1);
    mg_response_header_send(conn);
    return status;
}

static int texto_curto(struct mg_connection *conn, const char *tipo, const char *corpo)
{
    responder(conn, 200, tipo, corpo, strlen(corpo), NULL);
    return 200;
}

int portal_cativo(struct mg_connection *conn, const char *uri, const char *endereco)
{
    char mac[TAM_MAC];
    bool online = false;
    if (celular_mac(conn, mac, sizeof(mac))) {
        pthread_mutex_lock(&trava);
        online = celular_permitido(mac) && na_lista(visitaram, num_visitaram, mac);
        pthread_mutex_unlock(&trava);
    }
    if (!online) {
        char local[128];
        snprintf(local, sizeof(local), "http://%s/", endereco);
        return sem_corpo(conn, 302, local);
    }
    // Testes de internet de cada sistema, com a resposta que cada um espera
    if (strcmp(uri, "/hotspot-detect.html") == 0 || strcmp(uri, "/library/test/success.html") == 0)
        return texto_curto(conn, "text/html", "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>");
    if (strcmp(uri, "/generate_204") == 0 || strcmp(uri, "/gen_204") == 0)
        return sem_corpo(conn, 204, NULL);
    if (strcmp(uri, "/connecttest.txt") == 0)
        return texto_curto(conn, "text/plain", "Microsoft Connect Test");
    if (strcmp(uri, "/ncsi.txt") == 0)
        return texto_curto(conn, "text/plain", "Microsoft NCSI");
    return sem_corpo(conn, 404, NULL); // apps em segundo plano: resposta rapida e conexao fechada
}
