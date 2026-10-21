// Atualizacao pelo console, parte da rede: ver atualizacao_rede.h.
#include "atualizacao_rede.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "registro/registro.h"
#include "sha256.h"

#define ORIGEM "launcher"
#define OTA_LISTA_MAX (4 << 20) // a lista de releases tem ~70 KB hoje
#define OTA_BUSCA_TEMPO "20"    // s
#define OTA_CONECTAR_TEMPO "20" // s
// Download: desiste da tentativa se passar 30 s abaixo de 1 KB/s (o curl
// sai com 28 e retoma). Sem --max-time: o zip tem ~80 MB.
#define OTA_LENTO_BYTES "1024"
#define OTA_LENTO_TEMPO "30"
#define OTA_TENTATIVAS_SEM_AVANCO 3 // tentativas seguidas sem nenhum byte novo
#define OTA_ESPERA_MS 2000          // antes de retomar; cresce a cada tentativa sem avanco
#define OTA_CONFERIR_PEDACO (64 << 10)
#define OTA_CONFERIR_MS 12 // por quadro: a tela segue respondendo
#define OTA_FOLGA 4        // espaco: zip + extraido + margem

typedef enum {
    PROC_NADA,
    PROC_BUSCA,
    PROC_DOWNLOAD
} proc_tipo_t;

static struct {
    proc_tipo_t tipo;
    pid_t pid;
    int fd;
    char *buf;
    size_t n, cap;
    bool estourou;    // resposta maior que OTA_LISTA_MAX
    int codigo, http; // saida do curl e codigo HTTP, quando termina
} proc = {.pid = -1, .fd = -1};

static char api[512] = OTA_API_PADRAO;
static char pasta[512] = OTA_PASTA_PADRAO;
static char curl_prog[512] = "";
static char ca[512] = "";
static void (*usar_rede)(void);

static char arq_parcial[600], arq_pacote[600], arq_info[600];

static OtaEtapa etapa = OTA_OCIOSO;
static OtaFalha falha = OTA_FALHA_NENHUMA;
static Canal canal;
static char instalada[64];
static Release rel; // tag vazia = nada achado

// Download
static long long baixados, antes_da_tentativa, t_download;
static long long retomar_em; // >0: espera para relancar o curl
static int sem_avanco, retomadas;
static bool recomecou; // ja apagou o parcial uma vez (servidor sem Range)

// Conferencia
static int fd_conf = -1;
static bool conferindo_parcial;
static Sha256 sha;
static long long conferidos, t_conferir;

static long long t_busca;

// ------------------------------------------------------------------ apoio

static long long agora_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static long long tamanho_de(const char *caminho)
{
    struct stat st;
    return stat(caminho, &st) == 0 ? (long long)st.st_size : -1;
}

static bool existe(const char *caminho)
{
    return access(caminho, F_OK) == 0;
}

static void marcar_uso(void)
{
    if (usar_rede)
        usar_rede();
}

static void copiar(char *dest, size_t n, const char *orig)
{
    snprintf(dest, n, "%s", orig ? orig : "");
}

void ota_configurar(const OtaConfig *cfg)
{
    const char *api_env = getenv("INSERT_OTA_API");
    const char *origem = cfg->api ? cfg->api : OTA_API_PADRAO;
    if (api_env && *api_env)
        origem = api_env;
    copiar(api, sizeof(api), origem);
    copiar(pasta, sizeof(pasta), cfg->pasta ? cfg->pasta : OTA_PASTA_PADRAO);
    copiar(curl_prog, sizeof(curl_prog), cfg->curl);
    copiar(ca, sizeof(ca), cfg->ca);
    usar_rede = cfg->usar_rede;
    snprintf(arq_parcial, sizeof(arq_parcial), "%s/pacote.zip.parcial", pasta);
    snprintf(arq_pacote, sizeof(arq_pacote), "%s/pacote.zip", pasta);
    snprintf(arq_info, sizeof(arq_info), "%s/pacote.info", pasta);
}

// ------------------------------------------------------------------ curl

static void parar_curl(void)
{
    if (proc.pid > 0) {
        kill(proc.pid, SIGKILL);
        waitpid(proc.pid, NULL, 0);
    }
    if (proc.fd >= 0)
        close(proc.fd);
    proc.pid = proc.fd = -1;
    proc.tipo = PROC_NADA;
    proc.n = 0;
}

