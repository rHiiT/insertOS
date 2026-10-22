// Ajustes > Wi-Fi (docs/ux/wifi.md): liga e desliga o cliente Wi-Fi, lista
// as redes ao alcance e conecta, com a senha digitada no teclado na tela.
//
// Como no Conectar celular, a tela nao mexe na rede: ela faz fork do
// insert_wifi.sh com um comando (ligar, desligar, escanear, conectar,
// esquecer), um por vez, e le o que ele escreve em /tmp/insert_wifi (estado)
// e /tmp/insert_wifi_redes (lista) a cada WIFI_LEITURA ms. Busca e conexao
// levam segundos; a tela mostra o andamento e nunca espera o script.
//
// Sem uso, o Wi-Fi desliga sozinho (insert_wifi_vigia.sh): a tela aberta
// conta como uso (wifi_marcar_uso a cada WIFI_ESTADO ms) e, se o vigia
// desligar com ela visivel, o status relido a mostra desligada.

#include <fcntl.h>
#include <net/if.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "interface.h"
#include "keymap.h"
#include "som.h"
#include "teclado.h"
#include "wifi.h"

#define WIFI_STATUS "/tmp/insert_wifi"
#define WIFI_REDES "/tmp/insert_wifi_redes"
// Saida crua do `wpa_cli scan_results` e os SSIDs salvos (hex, um por linha),
// gravados pelo script. O launcher monta a lista a partir deles: o awk do
// busybox do firmware do Miyoo devolvia a lista vazia com 35 redes no scan.
#define WIFI_BRUTO "/tmp/insert_wifi_bruto"
#define WIFI_SALVAS "/tmp/insert_wifi_salvas"
#define WIFI_SCRIPT "/mnt/SDCARD/.tmp_update/script/network/insert_wifi.sh"
#define WIFI_SYSTEM_JSON "/mnt/SDCARD/system.json" // o "wifi" que o boot respeita
#define WIFI_USO "/tmp/insert_wifi_uso"            // marca de uso que o vigia apaga ao ver
#define WIFI_OCIOSO_S 300                          // s sem uso ate desligar (INSERT_WIFI_OCIOSO_S troca)
#define WIFI_MAX_REDES 32
#define WIFI_SSID 33 // 32 bytes + '\0'
#define WIFI_SENHA_MIN 8
#define WIFI_SENHA_MAX 63
#define WIFI_RESUMO_MAX 14 // caracteres do nome da rede na linha dos Ajustes

typedef struct {
    int nivel; // 0 a 3
    bool senha, salva;
    char ssid[WIFI_SSID];
} rede_t;

typedef enum { TELA_LISTA,
               TELA_SENHA,
               TELA_ESQUECER } tela_t;

static rede_t redes[WIFI_MAX_REDES];
static int num_redes;
static ino_t redes_ino;
static time_t redes_mtime;

static pid_t pid = -1;      // comando em andamento
static char op[16];         // qual
static bool busca_pendente; // escanear quando o comando atual terminar
static char status[512];    // ultima leitura de WIFI_STATUS (ou a previsao, ate o script escrever)
static SDL_TimerID timer;

static tela_t tela;
static int sel;     // 0: interruptor; 1..num_redes: redes[sel - 1]
static int rolagem; // primeira rede visivel
static char alvo[WIFI_SSID];
// Ultima senha digitada e para qual rede: se nao conectar, a proxima vez abre
// o teclado com ela (corrigir um caractere, nao digitar tudo de novo)
static char ultima_ssid[WIFI_SSID], ultima_senha[TECLADO_MAX];
// Por que a ultima conexao nao deu certo (senha_errada, sem_resposta): fica
// na linha de estado ate a proxima acao; "" se deu certo
static char falha[16], falha_rede[WIFI_SSID];
static Uint32 proximo_estado; // quando reler o estado real (a conexao pode cair)
static Uint32 proximo_uso;    // quando marcar de novo o uso (tela aberta)

// ------------------------------------------------------------- utilidades

// "4361736121" -> "Casa!". Ate `n - 1` bytes; para no primeiro par invalido.
static void de_hex(const char *hex, char *saida, size_t n)
{
    size_t k = 0;
    for (; hex[0] && hex[1] && k + 1 < n; hex += 2) {
        unsigned v;
        if (sscanf(hex, "%2x", &v) != 1)
            break;
        saida[k++] = (char)v;
    }
    saida[k] = '\0';
}

