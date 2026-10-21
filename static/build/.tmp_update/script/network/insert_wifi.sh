#!/bin/sh
# Wi-Fi do insertOS (Ajustes > Wi-Fi): cliente na wlan0, para a internet do
# console (capas do SteamGridDB, hora). O launcher chama um comando por vez,
# em segundo plano, e le o resultado em dois arquivos:
#
#   /tmp/insert_wifi (chave=valor por linha, reescrito a cada mudanca):
#     ligado=0|1    interruptor (o "wifi" do system.json, que o boot respeita)
#     etapa=desligado|ligando|desligando|desconectado|conectando|conectado|erro
#     ssid=<hex>    rede conectada ou que se tenta (bytes em hex: qualquer nome)
#     ip=<ip>       com etapa=conectado
#     busca=0|1     procurando redes agora
#     falha=senha_errada|sem_resposta e alvo=<hex>: so no fim de um "conectar"
#                   que nao deu certo (etapa volta a ser o estado real)
#   /tmp/insert_wifi_redes (uma rede por linha, da mais forte para a mais fraca):
#     <nivel 0-3>\t<aberta|senha>\t<salva 0|1>\t<ssid em hex>
#
# Uso: insert_wifi.sh ligar | desligar | escanear | estado
#      insert_wifi.sh conectar <ssid> [senha]   (sem senha: rede salva ou aberta)
#      insert_wifi.sh esquecer <ssid>
#      insert_wifi.sh vigiar   (inicia o vigia de inatividade, se nao estiver rodando)
#
# Sem uso, o Wi-Fi desliga sozinho: ligar e conectar iniciam o
# insert_wifi_vigia.sh, que chama "desligar sem_uso" depois de
# INSERT_WIFI_OCIOSO_S s (300) sem a marca de uso /tmp/insert_wifi_uso. Quem
# usa a internet cria a marca (": > /tmp/insert_wifi_uso"): a busca de capas,
# a tela do Wi-Fi aberta e, quando existir, o download de atualizacao.
#
# A rede so e gravada em /appconfigs/wpa_supplicant.conf depois de conectar:
# uma senha errada nao apaga a que funcionava. SSID gravado em hex, como o
# insertServidor faz (o insert_conectar.sh le hex ou aspas).
#
# O chip faz cliente (wlan0) ou hotspot (wlan1), nao os dois: o Conectar
# celular desliga o cliente ao abrir e o religa ao fechar.

sysdir=/mnt/SDCARD/.tmp_update
miyoodir=/mnt/SDCARD/miyoo
wpa_conf=/appconfigs/wpa_supplicant.conf
# wpa_cli do cartao (vem no pacote, junto do wpa_supplicant) ou o do firmware
wpa_cli_bin=/mnt/SDCARD/miyoo/app/wpa_cli
[ -x $wpa_cli_bin ] || wpa_cli_bin=/customer/app/wpa_cli
wpa_cli="$wpa_cli_bin -p /var/run/wpa_supplicant -i wlan0"
status=/tmp/insert_wifi
redes=/tmp/insert_wifi_redes
uso=/tmp/insert_wifi_uso # marca de uso para o vigia (insert_wifi_vigia.sh)
espera_conexao=20 # s ate desistir de associar a rede
espera_ip=15      # s ate desistir do endereco (DHCP)
espera_salva=15   # ao ligar, s esperando entrar sozinho numa rede salva ao alcance

# wpa_supplicant e udhcpc nao podem herdar o libpadsp.so (travava apps: ver
# libpadspblocker em update_networking.sh)
unset LD_PRELOAD
export LD_LIBRARY_PATH="/lib:/config/lib:$miyoodir/lib:$sysdir/lib:$sysdir/lib/parasyte"
export PATH="$sysdir/bin:$PATH"

logfile=insert_wifi
. $sysdir/script/network/log_rede.sh
# Registro de uso (docs/registro.md): ligar, desligar, conectar e esquecer
if [ -f $sysdir/script/registro.sh ]; then
    . $sysdir/script/registro.sh
else
    registro() { :; }
    registro_ms() { echo 0; }
fi

# Tab de verdade: o awk do busybox do firmware nao entende '\t' em -F (nao
# separava os campos: scan_results virava 0 redes e a rede salva nao era achada)
TAB=$(printf '\t')

ligado=0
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

# ------------------------------------------------------------------ texto
# SSID e uma sequencia de bytes (pode ter acento, espaco, aspas): tudo que
# circula entre script e launcher vai em hex. awk em C: um byte por caractere.

