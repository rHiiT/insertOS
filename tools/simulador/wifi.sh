#!/bin/sh
# Faz o papel do insert_wifi.sh no simulador, sem mexer no Wi-Fi do PC: redes
# ficticias, com os mesmos arquivos de status e atrasos parecidos com os do
# aparelho. O launcher chama este script quando INSERT_WIFI aponta para ele.
#
# Senha certa de todas as redes com senha: cartucho123
# "Sinal Fraco" nunca responde (testa o "nao respondeu", depois de
# INSERT_WIFI_ESPERA segundos, 8 por padrao; no aparelho sao ate 20).
#
# Estado (interruptor, redes salvas, rede conectada) fica em
# $INSERT_DADOS/wifi/, como o system.json e o wpa_supplicant.conf no cartao.
#
# Sem uso, desliga sozinho como no aparelho: o mesmo vigia
# (insert_wifi_vigia.sh) e a mesma marca /tmp/insert_wifi_uso. Para testar
# sem esperar 5 min: INSERT_WIFI_OCIOSO_S=<segundos>.
set -u

status=/tmp/insert_wifi
redes=/tmp/insert_wifi_redes
dados=${INSERT_DADOS:-/tmp/insertos-simulador}/wifi
espera=${INSERT_WIFI_ESPERA:-8}
senha_certa=cartucho123
mkdir -p "$dados"

# nome|seguranca|nivel do sinal (0 a 3). POSIX sh: o launcher roda "sh <script>".
REDES='Casa|senha|3
Vizinho 5G|senha|2
Café da Esquina|aberta|2
NET_2G_A1B2|senha|1
Apartamento 302|senha|1
Biblioteca Pública|aberta|1
Sinal Fraco|senha|0'


hex() { printf '%s' "$1" | od -An -tx1 -v | tr -d ' \n'; }

# Marca o uso e inicia o vigia de inatividade do aparelho (sai se ja houver um)
vigiar() {
    : > /tmp/insert_wifi_uso
    vigia="$(dirname "$0")/../../static/build/.tmp_update/script/network/insert_wifi_vigia.sh"
    setsid sh "$vigia" "$0" < /dev/null > /dev/null 2>&1 &
}

ligado=$(cat "$dados/ligado" 2> /dev/null || echo 0)
conectada=$(cat "$dados/conectada" 2> /dev/null || true) # hex
touch "$dados/salvas"                                    # "<hex>\t<senha>" por linha
etapa=desligado
ssid=""
ip=""
busca=0
falha=""
alvo=""

escrever() {
    printf 'ligado=%s\netapa=%s\nssid=%s\nip=%s\nbusca=%s\n' "$ligado" "$etapa" "$ssid" "$ip" "$busca" > "$status.tmp"
    [ -n "$falha" ] && printf 'falha=%s\nalvo=%s\n' "$falha" "$alvo" >> "$status.tmp"
    mv -f "$status.tmp" "$status"
}

ler_estado() {
    if [ "$ligado" != 1 ]; then
        etapa=desligado
        ssid=""
        ip=""
    elif [ -n "$conectada" ]; then
        etapa=conectado
        ssid=$conectada
        ip=192.168.0.42
    else
        etapa=desconectado
        ssid=""
        ip=""
    fi
}

salva() { grep -q "^$1	" "$dados/salvas"; }

escanear() {
    busca=1
    escrever
    sleep 2.5
    : > "$redes.tmp"
    printf '%s\n' "$REDES" | while IFS='|' read -r nome seg nivel; do
        h=$(hex "$nome")
        s=0
        salva "$h" && s=1
        printf '%s\t%s\t%s\t%s\n' "$nivel" "$seg" "$s" "$h" >> "$redes.tmp"
    done
    sort -n -r -s -k1,1 "$redes.tmp" > "$redes"
    rm -f "$redes.tmp"
    busca=0
}

comando=${1:-}
[ $# -gt 0 ] && shift
case "$comando" in
ligar)
    ligado=1
    echo 1 > "$dados/ligado"
    etapa=ligando
    escrever
    vigiar
    sleep 1.5
    ler_estado
    escanear
    # Entra sozinho na primeira rede salva (todas as ficticias estao ao alcance)
    primeira=$(head -n 1 "$dados/salvas" | cut -f 1)
    if [ -n "$primeira" ] && [ "$primeira" != "$(hex 'Sinal Fraco')" ]; then
        etapa=conectando
        ssid=$primeira
        escrever
        sleep 2
        conectada=$primeira
        echo "$conectada" > "$dados/conectada"
    fi
    ler_estado
    escrever
    ;;
desligar)
    # "desligar sem_uso <s>": o vigia, depois de <s> segundos sem uso
    [ "${1:-}" = sem_uso ] && echo "[simulador] Wi-Fi: ${2:-?} s sem uso, desligando" >&2
    etapa=desligando
    escrever
    sleep 1
    ligado=0
    echo 0 > "$dados/ligado"
    rm -f "$dados/conectada" "$redes"
    conectada=""
    ler_estado
    escrever
    ;;
escanear)
    ler_estado
    if [ "$ligado" = 1 ]; then
        escanear
    else
        rm -f "$redes"
    fi
    escrever
    ;;
estado)
    ler_estado
    escrever
    ;;
conectar)
    nome=$1
    h=$(hex "$nome")
    if [ $# -ge 2 ]; then
        senha=$2
    else
        senha=$(grep "^$h	" "$dados/salvas" | cut -f 2-)
    fi
    seg=$(printf '%s\n' "$REDES" | awk -F '|' -v n="$nome" '$1 == n { print $2 }')
    [ -n "$seg" ] || seg=aberta
    etapa=conectando
    ssid=$h
    escrever
    if [ "$ligado" != 1 ]; then
        ligado=1
        echo 1 > "$dados/ligado"
    fi
    vigiar
    if [ "$nome" = "Sinal Fraco" ]; then
        sleep "$espera"
        falha=sem_resposta
        alvo=$h
        ler_estado
    elif [ "$seg" = senha ] && [ "$senha" != "$senha_certa" ]; then
        sleep 4
        falha=senha_errada
        alvo=$h
        ler_estado
    else
        sleep 3
        conectada=$h
        echo "$h" > "$dados/conectada"
        # Grava so depois de conectar, como o script do aparelho
        grep -v "^$h	" "$dados/salvas" > "$dados/salvas.tmp"
        printf '%s\t%s\n' "$h" "$senha" >> "$dados/salvas.tmp"
        mv -f "$dados/salvas.tmp" "$dados/salvas"
        ler_estado
    fi
    escrever
    ;;
esquecer)
    h=$(hex "$1")
    sleep 0.5
    grep -v "^$h	" "$dados/salvas" > "$dados/salvas.tmp"
    mv -f "$dados/salvas.tmp" "$dados/salvas"
    if [ "$conectada" = "$h" ]; then
        conectada=""
        rm -f "$dados/conectada"
    fi
    ler_estado
    escrever
    ;;
*)
    echo "uso: $0 ligar|desligar|escanear|estado|conectar <ssid> [senha]|esquecer <ssid>" >&2
    exit 2
    ;;
esac