// Desfaz o escape do wpa_cli (printf_encode: \xNN, \\, \", \n, \r, \t, \e).
static void de_escape(const char *s, char *saida, size_t n)
{
    size_t k = 0;
    while (*s && *s != '\n' && *s != '\r' && k + 1 < n) {
        char c = *s++;
        if (c == '\\' && *s) {
            c = *s++;
            unsigned v;
            if (c == 'x' && sscanf(s, "%2x", &v) == 1) {
                c = (char)v;
                s += s[1] ? 2 : 1;
            }
            else if (c == 'n')
                c = '\n';
            else if (c == 'r')
                c = '\r';
            else if (c == 't')
                c = '\t';
            else if (c == 'e')
                c = 27;
        }
        saida[k++] = c;
    }
    saida[k] = '\0';
}

static bool rede_salva(const char *ssid)
{
    char hex[2 * WIFI_SSID + 1], linha[2 * WIFI_SSID + 8];
    size_t k = 0;
    for (const unsigned char *c = (const unsigned char *)ssid; *c && k + 2 < sizeof(hex); c++, k += 2)
        snprintf(hex + k, 3, "%02x", *c);
    hex[k] = '\0';
    FILE *f = fopen(WIFI_SALVAS, "r");
    bool achou = false;
    while (f && !achou && fgets(linha, sizeof(linha), f)) {
        linha[strcspn(linha, "\r\n")] = '\0';
        achou = strcasecmp(linha, hex) == 0;
    }
    if (f)
        fclose(f);
    return achou;
}

static int por_nivel(const void *a, const void *b) { return ((const rede_t *)b)->nivel - ((const rede_t *)a)->nivel; }

// Lista a partir da saida crua do scan: "bssid\tfreq\tsinal\tflags\tssid",
// uma linha por ponto de acesso. Sem nome (oculta) e WEP ficam de fora; o
// mesmo nome em varios pontos fica com o sinal mais forte. Devolve quantas.
static int ler_bruto(void)
{
    FILE *f = fopen(WIFI_BRUTO, "r");
    if (!f)
        return -1;
    int sinais[WIFI_MAX_REDES];
    int n = 0;
    char linha[512];
    while (fgets(linha, sizeof(linha), f)) {
        char *campo[5];
        int nc = 0;
        for (char *p = linha; nc < 5; nc++) {
            campo[nc] = p;
            p = nc < 4 ? strchr(p, '\t') : NULL;
            if (!p)
                break;
            *p++ = '\0';
        }
        if (nc < 4 || strchr(campo[0], ':') == NULL || strstr(campo[3], "WEP"))
            continue;
        char ssid[WIFI_SSID];
        de_escape(campo[4], ssid, sizeof(ssid));
        if (!ssid[0])
            continue;
        int sinal = atoi(campo[2]);
        if (sinal >= 0) // qualidade 0-100 em vez de dBm, conforme o driver
            sinal -= 100;
        int i = 0;
        while (i < n && strcmp(redes[i].ssid, ssid) != 0)
            i++;
        if (i == n) {
            if (n == WIFI_MAX_REDES)
                continue;
            snprintf(redes[n].ssid, sizeof(redes[n].ssid), "%s", ssid);
            sinais[n] = -1000;
            redes[n].salva = rede_salva(ssid);
            n++;
        }
        if (sinal > sinais[i]) {
            sinais[i] = sinal;
            redes[i].senha = strstr(campo[3], "WPA") || strstr(campo[3], "RSN") || strstr(campo[3], "SAE");
            redes[i].nivel = sinal >= -55 ? 3 : sinal >= -67 ? 2
                                            : sinal >= -78   ? 1
                                                             : 0;
        }
    }
    fclose(f);
    // Mais forte primeiro; a ordem do nivel basta (estavel o suficiente)
    for (int i = 0; i < n; i++)
        redes[i].nivel = redes[i].nivel * 1000 + (sinais[i] + 1000) / 10;
    qsort(redes, n, sizeof(redes[0]), por_nivel);
    for (int i = 0; i < n; i++)
        redes[i].nivel /= 1000;
    return n;
}

static Uint32 tique(Uint32 intervalo, void *param)
{
    (void)param;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_USEREVENT;
    SDL_PushEvent(&e);
    return intervalo;
}

static void valor(const char *chave, char *saida, size_t n) { valor_kv(status, chave, saida, n); }

static bool etapa_e(const char *e)
{
    char v[24];
    valor("etapa", v, sizeof(v));
    return strcmp(v, e) == 0;
}

static bool ocupado(void) { return pid > 0; }

static bool ligado_agora(void)
{
    char v[8];
    valor("ligado", v, sizeof(v));
    return atoi(v) == 1;
}