para_hex() {
    printf '%s\n' "$1" | LC_ALL=C awk 'BEGIN { for (i = 1; i < 256; i++) ord[sprintf("%c", i)] = i }
        { for (i = 1; i <= length($0); i++) printf "%02x", ord[substr($0, i, 1)] }'
}

# Funcao awk que desfaz o escape do wpa_cli (\xNN, \\, \", \n, \t) e devolve hex
AWK_HEX='BEGIN { for (i = 1; i < 256; i++) ord[sprintf("%c", i)] = i }
function hexdesc(s,    i, c, o) {
    o = ""
    for (i = 1; i <= length(s); i++) {
        c = substr(s, i, 1)
        if (c == "\\" && i < length(s)) {
            c = substr(s, ++i, 1)
            if (c == "x") { o = o tolower(substr(s, i + 1, 2)); i += 2; continue }
            if (c == "n") c = "\n"; else if (c == "r") c = "\r"; else if (c == "t") c = "\t"; else if (c == "e") c = sprintf("%c", 27)
        }
        o = o sprintf("%02x", ord[c])
    }
    return o
}'

# SSIDs das redes salvas no conf, em hex, um por linha
salvas_hex() {
    [ -f $wpa_conf ] || return
    LC_ALL=C awk "$AWK_HEX"'
        /^[ \t]*ssid=/ {
            v = $0; sub(/^[ \t]*ssid=/, "", v); sub(/[ \t\r]*$/, "", v)
            if (v ~ /^"/) { sub(/^"/, "", v); sub(/"$/, "", v); print hexdesc(v) }
            else print tolower(v)
        }' $wpa_conf
}

# --------------------------------------------------------------- sistema

radio_ligado() {
    ifconfig wlan0 > /dev/null 2>&1 && pgrep wpa_supplicant > /dev/null
}

ip_wlan0() {
    ifconfig wlan0 2> /dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p'
}

# Interruptor: chave "wifi" do system.json (o runtime.sh liga o Wi-Fi no boot
# por ela, em update_networking.sh). Grava no system.json do cartao e na copia
# por aparelho (config/system/<uuid>.json), que o boot copia por cima.
ajuste_wifi() {
    v=$(/customer/app/jsonval wifi 2> /dev/null)
    [ -n "$v" ] || v=$(sed -n 's/^[[:space:]]*"wifi":[[:space:]]*\([0-9]*\).*/\1/p' /mnt/SDCARD/system.json 2> /dev/null)
    [ "$v" = 1 ] && echo 1 || echo 0
}

gravar_ajuste() {
    for f in /mnt/SDCARD/system.json "$sysdir/config/system/$(cat /tmp/deviceSN 2> /dev/null).json"; do
        [ -f "$f" ] || continue
        sed "s/^\([[:space:]]*\"wifi\":[[:space:]]*\)[0-9][0-9]*/\1$1/" "$f" > "$f.tmp" && mv -f "$f.tmp" "$f"
    done
    sync
}

# O wpa_cli fala com o wpa_supplicant pelo ctrl_interface do conf
garantir_conf() {
    if [ ! -s $wpa_conf ]; then
        cp -f $sysdir/res/wpa_supplicant.reset $wpa_conf
    elif ! grep -q '^ctrl_interface=' $wpa_conf; then
        { echo "ctrl_interface=/var/run/wpa_supplicant"; cat $wpa_conf; } > $wpa_conf.tmp && mv -f $wpa_conf.tmp $wpa_conf
    fi
}

# Mesma sequencia do wifi_on do update_networking.sh
ligar_radio() {
    garantir_conf
    if ! ifconfig wlan0 > /dev/null 2>&1; then
        roda /customer/app/axp_test wifion
        sleep 2
    fi
    roda ifconfig wlan0 up
    # Subiu com um conf sem ctrl_interface (antigo): sem ele o wpa_cli nao fala
    if pgrep wpa_supplicant > /dev/null && ! $wpa_cli status > /dev/null 2>&1; then
        pkill -9 wpa_supplicant
        sleep 1
    fi
    if ! pgrep wpa_supplicant > /dev/null; then
        roda $miyoodir/app/wpa_supplicant -B -D nl80211 -iwlan0 -c $wpa_conf
        sleep 1
    fi
    retrato_rede
    pgrep udhcpc > /dev/null || udhcpc -i wlan0 -s /etc/init.d/udhcpc.script > /dev/null 2>&1 &
    iw dev wlan0 set power_save off 2> /dev/null
    radio_ligado
}

# Novo endereco depois de trocar de rede: o udhcpc antigo guardava o da anterior
renovar_ip() {
    pkill -9 udhcpc
    ip addr flush dev wlan0 2> /dev/null || ifconfig wlan0 0.0.0.0
    udhcpc -i wlan0 -s /etc/init.d/udhcpc.script > /dev/null 2>&1 &
}

# Estado real da conexao (etapa, ssid, ip); o interruptor vem do system.json
ler_estado() {
    ligado=$(ajuste_wifi)
    ip=""
    if ! radio_ligado; then
        etapa=desligado
        ssid=""
        return
    fi
    st=$($wpa_cli status 2> /dev/null)
    wpa=$(printf '%s\n' "$st" | sed -n 's/^wpa_state=//p')
    ssid=$(printf '%s\n' "$st" | sed -n 's/^ssid=//p' | LC_ALL=C awk "$AWK_HEX"'
        { print hexdesc($0) }')
    case "$wpa" in
    COMPLETED)
        ip=$(ip_wlan0)
        [ -n "$ip" ] && etapa=conectado || etapa=conectando
        ;;
    AUTHENTICATING | ASSOCIATING | ASSOCIATED | 4WAY_HANDSHAKE | GROUP_HANDSHAKE)
        etapa=conectando
        ;;
    *)
        etapa=desconectado
        ssid=""
        ;;
    esac
}

