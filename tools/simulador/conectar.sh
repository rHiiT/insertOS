#!/usr/bin/env bash
# Faz o papel do orange_conectar.sh no simulador, sem mexer no Wi-Fi do PC.
# O orangeServidor roda de verdade, com o IP do PC na rede local: um celular
# na mesma rede abre a pagina pelo QR code da tela.
#
# Chamado pelo launcher (ORANGE_CONECTAR), com os mesmos argumentos do script
# do aparelho: <status-rede> <status-servidor> <estado-launcher> <recentes>.
# ORANGE_MODO=hotspot simula a primeira vez, com a rede do proprio console;
# ORANGE_MODO=queda simula a rede de casa sem responder: a busca dura
# ORANGE_ESPERA segundos (20, como no aparelho) e o console cai para o hotspot.
set -u

status=$1
status_servidor=$2
estado=$3
recentes=$4
modo=${ORANGE_MODO:-casa}
porta=${ORANGE_PORTA:-8080}
espera=${ORANGE_ESPERA:-20}
wpa_conf=${ORANGE_DADOS:-/nao-existe}/wpa_supplicant.conf

escrever() {
    printf '%s\n' "$@" > "$status.tmp"
    mv -f "$status.tmp" "$status"
}

servidor=""
encerrar() {
    [ -n "$servidor" ] && kill "$servidor" 2> /dev/null && wait "$servidor"
    rm -f "$status"
    exit 0
}
trap encerrar TERM INT

# Mesma leitura do orange_conectar.sh: SSID em hex (como o servidor grava) ou entre aspas
ssid_salvo() {
    v=$(sed -n 's/^[[:space:]]*ssid=//p' "$wpa_conf" 2> /dev/null | head -n 1)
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
salva=$(ssid_salvo)
[ -n "$salva" ] || salva=Casa

# As fases do aparelho, com tempos para ver cada tela de espera
aviso=""
escrever etapa=rede
sleep 0.5
case "$modo" in
hotspot)
    escrever etapa=rede modo=hotspot fase=hotspot
    sleep 1.5
    ;;
queda)
    escrever etapa=rede modo=casa fase=casa "rede=$salva" "espera=$espera"
    sleep "$espera"
    aviso="$salva não respondeu"
    modo=hotspot
    escrever etapa=rede modo=hotspot fase=hotspot "aviso=$aviso"
    sleep 1.5
    ;;
*)
    escrever etapa=rede modo=casa fase=casa "rede=$salva" "espera=$espera"
    sleep 1.5
    ;;
esac

ip=$(hostname -I 2> /dev/null | awk '{print $1}')
[ -n "$ip" ] || ip=127.0.0.1

# Pedidos do celular no terminal do simulador (metodo, caminho, status)
ORANGE_LOG_ACESSO=/dev/stderr "$ORANGE_SERVIDOR" --roms "$ORANGE_ROMS" --web "$ORANGE_RAIZ/src/orangeServidor/res/conectar" \
    --fonte "$ORANGE_RAIZ/static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf" \
    --estado "$estado" --recentes "$recentes" --wifi "$ORANGE_DADOS/wpa_supplicant.conf" \
    --chave "$ORANGE_DADOS/steamgriddb.key" --status "$status_servidor" --porta "$porta" \
    --ca "$ORANGE_RAIZ/static/build/.tmp_update/etc/ssl/cacert.pem" --res "$ORANGE_RAIZ/src/orangeLauncher/res" &
servidor=$!

if [ "$modo" = hotspot ]; then
    escrever etapa=pronto modo=hotspot rede=OrangeOS-1A2B senha=k7mxq2pazr "url=http://$ip:$porta" "aviso=$aviso"
else
    escrever etapa=pronto modo=casa "rede=$(iwgetid -r 2> /dev/null || echo Wi-Fi de casa)" "url=http://$ip:$porta"
fi
echo "[simulador] Conectar celular: http://$ip:$porta (PIN na tela)" >&2

wait "$servidor"
servidor=""
escrever etapa=erro "erro=O servidor parou."
while :; do sleep 1; done