// Busca e releitura do estado so leem: uma acao da pessoa as interrompe
static bool interrompivel(void) { return !ocupado() || strcmp(op, "escanear") == 0 || strcmp(op, "estado") == 0; }

// Nome da rede do status (conectada ou a que se tenta)
static void rede_do_status(char *saida, size_t n)
{
    char hex[2 * WIFI_SSID + 2];
    valor("ssid", hex, sizeof(hex));
    de_hex(hex, saida, n);
}

// --------------------------------------------------------------- contrato

void wifi_marcar_uso(void)
{
    int fd = open(WIFI_USO, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd >= 0)
        close(fd);
}

Uint32 wifi_ocioso_ms(void)
{
    const char *v = getenv("INSERT_WIFI_OCIOSO_S");
    long s = v ? strtol(v, NULL, 10) : 0;
    if (s <= 0 || s > 86400)
        s = WIFI_OCIOSO_S;
    return (Uint32)s * 1000;
}

bool wifi_conectado(void)
{
    if (getenv("INSERT_WIFI")) { // simulador: o status do script falso
        char s[512], e[24];
        ler_arquivo(WIFI_STATUS, s, sizeof(s));
        valor_kv(s, "etapa", e, sizeof(e));
        return strcmp(e, "conectado") == 0;
    }
    // wlan0 associada (IFF_RUNNING) e com endereco IPv4
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return false;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "wlan0");
    bool ok = ioctl(fd, SIOCGIFFLAGS, &ifr) == 0 && (ifr.ifr_flags & IFF_UP) && (ifr.ifr_flags & IFF_RUNNING);
    if (ok) {
        memset(&ifr.ifr_addr, 0, sizeof(ifr.ifr_addr));
        ifr.ifr_addr.sa_family = AF_INET;
        ok = ioctl(fd, SIOCGIFADDR, &ifr) == 0;
    }
    close(fd);
    return ok;
}

bool wifi_ligado(void)
{
    char s[512], v[8];
    ler_arquivo(WIFI_STATUS, s, sizeof(s));
    valor_kv(s, "ligado", v, sizeof(v));
    if (v[0])
        return atoi(v) == 1;
    if (getenv("INSERT_WIFI"))
        return false;
    // Sem status ainda (boot): o system.json, "wifi":<0|1>
    char json[2048];
    ler_arquivo(WIFI_SYSTEM_JSON, json, sizeof(json));
    const char *p = strstr(json, "\"wifi\"");
    if (!p)
        return false;
    p += 6;
    while (*p == ' ' || *p == '\t' || *p == ':')
        p++;
    return *p == '1';
}

void wifi_resumo(char *saida, size_t n)
{
    char rede[WIFI_SSID] = "";
    if (wifi_conectado()) {
        char s[512], hex[2 * WIFI_SSID + 2], e[24];
        ler_arquivo(WIFI_STATUS, s, sizeof(s));
        valor_kv(s, "etapa", e, sizeof(e));
        valor_kv(s, "ssid", hex, sizeof(hex));
        if (strcmp(e, "conectado") == 0)
            de_hex(hex, rede, sizeof(rede));
        if (!rede[0])
            snprintf(rede, sizeof(rede), "Conectado");
    }
    else
        snprintf(rede, sizeof(rede), "%s", wifi_ligado() ? "Ligado" : "Desligado");

    // Corta em WIFI_RESUMO_MAX caracteres (UTF-8: conta so o inicio de cada um)
    size_t k = 0;
    int chars = 0;
    while (rede[k] && !(chars == WIFI_RESUMO_MAX && ((unsigned char)rede[k] & 0xC0) != 0x80)) {
        if (((unsigned char)rede[k] & 0xC0) != 0x80)
            chars++;
        k++;
    }
    snprintf(saida, n, "%.*s%s", (int)k, rede, rede[k] ? "…" : "");
}

// --------------------------------------------------------------- comandos

static bool executar(const char *comando, const char *a1, const char *a2)
{
    if (ocupado())
        return false;
    const char *script = getenv("INSERT_WIFI");
    if (!script)
        script = WIFI_SCRIPT;
    fflush(NULL);
    pid_t p = fork();
    if (p == 0) {
        setpgid(0, 0); // grupo proprio: interromper a busca leva o wpa_cli junto
        if (a2)
            execl("/bin/sh", "sh", script, comando, a1, a2, (char *)NULL);
        else if (a1)
            execl("/bin/sh", "sh", script, comando, a1, (char *)NULL);
        else
            execl("/bin/sh", "sh", script, comando, (char *)NULL);
        _exit(127);
    }
    if (p < 0)
        return false;
    pid = p;
    snprintf(op, sizeof(op), "%s", comando);
    return true;
}

