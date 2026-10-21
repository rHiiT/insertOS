#!/bin/sh
# Tela "Conectar celular" do insertOS: cria a rede do console (hotspot), sobe
# o insertServidor e espera o launcher fechar a tela (SIGTERM). Ao sair,
# devolve o Wi-Fi como estava.
#
# Rede: sempre a propria do console, com nome e senha do aparelho (o celular
# entra nela pelo QR code). Internet (Wi-Fi de casa) e outra coisa, nos
# Ajustes; o chip faz cliente (wlan0) ou hotspot (wlan1), um por vez: se o
# Wi-Fi de casa estava ligado, ele cai enquanto a tela esta aberta e volta ao
# fechar.
#
# Uso: insert_conectar.sh <status-rede> <status-servidor> <estado-launcher> <recentes>
#
# <status-rede> e lido pelo launcher, chave=valor por linha:
#   etapa=rede|pronto|erro, rede=<ssid>, senha=<hotspot>, url=http://<ip>,
#   na_rede=1 (um celular ja entrou na rede: a tela troca do QR da rede para o
#   da pagina), erro=<mensagem>

sysdir=/mnt/SDCARD/.tmp_update
miyoodir=/mnt/SDCARD/miyoo
config=$sysdir/config
wpa_conf=/appconfigs/wpa_supplicant.conf
hotspot_ip=192.168.100.100
# Celular entrou na rede: o dnsmasq cria a marca ao entregar o IP (ver
# ligar_hotspot); o script do dnsmasq so age depois de armado
marca_dhcp=/tmp/insert_celular_na_rede
armado_dhcp=/tmp/insert_dhcp_armado
script_dhcp=/tmp/insert_dhcp_evento.sh

# parasyte: a libatomic.so.1 do hostapd e do iw (como no update_networking.sh)
export LD_LIBRARY_PATH="/lib:/config/lib:$miyoodir/lib:$sysdir/lib:$sysdir/lib/parasyte"
export PATH="$sysdir/bin:$PATH"
# hostapd, dnsmasq e wpa_supplicant nao podem herdar o libpadsp.so (ver
# libpadspblocker em update_networking.sh)
unset LD_PRELOAD

status=$1
status_servidor=$2
estado=$3
recentes=$4

logfile=insert_conectar
. $sysdir/script/network/log_rede.sh
# Registro de uso (docs/registro.md): hotspot no ar (quanto levou) e tela fechada
if [ -f $sysdir/script/registro.sh ]; then
    . $sysdir/script/registro.sh
else
    registro() { :; }
    registro_ms() { echo 0; }
fi
t_inicio=$(registro_ms)

escrever() {
    printf '%s\n' "$@" > "$status.tmp"
    mv -f "$status.tmp" "$status"
}

# Interruptor de Ajustes > Wi-Fi (chave "wifi" do system.json, ver insert_wifi.sh):
# ligado, o cliente volta ao fechar a tela, mesmo que ainda nao tivesse rede.
wifi_estava_ligado=0
v=$(/customer/app/jsonval wifi 2> /dev/null)
[ -n "$v" ] || v=$(sed -n 's/^[[:space:]]*"wifi":[[:space:]]*\([0-9]*\).*/\1/p' /mnt/SDCARD/system.json 2> /dev/null)
[ "$v" = 1 ] && wifi_estava_ligado=1
hotspot=0 # 1 depois de derrubar o cliente Wi-Fi para subir o hotspot
servidor=""
vigia="" # processo que espera o celular entrar na rede

cliente_wifi() {
    ifconfig wlan0 up
    pkill -9 wpa_supplicant
    pkill -9 udhcpc
    $miyoodir/app/wpa_supplicant -B -D nl80211 -iwlan0 -c $wpa_conf
    udhcpc -i wlan0 -s /etc/init.d/udhcpc.script > /dev/null 2>&1 &
    iw dev wlan0 set power_save off
}