// Lanca o curl com os argumentos (sem o programa e sem o --cacert, que vem
// daqui). A saida padrao chega por um pipe sem bloqueio.
static bool lancar_curl(proc_tipo_t tipo, const char **extra)
{
    parar_curl();
    const char *programa = curl_prog[0] && existe(curl_prog) ? curl_prog : "curl";
    bool tem_ca = ca[0] && existe(ca);
    int saida[2];
    if (pipe(saida) != 0)
        return false;
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        dup2(saida[1], 1);
        close(saida[0]);
        close(saida[1]);
        int nulo = open("/dev/null", O_RDWR);
        if (nulo >= 0) {
            dup2(nulo, 0);
            dup2(nulo, 2);
        }
        const char *args[40];
        int k = 0;
        args[k++] = "curl";
        args[k++] = "-sS";
        args[k++] = "-L";
        if (tem_ca) {
            args[k++] = "--cacert";
            args[k++] = ca;
        }
        for (int i = 0; extra[i] && k < 39; i++)
            args[k++] = extra[i];
        args[k] = NULL;
        execvp(programa, (char *const *)args);
        _exit(127);
    }
    close(saida[1]);
    if (pid < 0) {
        close(saida[0]);
        return false;
    }
    fcntl(saida[0], F_SETFL, O_NONBLOCK);
    fcntl(saida[0], F_SETFD, FD_CLOEXEC); // outros filhos nao herdam o pipe
    proc.tipo = tipo;
    proc.pid = pid;
    proc.fd = saida[0];
    proc.n = 0;
    proc.estourou = false;
    marcar_uso();
    return true;
}

// Le o que chegou. true quando o curl terminou (codigo e http prontos). A
// saida termina com "\n<codigo HTTP>" (-w).
static bool ler_curl(void)
{
    if (proc.fd < 0)
        return false;
    for (;;) {
        if (proc.n + 1 >= proc.cap) {
            size_t cap = proc.cap ? proc.cap * 2 : 64 << 10;
            char *novo = cap <= OTA_LISTA_MAX * 2 ? realloc(proc.buf, cap) : NULL;
            if (!novo && !proc.buf) { // sem memoria nem para comecar
                parar_curl();
                proc.codigo = -1;
                proc.http = 0;
                return true;
            }
            if (!novo) {
                proc.estourou = true;
                proc.n = 0; // descarta e continua lendo ate o fim
            }
            else {
                proc.buf = novo;
                proc.cap = cap;
            }
        }
        ssize_t r = read(proc.fd, proc.buf + proc.n, proc.cap - proc.n - 1);
        if (r > 0) {
            proc.n += (size_t)r;
            continue;
        }
        if (r < 0 && errno == EINTR)
            continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return false;
        break; // fim
    }
    close(proc.fd);
    proc.fd = -1;
    int st = 0;
    waitpid(proc.pid, &st, 0);
    proc.pid = -1;
    proc.codigo = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    proc.buf[proc.n] = '\0';
    char *ultima = strrchr(proc.buf, '\n');
    char *num = ultima ? ultima + 1 : proc.buf;
    proc.http = atoi(num);
    proc.n = (size_t)(num - proc.buf) - (ultima ? 1 : 0);
    proc.buf[proc.n] = '\0';
    proc.tipo = PROC_NADA;
    return true;
}

static bool sem_internet(int codigo)
{
    return codigo == 6 || codigo == 7 || codigo == 28;
}

static void falhar(OtaFalha f)
{
    etapa = OTA_FALHOU;
    falha = f;
}

// ------------------------------------------------------------------ busca

static const char *NOME_FALHA[] = {"nenhuma", "sem_internet", "sem_curl", "limite", "resposta",
                                   "sem_espaco", "rede", "defeito", "cartao", "cancelado"};

bool ota_buscar(Canal c, const char *versao_instalada)
{
    if (etapa == OTA_BUSCANDO || etapa == OTA_BAIXANDO || etapa == OTA_CONFERINDO)
        return false;
    canal = c;
    copiar(instalada, sizeof(instalada), versao_instalada);
    memset(&rel, 0, sizeof(rel));
    falha = OTA_FALHA_NENHUMA;
    char url[600];
    snprintf(url, sizeof(url), "%s/releases?per_page=30", api);
    const char *args[] = {"--max-time", OTA_BUSCA_TEMPO,
                          "-H", "Accept: application/vnd.github+json",
                          "-H", "X-GitHub-Api-Version: 2022-11-28",
                          "-w", "\n%{http_code}", url, NULL};
    t_busca = agora_ms();
    if (!lancar_curl(PROC_BUSCA, args)) {
        falhar(OTA_FALHA_SEM_CURL);
        return true;
    }
    etapa = OTA_BUSCANDO;
    return true;
}