# Id da rede (no wpa_supplicant em execucao) com o SSID em hex $1
id_da_rede() {
    $wpa_cli list_networks 2> /dev/null | LC_ALL=C awk -F "$TAB" -v alvo="$1" "$AWK_HEX"'
        NR > 1 && hexdesc($2) == alvo { print $1; exit }'
}

# A rede de nome $1 (texto) aparece no ultimo scan com senha (WPA/RSN/SAE)?
rede_com_senha() {
    [ -f /tmp/insert_wifi_bruto ] || return 1
    while IFS=$TAB read -r _ _ _ flags nome; do
        [ "$nome" = "$1" ] || continue
        case "$flags" in *WPA* | *RSN* | *SAE*) return 0 ;; esac
    done < /tmp/insert_wifi_bruto
    return 1
}

# Tira do conf os blocos network={...} com o SSID em hex $1
remover_do_conf() {
    [ -f $wpa_conf ] || return
    LC_ALL=C awk -v alvo="$1" "$AWK_HEX"'
        /^[ \t]*network=\{/ { dentro = 1; bloco = $0 "\n"; tira = 0; next }
        dentro {
            bloco = bloco $0 "\n"
            if ($0 ~ /^[ \t]*ssid=/) {
                v = $0; sub(/^[ \t]*ssid=/, "", v); sub(/[ \t\r]*$/, "", v)
                if (v ~ /^"/) { sub(/^"/, "", v); sub(/"$/, "", v); v = hexdesc(v) } else v = tolower(v)
                if (v == alvo) tira = 1
            }
            if ($0 ~ /^[ \t]*\}/) { dentro = 0; if (!tira) { printf "%s", bloco; vazia = 0 } }
            next
        }
        # sem linhas em branco seguidas (sobravam no lugar dos blocos tirados)
        !($0 ~ /^[ \t\r]*$/ && vazia) { print; vazia = $0 ~ /^[ \t\r]*$/ }' $wpa_conf > $wpa_conf.tmp && mv -f $wpa_conf.tmp $wpa_conf
}

# Grava a rede que acabou de conectar (substitui a anterior de mesmo nome)
gravar_rede() {
    remover_do_conf "$1"
    {
        printf '\nnetwork={\n\tssid=%s\n' "$1"
        if [ -n "$2" ]; then printf '\tpsk="%s"\n' "$2"; else printf '\tkey_mgmt=NONE\n'; fi
        printf '}\n'
    } >> $wpa_conf
    chmod 600 $wpa_conf
    sync
}

# Vigia de inatividade (insert_wifi_vigia.sh): marca o uso de agora e inicia
# o vigia, que sai sozinho se ja houver um. Sessao propria (setsid): nao morre
# junto com o grupo do launcher nem prende o comando que o iniciou.
vigiar() {
    : > $uso
    vigia=$sysdir/script/network/insert_wifi_vigia.sh
    [ -f $vigia ] || return
    if command -v setsid > /dev/null 2>&1; then
        setsid sh $vigia "$0" < /dev/null > /dev/null 2>&1 &
    else
        sh $vigia "$0" < /dev/null > /dev/null 2>&1 &
    fi
}

# -------------------------------------------------------------- comandos

escanear() {
    busca=1
    escrever
    roda $wpa_cli scan
    # A busca leva de 2 a 4 s; os resultados vao chegando
    sleep 3
    # Saida crua e salvas para o launcher montar a lista (wifi.c): o awk do
    # busybox do firmware devolvia a lista vazia. Copia no log para o
    # diagnostico.
    $wpa_cli scan_results > /tmp/insert_wifi_bruto.tmp 2>&1
    mv -f /tmp/insert_wifi_bruto.tmp /tmp/insert_wifi_bruto
    salvas_hex > /tmp/insert_wifi_salvas 2> /dev/null
    cp -f /tmp/insert_wifi_bruto $sysdir/logs/insert_wifi_scan.txt 2> /dev/null
    log "scan_results: $(wc -l < /tmp/insert_wifi_bruto) linhas"
    salvas=$(salvas_hex | tr '\n' ' ')
    LC_ALL=C awk -F "$TAB" -v salvas=" $salvas" "$AWK_HEX"'
        # bssid / frequencia / sinal / flags / ssid. Sem nome (oculta) e WEP ficam de fora.
        NR > 1 && $5 != "" && $4 !~ /WEP/ {
            h = hexdesc($5); s = $3 + 0
            if (!(h in sinal) || s > sinal[h]) { sinal[h] = s; seg[h] = $4 ~ /WPA|RSN|SAE/ ? "senha" : "aberta" }
        }
        END {
            for (h in sinal) {
                s = sinal[h]
                # dBm (negativo) ou qualidade 0-100, conforme o driver
                if (s < 0) n = s >= -55 ? 3 : s >= -67 ? 2 : s >= -78 ? 1 : 0
                else n = s >= 75 ? 3 : s >= 50 ? 2 : s >= 25 ? 1 : 0
                printf "%d\t%d\t%s\t%d\t%s\n", (s < 0 ? s : s - 100), n, seg[h], (index(salvas, " " h " ") > 0), h
            }
        }' < /tmp/insert_wifi_bruto | sort -n -r | cut -f 2- > $redes.tmp
    mv -f $redes.tmp $redes
    busca=0
}

ligar() {
    log "Wi-Fi: ligando (wpa_cli: $wpa_cli_bin)"
    gravar_ajuste 1
    ligado=1
    etapa=ligando
    ssid=""
    escrever
    vigiar
    if ! ligar_radio; then
        log "Wi-Fi: wpa_supplicant nao subiu"
        etapa=erro
        escrever
        return
    fi
    ler_estado
    escanear
    ler_estado
    escrever
    # Rede salva ao alcance: o wpa_supplicant entra sozinho; espera um pouco
    # para a tela ja mostrar "Conectado"
    grep -q "	1	" $redes 2> /dev/null || return
    i=0
    while [ $i -lt $espera_salva ] && [ "$etapa" != conectado ]; do
        sleep 1
        ler_estado
        escrever
        i=$((i + 1))
    done
}

desligar() {
    log "Wi-Fi: desligando"
    gravar_ajuste 0
    ligado=0
    etapa=desligando
    escrever
    pkill -9 udhcpc
    pkill -9 wpa_supplicant
    /customer/app/axp_test wifioff > /dev/null
    rm -f $redes /tmp/insert_wifi_bruto /tmp/insert_wifi_salvas
    etapa=desligado
    ssid=""
    ip=""
    escrever
}

# conectar <ssid> [senha]: com senha (ou rede nova), cria a rede so no
# wpa_supplicant em execucao; grava no conf apenas se conectar.
conectar() {
    alvo=$(para_hex "$1")
    senha=$2
    ligado=1
    etapa=conectando
    ssid=$alvo
    ip=""
    escrever
    log "Wi-Fi: conectando a $1"
    if [ "$(ajuste_wifi)" != 1 ]; then gravar_ajuste 1; fi
    vigiar
    if ! radio_ligado && ! ligar_radio; then
        etapa=erro
        escrever
        return
    fi
    salva=$(id_da_rede "$alvo")
    nova=0
    # Rede com senha que nao esta salva e veio sem senha: criar com key_mgmt NONE
    # nunca associa (dava "sem resposta"). Pede a senha em vez de tentar.
    if [ $# -lt 2 ] && [ -z "$salva" ] && rede_com_senha "$1"; then
        log "Wi-Fi: $1: nao esta salva e precisa de senha"
        resultado=senha_errada
        falha=senha_errada
        ler_estado
        escrever
        return
    fi
    if [ $# -ge 2 ] || [ -z "$salva" ]; then
        nova=1
        id=$($wpa_cli add_network | tail -n 1)
        $wpa_cli set_network "$id" ssid "$alvo" > /dev/null
        if [ -n "$senha" ]; then
            $wpa_cli set_network "$id" psk "\"$senha\"" > /dev/null
        else
            $wpa_cli set_network "$id" key_mgmt NONE > /dev/null
        fi
    else
        id=$salva
    fi
    $wpa_cli select_network "$id" > /dev/null

    # Associa: senha errada aparece como TEMP-DISABLED (falhas de autenticacao)
    # ou como handshake que nunca completa
    resultado=sem_resposta
    handshake=0
    i=0
    while [ $i -lt $((espera_conexao * 2)) ]; do
        sleep 0.5
        i=$((i + 1))
        wpa=$($wpa_cli status 2> /dev/null | sed -n 's/^wpa_state=//p')
        case "$wpa" in
        COMPLETED)
            resultado=ok
            break
            ;;
        4WAY_HANDSHAKE | GROUP_HANDSHAKE) handshake=1 ;;
        esac
        if $wpa_cli list_networks 2> /dev/null | grep "^$id	" | grep -q TEMP-DISABLED; then
            resultado=senha_errada
            break
        fi
    done
    [ $resultado = sem_resposta ] && [ $handshake -eq 1 ] && [ -n "$senha" ] && resultado=senha_errada

    if [ $resultado = ok ]; then
        renovar_ip
        i=0
        while [ $i -lt $espera_ip ] && [ -z "$(ip_wlan0)" ]; do
            sleep 1
            i=$((i + 1))
        done
        [ -n "$(ip_wlan0)" ] || resultado=sem_resposta
    fi

    if [ $resultado = ok ]; then
        if [ $nova -eq 1 ]; then
            gravar_rede "$alvo" "$senha"
            [ -n "$salva" ] && $wpa_cli remove_network "$salva" > /dev/null
        fi
        $wpa_cli enable_network all > /dev/null # select_network desliga as outras
        ler_estado
        log "Wi-Fi: conectado a $1 ($ip)"
    else
        log "Wi-Fi: $1: $resultado"
        [ $nova -eq 1 ] && $wpa_cli remove_network "$id" > /dev/null
        $wpa_cli enable_network all > /dev/null
        $wpa_cli reconnect > /dev/null # volta para a rede salva de antes, se houver
        falha=$resultado
        ler_estado
    fi
    escrever
}

esquecer() {
    alvo=$(para_hex "$1")
    log "Wi-Fi: esquecendo $1"
    remover_do_conf "$alvo"
    sync
    if radio_ligado; then
        id=$(id_da_rede "$alvo")
        while [ -n "$id" ]; do
            $wpa_cli remove_network "$id" > /dev/null
            id=$(id_da_rede "$alvo")
        done
    fi
    ler_estado
    escrever
}

comando=$1
[ $# -gt 0 ] && shift
t0=$(registro_ms)
case "$comando" in
ligar)
    ligar
    [ "$etapa" = erro ] && reg=erro || reg=ok
    registro wifi ligar "resultado=$reg" "etapa=$etapa" "ms=$(($(registro_ms) - t0))"
    ;;
desligar)
    # "desligar sem_uso <s>": o vigia, depois de <s> segundos sem uso
    if [ "$1" = sem_uso ]; then
        log "Wi-Fi: ${2:-?} s sem uso"
        desligar
        registro wifi desligado_sem_uso "parado_s=${2:-0}" "ms=$(($(registro_ms) - t0))"
    else
        desligar
        registro wifi desligar "ms=$(($(registro_ms) - t0))"
    fi
    ;;
escanear)
    ler_estado
    if [ "$etapa" != desligado ]; then
        escanear
        ler_estado
    else
        rm -f $redes
    fi
    escrever
    ;;
estado)
    ler_estado
    escrever
    ;;
conectar)
    if [ -n "$1" ]; then
        resultado=erro # o radio nao ligou: conectar() sai antes de tentar
        conectar "$@"
        # ok, senha_errada, sem_resposta ou erro; a senha nunca vai para o registro
        registro wifi conectar "rede=$1" "resultado=$resultado" "nova=${nova:-0}" "ms=$(($(registro_ms) - t0))"
    fi
    ;;
esquecer)
    if [ -n "$1" ]; then
        esquecer "$1"
        registro wifi esquecer "rede=$1"
    fi
    ;;
vigiar)
    # Boot com o Wi-Fi ligado (update_networking.sh): o status para o vigia
    [ -f $status ] || {
        ler_estado
        escrever
    }
    [ "$(ajuste_wifi)" = 1 ] && vigiar
    ;;
*)
    echo "uso: $0 ligar|desligar|escanear|estado|conectar <ssid> [senha]|esquecer <ssid>|vigiar" >&2
    exit 2
    ;;
esac
