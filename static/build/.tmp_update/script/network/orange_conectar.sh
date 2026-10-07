#!/bin/sh
# Tela "Conectar celular" do OrangeOS: liga a rede, sobe o orangeServidor e
# espera o launcher fechar a tela (SIGTERM). Ao sair, devolve o Wi-Fi como
# estava.
#
# Rede: com uma rede salva em /appconfigs/wpa_supplicant.conf (a pagina do
# celular grava a de casa), tenta entrar nela; sem rede salva, ou se ela nao
# responder, o console cria a propria rede (hotspot), com nome e senha
# proprios do aparelho.
#
# Uso: orange_conectar.sh <status-rede> <status-servidor> <estado-launcher> <recentes>
#
# <status-rede> e lido pelo launcher, chave=valor por linha:
#   etapa=rede|pronto|erro, modo=casa|hotspot, rede=<ssid>, senha=<hotspot>,
#   url=http://<ip>, erro=<mensagem>
#   Enquanto a rede sobe (etapa=rede): fase=casa com espera=<s> (procurando a
#   rede salva, rede=<ssid salvo>) ou fase=hotspot; aviso=<ssid> nao respondeu
#   quando a de casa falhou e o console caiu para a propria rede.

sysdir=/mnt/SDCARD/.tmp_update
miyoodir=/mnt/SDCARD/miyoo
config=$sysdir/config
wpa_conf=/appconfigs/wpa_supplicant.conf
hotspot_ip=192.168.100.100
espera_casa=20 # segundos ate desistir da rede de casa

export LD_LIBRARY_PATH="/lib:/config/lib:$miyoodir/lib:$sysdir/lib"
export PATH="$sysdir/bin:$PATH"

status=$1
status_servidor=$2
estado=$3
recentes=$4

logfile=orange_conectar
. $sysdir/script/log.sh

escrever() {
    printf '%s\n' "$@" > "$status.tmp"
    mv -f "$status.tmp" "$status"
}

ip_wlan0() {
    ifconfig wlan0 2> /dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p'
}

wifi_estava_ligado=0
pgrep wpa_supplicant > /dev/null && [ -n "$(ip_wlan0)" ] && wifi_estava_ligado=1
modo=""
servidor=""
aviso="" # motivo de ter caido para o hotspot, mostrado pela tela

cliente_wifi() {
    ifconfig wlan0 up
    pkill -9 wpa_supplicant
    pkill -9 udhcpc
    $miyoodir/app/wpa_supplicant -B -D nl80211 -iwlan0 -c $wpa_conf
    udhcpc -i wlan0 -s /etc/init.d/udhcpc.script > /dev/null 2>&1 &
    iw dev wlan0 set power_save off
}

encerrar() {
    trap - TERM INT
    log "Conectar: encerrando ($modo)"
    [ -n "$servidor" ] && kill "$servidor" 2> /dev/null && wait "$servidor"
    if [ "$modo" = hotspot ]; then
        pkill -9 hostapd
        pkill -9 dnsmasq
        ifconfig wlan1 down 2> /dev/null
    fi
    if [ $wifi_estava_ligado -eq 1 ]; then
        [ "$modo" = hotspot ] && cliente_wifi
    else
        pkill -9 wpa_supplicant
        pkill -9 udhcpc
        /customer/app/axp_test wifioff > /dev/null
    fi
    rm -f "$status" "$status.tmp"
    exit 0
}
trap encerrar TERM INT

ligar_radio() {
    if ! ifconfig wlan0 > /dev/null 2>&1; then
        /customer/app/axp_test wifion > /dev/null
        sleep 2
    fi
}

# SSID da rede salva. O orangeServidor grava em hex (ssid=4361736121); um
# conf antigo pode ter aspas (ssid="Casa"). Em hex, o awk monta os bytes.
ssid_salvo() {
    v=$(sed -n 's/^[[:space:]]*ssid=//p' $wpa_conf 2> /dev/null | head -n 1)
    case "$v" in
    \"*)
        v=${v#\"}
        printf '%s' "${v%\"}"
        ;;
    *)
        printf '%s\n' "$v" | LC_ALL=C awk '{
            h = "0123456789abcdef"; s = tolower($0)
            for (i = 1; i < length(s); i += 2)
                printf "%c", (index(h, substr(s, i, 1)) - 1) * 16 + index(h, substr(s, i + 1, 1)) - 1
        }'
        ;;
    esac
}