static void interromper_busca(void)
{
    if (!ocupado() || !interrompivel())
        return;
    kill(-pid, SIGTERM);
    waitpid(pid, NULL, 0);
    pid = -1;
}

// Previsao do status ate o script escrever o dele (a tela responde ao toque na hora)
static void prever(const char *ligado, const char *etapa, const char *ssid_hex, const char *busca)
{
    remove(WIFI_STATUS);
    snprintf(status, sizeof(status), "ligado=%s\netapa=%s\nssid=%s\nip=\nbusca=%s\n", ligado, etapa, ssid_hex, busca);
}

static void para_hex(const char *s, char *saida, size_t n)
{
    size_t k = 0;
    for (; *s && k + 3 <= n; s++)
        k += snprintf(saida + k, n - k, "%02x", (unsigned char)*s);
    saida[k] = '\0';
}

static void ligar_wifi(bool sim)
{
    interromper_busca();
    if (!executar(sim ? "ligar" : "desligar", NULL, NULL))
        return;
    falha[0] = '\0';
    prever(sim ? "1" : "0", sim ? "ligando" : "desligando", "", "0");
    if (!sim) {
        num_redes = 0;
        sel = 0;
    }
}

static void buscar_redes(void)
{
    if (ocupado()) {
        busca_pendente = true;
        return;
    }
    executar("escanear", NULL, NULL); // a tela mostra "Procurando" enquanto ele roda
}

static void conectar_rede(const char *ssid, const char *senha)
{
    interromper_busca();
    if (!executar("conectar", ssid, senha))
        return;
    falha[0] = '\0';
    char hex[2 * WIFI_SSID + 2];
    para_hex(ssid, hex, sizeof(hex));
    prever("1", "conectando", hex, "0");
}

// ------------------------------------------------------------ menu rapido

// Sem a tela do Wi-Fi: recolhe o comando que terminou e rele o status (ou
// fica com a previsao ate o script escrever o dele).
static void preparar_rapido(void)
{
    if (ocupado() && waitpid(pid, NULL, WNOHANG) == pid)
        pid = -1;
    if (access(WIFI_STATUS, F_OK) == 0)
        ler_arquivo(WIFI_STATUS, status, sizeof(status));
    if (!status[0])
        snprintf(status, sizeof(status), "ligado=%d\netapa=%s\n", wifi_ligado(), wifi_ligado() ? "desconectado" : "desligado");
}

void wifi_rapido(bool *ligado, bool *mudando)
{
    preparar_rapido();
    *ligado = ligado_agora();
    *mudando = etapa_e("ligando") || etapa_e("desligando");
}

void wifi_alternar(void)
{
    preparar_rapido();
    if (interrompivel())
        ligar_wifi(!ligado_agora());
}

// ------------------------------------------------------------------ leitura

// Rele a lista se o arquivo mudou (o script troca o arquivo inteiro: inode novo).
// Mantem o foco na mesma rede quando ela continua na lista.
static void ler_redes(void)
{
    struct stat st;
    // Saida crua do scan (scripts novos): o launcher monta a lista
    if (stat(WIFI_BRUTO, &st) == 0) {
        if (st.st_ino == redes_ino && st.st_mtime == redes_mtime)
            return;
        redes_ino = st.st_ino;
        redes_mtime = st.st_mtime;
        char focada[WIFI_SSID] = "";
        if (sel > 0 && sel <= num_redes)
            snprintf(focada, sizeof(focada), "%s", redes[sel - 1].ssid);
        int n = ler_bruto();
        num_redes = n < 0 ? 0 : n;
        if (sel > num_redes)
            sel = num_redes;
        for (int i = 0; focada[0] && i < num_redes; i++)
            if (strcmp(redes[i].ssid, focada) == 0)
                sel = i + 1;
        return;
    }
    if (stat(WIFI_REDES, &st) != 0) {
        if (redes_ino) {
            num_redes = 0;
            redes_ino = 0;
        }
        return;
    }
    if (st.st_ino == redes_ino && st.st_mtime == redes_mtime)
        return;
    redes_ino = st.st_ino;
    redes_mtime = st.st_mtime;

    char focada[WIFI_SSID] = "";
    if (sel > 0 && sel <= num_redes)
        snprintf(focada, sizeof(focada), "%s", redes[sel - 1].ssid);
    num_redes = 0;
    FILE *f = fopen(WIFI_REDES, "r");
    if (!f)
        return;
    char linha[256];
    while (num_redes < WIFI_MAX_REDES && fgets(linha, sizeof(linha), f)) {
        char seg[16], hex[2 * WIFI_SSID + 2];
        int nivel, salva;
        if (sscanf(linha, "%d\t%15s\t%d\t%66s", &nivel, seg, &salva, hex) != 4)
            continue;
        rede_t *r = &redes[num_redes];
        de_hex(hex, r->ssid, sizeof(r->ssid));
        if (!r->ssid[0])
            continue;
        r->nivel = nivel < 0 ? 0 : nivel > 3 ? 3
                                             : nivel;
        r->senha = strcmp(seg, "aberta") != 0;
        r->salva = salva == 1;
        num_redes++;
    }
    fclose(f);
    if (sel > num_redes)
        sel = num_redes;
    for (int i = 0; focada[0] && i < num_redes; i++)
        if (strcmp(redes[i].ssid, focada) == 0)
            sel = i + 1;
}