# Desliga o hotspot e devolve o Wi-Fi como estava antes da tela abrir
desfazer_rede() {
    if [ $hotspot -eq 1 ]; then
        pkill -9 hostapd
        pkill -9 dnsmasq
        ifconfig wlan1 down 2> /dev/null
        rm -f $marca_dhcp $armado_dhcp $script_dhcp
    fi
    if [ $wifi_estava_ligado -eq 1 ]; then
        [ $hotspot -eq 1 ] && cliente_wifi
    else
        pkill -9 wpa_supplicant
        pkill -9 udhcpc
        /customer/app/axp_test wifioff > /dev/null
    fi
    hotspot=0
}

encerrar() {
    trap - TERM INT
    log "Conectar: encerrando"
    registro conectar conectar_fechado "ms=$(($(registro_ms) - t_inicio))"
    [ -n "$vigia" ] && kill "$vigia" 2> /dev/null
    [ -n "$servidor" ] && kill "$servidor" 2> /dev/null && wait "$servidor"
    desfazer_rede
    rm -f "$status" "$status.tmp"
    exit 0
}
trap encerrar TERM INT

ligar_radio() {
    if ! ifconfig wlan0 > /dev/null 2>&1; then
        roda /customer/app/axp_test wifion
        sleep 2
    fi
    retrato_rede
}

# Nome e senha do hotspot ficam no cartao: o celular lembra da rede na
# proxima vez. Senha sem caracteres ambiguos (l, 1, 0, o), para digitar.
credenciais_hotspot() {
    arq=$config/insert_hotspot
    if [ ! -s $arq ]; then
        sufixo=$(tr -d ':' < /sys/class/net/wlan0/address 2> /dev/null | tail -c 5 | tr 'a-f' 'A-F')
        [ -n "$sufixo" ] || sufixo=$(tr -dc 'A-F0-9' < /dev/urandom | head -c 4)
        senha=$(tr -dc 'a-km-np-z2-9' < /dev/urandom | head -c 10)
        printf 'rede=insertOS-%s\nsenha=%s\n' "$sufixo" "$senha" > $arq
    fi
    rede=$(sed -n 's/^rede=//p' $arq)
    senha=$(sed -n 's/^senha=//p' $arq)
}

ligar_hotspot() {
    escrever etapa=rede
    ligar_radio
    credenciais_hotspot
    sed -e "s/^ssid=.*/ssid=$rede/" -e "s/^wpa_passphrase=.*/wpa_passphrase=$senha/" \
        $config/hostapd.conf > /tmp/insert_hostapd.conf

    # Daqui em diante encerrar() desfaz o hotspot e devolve o cliente Wi-Fi
    hotspot=1
    pkill -9 wpa_supplicant
    pkill -9 udhcpc
    pkill -9 hostapd
    pkill -9 dnsmasq
    roda ifconfig wlan0 down
    roda ifconfig wlan1 up
    sleep 1
    roda ifconfig wlan1 $hotspot_ip netmask 255.255.255.0
    # DNS do portal cativo: todo nome resolve para o console. O teste de
    # internet do celular (captive.apple.com, connectivitycheck.gstatic.com)
    # cai no insertServidor, que o manda para a pagina, e o sistema abre a
    # janela de login de rede sozinho. "insertos.lan" e o endereco da pagina.
    # Na linha de comando, e nao no dnsmasq.conf, para valer tambem em cartoes
    # com o conf antigo.
    # Aviso na hora em que o celular recebe o IP (add) ou renova o de outra
    # vez (old). Na partida o dnsmasq chama o script com "old" para cada lease
    # guardado no cartao: so vale depois de armado, com o hostapd no ar. Em
    # /tmp, que aceita chmod +x (o cartao e FAT).
    rm -f $marca_dhcp $armado_dhcp
    cat > $script_dhcp << FIM
#!/bin/sh
[ -e $armado_dhcp ] || exit 0
case "\$1" in add | old) : > $marca_dhcp ;; esac
FIM
    chmod +x $script_dhcp
    dnsmasq --conf-file=$config/dnsmasq.conf -u root --address=/#/$hotspot_ip \
        --dhcp-script=$script_dhcp >> $sysdir/logs/insert_dnsmasq.log 2>&1 &
    hostapd -i wlan1 /tmp/insert_hostapd.conf > $sysdir/logs/insert_hostapd.log 2>&1 &
    sleep 1
    if ! pgrep hostapd > /dev/null; then
        log "Conectar: hostapd nao subiu (saida em logs/insert_hostapd.log)"
        retrato_rede
        return 1
    fi
    : > $armado_dhcp
    ip=$hotspot_ip
}