tentar_casa() {
    grep -q "network=" $wpa_conf 2> /dev/null || return 1
    salva=$(ssid_salvo)
    escrever etapa=rede
    ligar_radio
    [ $wifi_estava_ligado -eq 1 ] || cliente_wifi
    # A tela mostra a rede procurada e conta os segundos ate desistir
    escrever etapa=rede modo=casa fase=casa "rede=$salva" "espera=$espera_casa"
    i=0
    while [ $i -lt $espera_casa ]; do
        ip=$(ip_wlan0)
        if [ -n "$ip" ]; then
            modo=casa
            rede=$(iw dev wlan0 link | sed -n 's/^[[:space:]]*SSID: //p')
            return 0
        fi
        sleep 1
        i=$((i + 1))
    done
    log "Conectar: rede de casa nao respondeu em ${espera_casa}s"
    aviso="${salva:-A rede de casa} não respondeu"
    return 1
}

# Nome e senha do hotspot ficam no cartao: o celular lembra da rede na
# proxima vez. Senha sem caracteres ambiguos (l, 1, 0, o), para digitar.
credenciais_hotspot() {
    arq=$config/orange_hotspot
    if [ ! -s $arq ]; then
        sufixo=$(tr -d ':' < /sys/class/net/wlan0/address 2> /dev/null | tail -c 5 | tr 'a-f' 'A-F')
        [ -n "$sufixo" ] || sufixo=$(tr -dc 'A-F0-9' < /dev/urandom | head -c 4)
        senha=$(tr -dc 'a-km-np-z2-9' < /dev/urandom | head -c 10)
        printf 'rede=OrangeOS-%s\nsenha=%s\n' "$sufixo" "$senha" > $arq
    fi
    rede=$(sed -n 's/^rede=//p' $arq)
    senha=$(sed -n 's/^senha=//p' $arq)
}

ligar_hotspot() {
    escrever etapa=rede modo=hotspot fase=hotspot "aviso=$aviso"
    ligar_radio
    credenciais_hotspot
    sed -e "s/^ssid=.*/ssid=$rede/" -e "s/^wpa_passphrase=.*/wpa_passphrase=$senha/" \
        $config/hostapd.conf > /tmp/orange_hostapd.conf

    pkill -9 wpa_supplicant
    pkill -9 udhcpc
    pkill -9 hostapd
    pkill -9 dnsmasq
    ifconfig wlan0 down 2> /dev/null
    ifconfig wlan1 up 2> /dev/null
    sleep 1
    ifconfig wlan1 $hotspot_ip netmask 255.255.255.0
    dnsmasq --conf-file=$config/dnsmasq.conf -u root &
    hostapd -i wlan1 /tmp/orange_hostapd.conf > /dev/null 2>&1 &
    sleep 1
    modo=hotspot
    if ! pgrep hostapd > /dev/null; then
        log "Conectar: hostapd nao subiu"
        return 1
    fi
    ip=$hotspot_ip
}

log "Conectar: iniciando"
if ! tentar_casa; then
    if ! ligar_hotspot; then
        escrever etapa=erro "erro=Não deu para ligar o Wi-Fi."
        encerrar
    fi
fi
log "Conectar: $modo em $ip ($rede)"

$sysdir/bin/orangeServidor --roms /mnt/SDCARD/Roms --web $sysdir/res/conectar \
    --fonte $sysdir/res/fonts/DepartureMono-Regular.otf --estado "$estado" --recentes "$recentes" \
    --wifi $wpa_conf --chave $config/steamgriddb.key --status "$status_servidor" --porta 80 \
    --ca $sysdir/etc/ssl/cacert.pem --res $sysdir/res &
servidor=$!

if [ "$modo" = hotspot ]; then
    escrever etapa=pronto modo=hotspot "rede=$rede" "senha=$senha" "url=http://$ip" "aviso=$aviso"
else
    escrever etapa=pronto modo=casa "rede=$rede" "url=http://$ip"
fi

# O sinal interrompe o wait e roda encerrar(); se o servidor cair sozinho, avisa.
wait $servidor
servidor=""
escrever etapa=erro "erro=O servidor parou."
while :; do sleep 1; done