static void atualizar(void)
{
    if (ocupado() && waitpid(pid, NULL, WNOHANG) == pid) {
        pid = -1;
        if (strcmp(op, "esquecer") == 0) // a lista nao muda no arquivo: so a marca de salva
            for (int i = 0; i < num_redes; i++)
                if (strcmp(redes[i].ssid, alvo) == 0)
                    redes[i].salva = false;
        if (strcmp(op, "conectar") == 0) {
            ler_arquivo(WIFI_STATUS, status, sizeof(status));
            char hex[2 * WIFI_SSID + 2];
            valor("falha", falha, sizeof(falha));
            valor("alvo", hex, sizeof(hex));
            de_hex(hex, falha_rede, sizeof(falha_rede));
        }
        if (strcmp(op, "conectar") == 0 && (falha[0] || etapa_e("conectado")))
            som_marcar(falha[0] ? SOM_ERRO : SOM_SUCESSO, SOM_PRIO_RESULTADO);
        if (strcmp(op, "conectar") == 0 && !falha[0] && etapa_e("conectado")) {
            char rede[WIFI_SSID];
            rede_do_status(rede, sizeof(rede));
            for (int i = 0; i < num_redes; i++)
                if (strcmp(redes[i].ssid, rede) == 0)
                    redes[i].salva = true;
            if (strcmp(rede, ultima_ssid) == 0)
                ultima_ssid[0] = '\0'; // deu certo: na proxima, vale a senha salva
        }
    }
    if (access(WIFI_STATUS, F_OK) == 0)
        ler_arquivo(WIFI_STATUS, status, sizeof(status));
    if (!ocupado() || strcmp(op, "conectar") != 0) // durante a conexao, a lista fica como esta
        ler_redes();

    if (!ocupado() && busca_pendente) {
        busca_pendente = false;
        if (wifi_ligado())
            buscar_redes();
    }
    // Tela aberta: a pessoa esta mexendo no Wi-Fi, o vigia nao o desliga
    if (SDL_GetTicks() >= proximo_uso) {
        proximo_uso = SDL_GetTicks() + WIFI_ESTADO;
        wifi_marcar_uso();
    }
    // Parada na tela, a conexao pode cair ou voltar sozinha: rele o estado real
    if (!ocupado() && SDL_GetTicks() >= proximo_estado) {
        proximo_estado = SDL_GetTicks() + WIFI_ESTADO;
        if (ligado_agora())
            executar("estado", NULL, NULL);
    }
}

// --------------------------------------------------------------- tela

void wifi_abrir(void)
{
    tela = TELA_LISTA;
    falha[0] = '\0';
    proximo_estado = SDL_GetTicks() + WIFI_ESTADO;
    proximo_uso = 0; // marca ja no primeiro quadro
    sel = rolagem = 0;
    redes_ino = 0;
    ler_arquivo(WIFI_STATUS, status, sizeof(status));
    if (!status[0])
        snprintf(status, sizeof(status), "ligado=%d\netapa=%s\n", wifi_ligado(), wifi_ligado() ? "desconectado" : "desligado");
    ler_redes();
    buscar_redes(); // tambem le o estado real; desligado, so confirma
    timer = SDL_AddTimer(WIFI_LEITURA, tique, NULL);
}

void wifi_fechar(void)
{
    if (timer) {
        SDL_RemoveTimer(timer);
        timer = NULL;
    }
}

// Rede em foco e a conectada agora?
static bool e_a_conectada(const rede_t *r)
{
    if (!etapa_e("conectado"))
        return false;
    char rede[WIFI_SSID];
    rede_do_status(rede, sizeof(rede));
    return strcmp(r->ssid, rede) == 0;
}