static void terminar_busca(void)
{
    const char *resultado;
    if (proc.codigo == 127)
        falhar(OTA_FALHA_SEM_CURL);
    else if (sem_internet(proc.codigo))
        falhar(OTA_FALHA_SEM_INTERNET);
    else if (proc.codigo != 0 || proc.estourou)
        falhar(OTA_FALHA_RESPOSTA);
    else if (proc.http == 403 || proc.http == 429)
        falhar(OTA_FALHA_LIMITE);
    else if (proc.http != 200)
        falhar(OTA_FALHA_RESPOSTA);
    else {
        switch (atualizacao_escolher(proc.buf, proc.n, canal, instalada, &rel)) {
        case ESCOLHA_DISPONIVEL:
            etapa = OTA_DISPONIVEL;
            break;
        case ESCOLHA_EM_DIA:
            etapa = OTA_EM_DIA;
            break;
        default:
            falhar(OTA_FALHA_RESPOSTA);
        }
    }
    if (etapa == OTA_DISPONIVEL)
        resultado = "disponivel";
    else if (etapa == OTA_EM_DIA)
        resultado = "em_dia";
    else
        resultado = NOME_FALHA[falha];
    registro_resultado(ORIGEM, "atualizacao_verificada", resultado, agora_ms() - t_busca,
                       "canal=%s instalada=%s disponivel=%s curl=%d http=%d", canal_nome(canal), instalada,
                       rel.tag, proc.codigo, proc.http);
}

// ------------------------------------------------------------------ pasta

// pacote.info: tag, sha256 e tamanho da release a que o parcial pertence.
static bool info_confere(void)
{
    FILE *f = fopen(arq_info, "r");
    if (!f)
        return false;
    char tag[64] = "", hash[80] = "";
    long tam = -1;
    bool ok = fscanf(f, "%63s %79s %ld", tag, hash, &tam) == 3;
    fclose(f);
    return ok && strcmp(tag, rel.tag) == 0 && strcmp(hash, rel.sha256) == 0 && tam == rel.tamanho;
}

static bool info_gravar(void)
{
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.tmp", arq_info);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return false;
    bool ok = fprintf(f, "%s\n%s\n%ld\n", rel.tag, rel.sha256, rel.tamanho) > 0;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, arq_info) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

static void apagar_pacotes(void)
{
    remove(arq_parcial);
    remove(arq_pacote);
    remove(arq_info);
}

// O que ja esta no cartao desta release (parcial ou pacote).
static long long ja_baixado(void)
{
    if (!rel.tag[0] || !info_confere())
        return 0;
    long long p = tamanho_de(arq_pacote);
    if (p == rel.tamanho)
        return p;
    p = tamanho_de(arq_parcial);
    return p > 0 && p <= rel.tamanho ? p : 0;
}

bool ota_espaco_suficiente(long long livre)
{
    if (!rel.tag[0])
        return false;
    const char *env = getenv("INSERT_ESPACO_LIVRE");
    if (env && *env)
        livre = atoll(env);
    if (livre < 0) {
        // A pasta pode nao existir ainda: consulta a de cima.
        char alvo[512];
        copiar(alvo, sizeof(alvo), pasta);
        struct statvfs v;
        while (statvfs(alvo, &v) != 0) {
            char *barra = strrchr(alvo, '/');
            if (!barra || barra == alvo)
                return false;
            *barra = '\0';
        }
        livre = (long long)v.f_bavail * (long long)v.f_frsize;
    }
    return livre + ja_baixado() >= (long long)OTA_FOLGA * rel.tamanho;
}

// ------------------------------------------------------------------ download

static void comecar_conferencia(bool parcial)
{
    conferindo_parcial = parcial;
    fd_conf = open(parcial ? arq_parcial : arq_pacote, O_RDONLY | O_CLOEXEC);
    if (fd_conf < 0) {
        falhar(OTA_FALHA_CARTAO);
        return;
    }
    sha256_iniciar(&sha);
    conferidos = 0;
    t_conferir = agora_ms();
    etapa = OTA_CONFERINDO;
}

