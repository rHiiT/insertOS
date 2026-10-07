#!/usr/bin/env bash
# Faz o papel do orange_conectar.sh no simulador, sem mexer no Wi-Fi do PC.
# O orangeServidor roda de verdade, com o IP do PC na rede local: um celular
# na mesma rede abre a pagina pelo QR code da tela.
#
# Chamado pelo launcher (ORANGE_CONECTAR), com os mesmos argumentos do script
# do aparelho: <status-rede> <status-servidor> <estado-launcher> <recentes>.
# ORANGE_MODO=hotspot simula a primeira vez, com a rede do proprio console.
set -u

status=$1
status_servidor=$2
estado=$3
recentes=$4
modo=${ORANGE_MODO:-casa}
porta=${ORANGE_PORTA:-8080}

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

# Tempo de "ligar o Wi-Fi", para ver a tela de espera
if [ "$modo" = hotspot ]; then escrever etapa=rede modo=hotspot; else escrever etapa=rede; fi
sleep 1.5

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
    escrever etapa=pronto modo=hotspot rede=OrangeOS-1A2B senha=k7mxq2pazr "url=http://$ip:$porta"
else
    escrever etapa=pronto modo=casa "rede=$(iwgetid -r 2> /dev/null || echo Wi-Fi de casa)" "url=http://$ip:$porta"
fi
echo "[simulador] Conectar celular: http://$ip:$porta (PIN na tela)" >&2

wait "$servidor"
servidor=""
escrever etapa=erro "erro=O servidor parou."
while :; do sleep 1; done