static void escolher(const rede_t *r)
{
    if (e_a_conectada(r))
        return;
    snprintf(alvo, sizeof(alvo), "%s", r->ssid);
    bool errada = strcmp(falha, "senha_errada") == 0 && strcmp(r->ssid, falha_rede) == 0;
    if (r->senha && (!r->salva || errada)) {
        char rotulo[MAX_NOME];
        snprintf(rotulo, sizeof(rotulo), "Senha de %s", r->ssid);
        bool repetir = ultima_ssid[0] && strcmp(r->ssid, ultima_ssid) == 0;
        teclado_abrir("Wi-Fi", rotulo, "Conectar", repetir ? ultima_senha : "", WIFI_SENHA_MIN, WIFI_SENHA_MAX);
        tela = TELA_SENHA;
        return;
    }
    conectar_rede(r->ssid, NULL);
}

bool wifi_tecla(SDLKey k)
{
    if (tela == TELA_SENHA) {
        teclado_resultado_t r = teclado_tecla(k);
        if (r == TECLADO_OK) {
            snprintf(ultima_senha, sizeof(ultima_senha), "%s", teclado_texto());
            snprintf(ultima_ssid, sizeof(ultima_ssid), "%s", alvo);
            conectar_rede(alvo, teclado_texto());
        }
        if (r != TECLADO_SEGUE)
            tela = TELA_LISTA;
        return true;
    }
    if (tela == TELA_ESQUECER) {
        if (k == BTN_A)
            interromper_busca();
        if (k == BTN_A && executar("esquecer", alvo, NULL)) {
            if (strcmp(alvo, ultima_ssid) == 0)
                ultima_ssid[0] = '\0';
            if (strcmp(alvo, falha_rede) == 0)
                falha[0] = '\0';
            tela = TELA_LISTA;
        }
        else if (k == BTN_B)
            tela = TELA_LISTA;
        return true;
    }

    bool ligado = ligado_agora();
    int max = ligado ? num_redes : 0;
    if (k == BTN_B) {
        wifi_fechar();
        return false;
    }
    if (k == BTN_UP && sel > 0)
        sel--;
    else if (k == BTN_DOWN && sel < max)
        sel++;
    else if (sel == 0 && (k == BTN_A || k == BTN_LEFT || k == BTN_RIGHT)) {
        if (interrompivel()) {
            ligar_wifi(!ligado);
            som_marcar(ligado ? SOM_DESLIGAR : SOM_LIGAR, SOM_PRIO_RESULTADO);
        }
    }
    else if (sel > 0 && k == BTN_A && interrompivel())
        escolher(&redes[sel - 1]);
    else if (sel > 0 && k == BTN_Y && redes[sel - 1].salva && interrompivel()) {
        snprintf(alvo, sizeof(alvo), "%s", redes[sel - 1].ssid);
        tela = TELA_ESQUECER;
    }
    else if (k == BTN_X && ligado && interrompivel()) {
        interromper_busca();
        buscar_redes();
    }
    return true;
}

// Reticencias andando, alinhado a esquerda (texto_andando centraliza)
static void andando(const char *s, Uint32 cor, int x, int cy, int w)
{
    char msg[160];
    snprintf(msg, sizeof(msg), "%s%.*s", s, (int)(SDL_GetTicks() / 400 % 4), "...");
    texto_cortado(fonte_body, msg, cor, x, cy, w, false);
}

static icone_t icone_sinal(int nivel)
{
    static const icone_t SINAL[4] = {IC_WIFI_ZERO, IC_WIFI_BAIXO, IC_WIFI_ALTO, IC_WIFI};
    return SINAL[nivel];
}