static void lancar_download(void)
{
    long long tem = tamanho_de(arq_parcial);
    antes_da_tentativa = tem > 0 ? tem : 0;
    const char *args[24];
    int k = 0;
    args[k++] = "--fail"; // erro HTTP nao vira conteudo do zip
    args[k++] = "--connect-timeout";
    args[k++] = OTA_CONECTAR_TEMPO;
    args[k++] = "--speed-limit";
    args[k++] = OTA_LENTO_BYTES;
    args[k++] = "--speed-time";
    args[k++] = OTA_LENTO_TEMPO;
    if (tem > 0) {
        args[k++] = "-C";
        args[k++] = "-";
    }
    args[k++] = "-o";
    args[k++] = arq_parcial;
    args[k++] = "-w";
    args[k++] = "\n%{http_code}";
    args[k++] = rel.url;
    args[k] = NULL;
    retomar_em = 0;
    if (!lancar_curl(PROC_DOWNLOAD, args))
        falhar(OTA_FALHA_SEM_CURL);
}

bool ota_baixar(void)
{
    if (!rel.tag[0] || proc.pid > 0 || etapa == OTA_BAIXANDO || etapa == OTA_CONFERINDO)
        return false;
    falha = OTA_FALHA_NENHUMA;
    if (mkdir(pasta, 0755) != 0 && errno != EEXIST) {
        falhar(OTA_FALHA_CARTAO);
        return true;
    }
    if (!info_confere()) {
        apagar_pacotes();
        if (!info_gravar()) {
            falhar(OTA_FALHA_CARTAO);
            return true;
        }
    }
    else if (tamanho_de(arq_parcial) > rel.tamanho) {
        remove(arq_parcial);
    }
    if (!ota_espaco_suficiente(-1)) {
        falhar(OTA_FALHA_SEM_ESPACO);
        return true;
    }
    sem_avanco = retomadas = 0;
    recomecou = false;
    t_download = agora_ms();
    if (tamanho_de(arq_pacote) == rel.tamanho) { // ja baixado antes: so confere
        baixados = rel.tamanho;
        comecar_conferencia(false);
        return true;
    }
    remove(arq_pacote);
    baixados = tamanho_de(arq_parcial) > 0 ? tamanho_de(arq_parcial) : 0;
    if (baixados == rel.tamanho) {
        comecar_conferencia(true);
        return true;
    }
    etapa = OTA_BAIXANDO;
    lancar_download();
    return true;
}

static void registrar_download(const char *resultado)
{
    registro_resultado(ORIGEM, "atualizacao_baixada", resultado, agora_ms() - t_download,
                       "tag=%s bytes=%lld total=%ld retomadas=%d curl=%d http=%d", rel.tag, baixados,
                       rel.tamanho, retomadas, proc.codigo, proc.http);
}

static void falhar_download(OtaFalha f)
{
    falhar(f);
    registrar_download(NOME_FALHA[f]);
}

// Erros em que vale esperar e retomar com -C -.
static bool transitorio(int codigo, int http)
{
    switch (codigo) {
    case 6:  // nao resolveu o nome
    case 7:  // nao conectou
    case 16: // HTTP/2
    case 18: // transferencia parcial
    case 28: // tempo esgotado ou lento demais
    case 35: // TLS
    case 52: // resposta vazia
    case 55: // envio
    case 56: // recebimento
    case 92: // HTTP/2 stream
        return true;
    case 22: // --fail: so os 5xx passam
        return http >= 500;
    default:
        return false;
    }
}

static void terminar_tentativa(void)
{
    long long tem = tamanho_de(arq_parcial);
    baixados = tem > 0 ? tem : 0;
    if (proc.codigo == 0) {
        if (baixados == rel.tamanho) {
            registrar_download("ok");
            comecar_conferencia(true);
            return;
        }
        if (baixados > rel.tamanho) {
            apagar_pacotes();
            falhar_download(OTA_FALHA_DEFEITO);
            return;
        }
        // Terminou sem erro mas curto: trata como queda e retoma.
    }
    else if (proc.codigo == 127) {
        falhar_download(OTA_FALHA_SEM_CURL);
        return;
    }
    else if (proc.codigo == 23) {
        falhar_download(OTA_FALHA_CARTAO);
        return;
    }
    else if (proc.codigo == 33 || proc.http == 416) {
        // O servidor nao aceita retomar (ou o parcial nao serve): recomeca
        // do zero, uma vez.
        if (recomecou) {
            falhar_download(OTA_FALHA_REDE);
            return;
        }
        recomecou = true;
        remove(arq_parcial);
        baixados = 0;
        lancar_download();
        return;
    }
    else if (!transitorio(proc.codigo, proc.http)) {
        falhar_download(proc.http == 404 || proc.http == 410 ? OTA_FALHA_RESPOSTA : OTA_FALHA_REDE);
        return;
    }

    if (baixados > antes_da_tentativa)
        sem_avanco = 0;
    else
        sem_avanco++;
    if (sem_avanco >= OTA_TENTATIVAS_SEM_AVANCO) {
        bool nada = baixados == 0 && sem_internet(proc.codigo);
        falhar_download(nada ? OTA_FALHA_SEM_INTERNET : OTA_FALHA_REDE);
        return;
    }
    retomadas++;
    retomar_em = agora_ms() + (long long)OTA_ESPERA_MS * (sem_avanco + 1);
}