log "Conectar: iniciando"
if ! ligar_hotspot; then
    # A tela mostra o erro ate o launcher fechar (SIGTERM roda encerrar)
    desfazer_rede
    escrever etapa=erro "erro=Não deu para criar a rede do console."
    registro conectar hotspot_no_ar resultado=erro motivo=hostapd "ms=$(($(registro_ms) - t_inicio))"
    while :; do sleep 1; done
fi
log "Conectar: hotspot em $ip ($rede)"
registro conectar hotspot_no_ar resultado=ok "wifi_de_casa=$wifi_estava_ligado" "ms=$(($(registro_ms) - t_inicio))"

# A pagina tambem guarda redes Wi-Fi (o mesmo conf do insert_wifi.sh), mostra
# as capturas de tela (MENU + R1), baixa os registros num zip e acerta o
# relogio e o fuso (config/.tz) pela hora do celular; o que muda o sistema
# vai para logs/insertServidor.log. Com --raiz, mostra o estado do console,
# recebe a BIOS do GBA e prepara atualizacoes do insertOS (rotas_sistema.c).
# --portal: portal cativo; celulares novos pedem para entrar e o launcher
# responde (A/B) em --resposta; os permitidos ficam em config/insert_celulares.
mkdir -p $sysdir/logs
$sysdir/bin/insertServidor --roms /mnt/SDCARD/Roms --web $sysdir/res/conectar \
    --fonte $sysdir/res/fonts/DepartureMono-Regular.otf --estado "$estado" --recentes "$recentes" \
    --chave $config/steamgriddb.key --status "$status_servidor" --porta 80 --res $sysdir/res \
    --fotos /mnt/SDCARD/Screenshots --logs $sysdir/logs \
    --log $sysdir/logs/insertServidor.log --fuso $config/.tz --relogio --raiz /mnt/SDCARD \
    --portal --celulares $config/insert_celulares --resposta /tmp/insert_conectar_resposta \
    --leases $config/dhcp.leases &
servidor=$!

pronto() { escrever etapa=pronto "rede=$rede" "senha=$senha" "url=http://$ip" "$@"; }
pronto

# A tela mostra um QR por vez: o da rede ate o celular entrar nela, depois o
# da pagina. "Entrou" = o dnsmasq entregou um IP (marca do script de DHCP,
# na hora) ou, se o script nao rodar, uma entrada completa (flags 0x2) do
# wlan1 na tabela ARP, que so aparece quando o celular fala com o console
# (DNS, teste de internet) e chega a levar segundos. O dhcp.leases nao serve:
# fica no cartao e guarda celulares de outras vezes. Num processo a parte,
# sem a trap do encerrar, para o wait do servidor seguir atendendo ao SIGTERM
# na hora.
(
    trap - TERM INT
    origem=""
    while [ -z "$origem" ]; do
        if [ -e $marca_dhcp ]; then
            origem=dhcp
        elif awk '$3 == "0x2" && $6 == "wlan1" { achou = 1 } END { exit !achou }' /proc/net/arp 2> /dev/null; then
            origem=arp
        else
            usleep 250000 2> /dev/null || sleep 1
        fi
    done
    pronto na_rede=1
    log "Conectar: celular na rede ($origem)"
    registro conectar celular_na_rede "origem=$origem" "ms=$(($(registro_ms) - t_inicio))"
) &
vigia=$!

# O sinal interrompe o wait e roda encerrar(); se o servidor cair sozinho, avisa.
wait $servidor
servidor=""
kill "$vigia" 2> /dev/null
vigia=""
escrever etapa=erro "erro=O servidor parou."
registro conectar servidor_caiu resultado=falha
while :; do sleep 1; done