// Linha de estado sob o interruptor: o que esta acontecendo e o que deu errado
static void desenhar_estado(int x, int w)
{
    char rede[WIFI_SSID], linha[160];
    rede_do_status(rede, sizeof(rede));
    int cy = WIFI_STATUS_CY;
    if (etapa_e("ligando"))
        andando("Ligando o Wi-Fi", COR_TEXTO, x, cy, w);
    else if (etapa_e("desligando"))
        andando("Desligando o Wi-Fi", COR_TEXTO, x, cy, w);
    else if (falha[0] && !(ocupado() && strcmp(op, "conectar") == 0)) {
        if (strcmp(falha, "senha_errada") == 0)
            snprintf(linha, sizeof(linha), "Senha errada para %s.", falha_rede);
        else
            snprintf(linha, sizeof(linha), "%s não respondeu.", falha_rede);
        texto_cortado(fonte_body, linha, COR_PERIGO, x, cy, w, false);
    }
    else if (etapa_e("conectando")) {
        snprintf(linha, sizeof(linha), "Conectando a %s", rede[0] ? rede : "rede salva");
        andando(linha, COR_TEXTO, x, cy, w);
    }
    else if (etapa_e("conectado")) {
        desenhar_icone(IC_CONECTADO, x + 12, cy, COR_SUCESSO);
        snprintf(linha, sizeof(linha), "Conectado a %s", rede);
        texto_cortado(fonte_body, linha, COR_TEXTO, x + 24 + ESPACO_2, cy, w - 24 - ESPACO_2, false);
    }
    else if (etapa_e("erro"))
        texto_cortado(fonte_body, "Não deu para ligar o Wi-Fi. Tente de novo.", COR_PERIGO, x, cy, w, false);
    else
        texto_cortado(fonte_body, "Sem rede. Escolha uma abaixo.", COR_TEXTO_SECUNDARIO, x, cy, w, false);
}

static void desenhar_rede(const rede_t *r, int y, bool focada)
{
    int x = MARGEM, w = 640 - 2 * MARGEM, cy = y + WIFI_LINHA / 2;
    if (focada)
        faixa_foco(x, y, w, WIFI_LINHA);
    int xi = x + PILULA_PADDING, x_nome = xi + 24 + ESPACO_2;
    desenhar_icone(icone_sinal(r->nivel), xi + 12, cy, COR_TEXTO);

    // A direita: marca (Conectada / Salva) e o cadeado das redes com senha
    int xd = x + w - PILULA_PADDING;
    if (r->senha) {
        desenhar_icone(IC_CADEADO, xd - 12, cy, COR_TEXTO_SECUNDARIO);
        xd -= 24 + ESPACO_2;
    }
    const char *marca = e_a_conectada(r) ? "Conectada" : r->salva ? "Salva"
                                                                  : NULL;
    if (marca) {
        xd -= largura_texto(fonte_body, marca);
        texto(fonte_body, marca, e_a_conectada(r) ? COR_SUCESSO : COR_TEXTO_SECUNDARIO, xd, cy, false);
        xd -= ESPACO_4;
    }
    texto_cortado(fonte_body, r->ssid, COR_TEXTO, x_nome, cy, xd - x_nome, false);
}

static void desenhar_lista(void)
{
    desenhar_fundo();
    desenhar_topo("Wi-Fi", NULL);
    bool ligado = ligado_agora();
    int x = MARGEM + PILULA_PADDING, w = 640 - 2 * x;

    // Interruptor, como os itens de Ajustes que trocam na hora
    int y = AJUSTES_TOPO, cy = y + AJUSTES_LINHA / 2;
    if (sel == 0)
        faixa_foco(MARGEM, y, 640 - 2 * MARGEM, AJUSTES_LINHA);
    desenhar_icone(ligado ? IC_WIFI : IC_WIFI_DESLIGADO, x + 12, cy, COR_TEXTO);
    texto(fonte_body, "Wi-Fi", COR_TEXTO, x + 24 + ESPACO_2, cy, false);
    const char *v = ligado ? "< Ligado >" : "< Desligado >";
    texto(fonte_body, v, sel == 0 ? COR_TEXTO : COR_TEXTO_SECUNDARIO, 640 - x - largura_texto(fonte_body, v), cy,
          false);

    if (!ligado && !etapa_e("desligando")) {
        texto(fonte_body, "Com o Wi-Fi ligado, o console busca", COR_TEXTO_SECUNDARIO, 320, 230, true);
        texto(fonte_body, "capas na internet. Desligado, ele", COR_TEXTO_SECUNDARIO, 320, 260, true);
        texto(fonte_body, "poupa bateria.", COR_TEXTO_SECUNDARIO, 320, 290, true);
        return;
    }
    desenhar_estado(x, w);
    if (etapa_e("ligando") || etapa_e("desligando"))
        return;

    // Secao das redes: quantas ha e, a direita, buscar de novo (X)
    char bv[8], titulo[48];
    valor("busca", bv, sizeof(bv));
    bool buscando = atoi(bv) == 1 || (ocupado() && strcmp(op, "escanear") == 0);
    if (num_redes == 0)
        snprintf(titulo, sizeof(titulo), "Redes ao alcance");
    else
        snprintf(titulo, sizeof(titulo), "%d %s ao alcance", num_redes, num_redes == 1 ? "rede" : "redes");
    texto(fonte_body, titulo, COR_TEXTO_SECUNDARIO, x, WIFI_SECAO_CY, false);
    if (buscando) {
        const char *p = "Procurando...";
        andando("Procurando", COR_TEXTO_SECUNDARIO, 640 - x - largura_texto(fonte_body, p), WIFI_SECAO_CY,
                largura_texto(fonte_body, p));
    }
    else if (interrompivel()) {
        item_t at[] = {{IT_BOTAO, "X", 0, 0}, {IT_TEXTO, "Atualizar", 0, 0}};
        chip(640 - MARGEM, WIFI_SECAO_CY, ANCORA_DIR, 0, at, 2);
    }

    if (num_redes == 0) {
        if (!buscando) {
            texto(fonte_body, "Nenhuma rede por perto.", COR_TEXTO, 320, 270, true);
            texto(fonte_body, "Chegue perto do roteador e aperte X.", COR_TEXTO_SECUNDARIO, 320, 300, true);
        }
        return;
    }
    if (sel > 0 && sel - 1 < rolagem)
        rolagem = sel - 1;
    if (sel > 0 && sel - 1 >= rolagem + WIFI_LINHAS_VISIVEIS)
        rolagem = sel - WIFI_LINHAS_VISIVEIS;
    if (rolagem > num_redes - WIFI_LINHAS_VISIVEIS)
        rolagem = num_redes > WIFI_LINHAS_VISIVEIS ? num_redes - WIFI_LINHAS_VISIVEIS : 0;
    for (int i = rolagem; i < num_redes && i < rolagem + WIFI_LINHAS_VISIVEIS; i++)
        desenhar_rede(&redes[i], WIFI_LISTA_TOPO + (i - rolagem) * (WIFI_LINHA + ESPACO_1), sel == i + 1);
}