// ------------------------------------------------------------------ conferir

static void conferir_pedaco(void)
{
    static unsigned char buf[OTA_CONFERIR_PEDACO];
    long long ini = agora_ms();
    bool fim = false;
    while (!fim && agora_ms() - ini < OTA_CONFERIR_MS) {
        ssize_t r = read(fd_conf, buf, sizeof(buf));
        if (r < 0 && errno == EINTR)
            continue;
        if (r < 0) {
            close(fd_conf);
            fd_conf = -1;
            falhar(OTA_FALHA_CARTAO);
            return;
        }
        if (r == 0) {
            fim = true; // arquivo curto: o tamanho nao confere abaixo
            break;
        }
        sha256_somar(&sha, buf, (size_t)r);
        conferidos += r;
        fim = conferidos > rel.tamanho; // maior que o esperado: nem precisa ler o resto
    }
    if (!fim && conferidos < rel.tamanho)
        return; // continua no proximo quadro

    close(fd_conf);
    fd_conf = -1;
    char hex[65];
    sha256_fim(&sha, hex);
    bool ok = conferidos == rel.tamanho && strcmp(hex, rel.sha256) == 0;
    if (ok && conferindo_parcial) {
        // So o arquivo inteiro e conferido ganha o nome final.
        int fd = open(arq_parcial, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            fsync(fd);
            close(fd);
        }
        ok = rename(arq_parcial, arq_pacote) == 0;
        if (!ok) {
            falhar(OTA_FALHA_CARTAO);
            registro_resultado(ORIGEM, "atualizacao_conferida", "cartao", agora_ms() - t_conferir,
                               "tag=%s", rel.tag);
            return;
        }
        sync();
    }
    registro_resultado(ORIGEM, "atualizacao_conferida", ok ? "ok" : "defeito", agora_ms() - t_conferir,
                       "tag=%s bytes=%lld esperado=%.12s obtido=%.12s", rel.tag, conferidos, rel.sha256, hex);
    if (ok) {
        etapa = OTA_BAIXADO;
        return;
    }
    apagar_pacotes();
    falhar(OTA_FALHA_DEFEITO);
}

// ------------------------------------------------------------------ laco

OtaEtapa ota_atualizar(void)
{
    switch (etapa) {
    case OTA_BUSCANDO:
        marcar_uso();
        if (ler_curl())
            terminar_busca();
        break;
    case OTA_BAIXANDO:
        marcar_uso();
        if (retomar_em) {
            if (agora_ms() >= retomar_em)
                lancar_download();
            break;
        }
        if (ler_curl())
            terminar_tentativa();
        else {
            long long tem = tamanho_de(arq_parcial);
            if (tem > 0)
                baixados = tem;
        }
        break;
    case OTA_CONFERINDO:
        conferir_pedaco();
        break;
    default:
        break;
    }
    return etapa;
}

void ota_cancelar(void)
{
    bool baixando = etapa == OTA_BAIXANDO;
    if (etapa != OTA_BUSCANDO && etapa != OTA_BAIXANDO && etapa != OTA_CONFERINDO)
        return;
    parar_curl();
    if (fd_conf >= 0) {
        close(fd_conf);
        fd_conf = -1;
    }
    retomar_em = 0;
    falhar(OTA_FALHA_CANCELADO);
    if (baixando)
        registrar_download("cancelado");
}

void ota_descartar(void)
{
    ota_cancelar();
    apagar_pacotes();
    rmdir(pasta); // so se vazia
    etapa = OTA_OCIOSO;
    falha = OTA_FALHA_NENHUMA;
}

OtaEtapa ota_etapa(void) { return etapa; }
OtaFalha ota_falha(void) { return falha; }
const Release *ota_release(void) { return rel.tag[0] ? &rel : NULL; }
long long ota_baixados(void) { return baixados; }
long long ota_conferidos(void) { return conferidos; }
const char *ota_pacote(void) { return arq_pacote; }