static void desenhar_acoes_lista(void)
{
    bool ligado = ligado_agora();
    bool livre = interrompivel(); // a busca da lugar a conexao
    const rede_t *r = sel > 0 && sel <= num_redes ? &redes[sel - 1] : NULL;
    if (sel == 0 && livre) {
        item_t esq[] = {{IT_BOTAO, "A", 0, 0}, {IT_TEXTO, ligado ? "Desligar" : "Ligar", 0, 0}};
        chip(MARGEM, BASE_CY, ANCORA_ESQ, COR_ACAO, esq, 2);
    }
    else if (r && livre && !e_a_conectada(r)) {
        item_t esq[] = {{IT_BOTAO, "A", 0, 0}, {IT_TEXTO, "Conectar", 0, 0}};
        chip(MARGEM, BASE_CY, ANCORA_ESQ, COR_ACAO, esq, 2);
    }
    item_t dir[] = {{IT_BOTAO, "Y", 0, 0}, {IT_TEXTO, "Esquecer", 0, 0}, {IT_BOTAO, "B", 0, 0}, {IT_TEXTO, "Voltar", 0, 0}};
    bool esquecer = r && r->salva && livre;
    chip(640 - MARGEM, BASE_CY, ANCORA_DIR, 0, esquecer ? dir : dir + 2, esquecer ? 4 : 2);
}

// Esquecer: sozinha na tela, como a confirmacao de apagar jogo
static void desenhar_esquecer(void)
{
    desenhar_fundo();
    desenhar_topo("Wi-Fi", NULL);
    int x = MARGEM * 4, w = 640 - 2 * x, y = WIFI_PAINEL_Y, h = WIFI_PAINEL_H;
    pilula(x, y, w, h, 0);
    texto(fonte_body, "Esquecer esta rede?", COR_TEXTO, 320, y + 36, true);
    texto_cortado(fonte_body, alvo, COR_TEXTO_SECUNDARIO, 320, y + 70, w - 2 * PILULA_PADDING, true);
    texto(fonte_body, "O console não entra mais nela", COR_TEXTO, 320, y + 116, true);
    texto(fonte_body, "sozinho.", COR_TEXTO, 320, y + 144, true);
    texto(fonte_body, "Para voltar, digite a senha.", COR_TEXTO_SECUNDARIO, 320, y + h - 22, true);
    desenhar_acoes("A", "Esquecer", COR_PERIGO, "B", "Cancelar");
}

void wifi_desenhar(void)
{
    atualizar();
    if (tela == TELA_SENHA) {
        teclado_desenhar();
        return;
    }
    if (tela == TELA_ESQUECER) {
        desenhar_esquecer();
        return;
    }
    desenhar_lista();
    desenhar_acoes_lista();
}
