#!/usr/bin/env bash
# Faz o papel do insert_conectar.sh no simulador, sem mexer no Wi-Fi do PC.
# O insertServidor roda de verdade, com o IP do PC na rede local: um celular
# na mesma rede abre a pagina pelo QR code da tela (o QR da rede mostra a
# rede ficticia do console, que no PC nao existe).
#
# Chamado pelo launcher (INSERT_CONECTAR), com os mesmos argumentos do script
# do aparelho: <status-rede> <status-servidor> <estado-launcher> <recentes>.
# INSERT_FALHA=1 simula o hotspot sem subir (tela de erro). INSERT_NA_REDE=<s>
# simula o celular entrando na rede depois de <s> segundos (padrao 6; 0 nunca).
set -u

status=$1
status_servidor=$2
estado=$3
recentes=$4
porta=${INSERT_PORTA:-8080}

escrever() {
    printf '%s\n' "$@" > "$status.tmp"
    mv -f "$status.tmp" "$status"
}

servidor=""
vigia=""
encerrar() {
    [ -n "$vigia" ] && kill "$vigia" 2> /dev/null
    [ -n "$servidor" ] && kill "$servidor" 2> /dev/null && wait "$servidor"
    rm -f "$status"
    exit 0
}
trap encerrar TERM INT

# Tempo para ver a tela de espera, como o aparelho criando a rede
escrever etapa=rede
sleep 2
if [ "${INSERT_FALHA:-0}" = 1 ]; then
    escrever etapa=erro "erro=Não deu para criar a rede do console."
    while :; do sleep 1; done
fi

ip=$(hostname -I 2> /dev/null | awk '{print $1}')
[ -n "$ip" ] || ip=127.0.0.1

# Pedidos do celular no terminal do simulador (metodo, caminho, status).
# Relogio: sem --relogio e com INSERT_RELOGIO_ARQ, o servidor nunca mexe no
# relogio do PC; so anota em relogio.txt o que faria. Redes Wi-Fi, fuso,
# registros e capturas de tela ficam na pasta de dados do simulador. A BIOS
# escreve so no cartao falso ($INSERT_DADOS/cartao). Sem --portal: no PC o
# DNS e outro. Para ver a aprovacao do celular (A/B na tela), aponte
# INSERT_ARP para uma tabela ARP falsa com o IP do celular.
mkdir -p "$INSERT_DADOS/logs" "$INSERT_DADOS/Screenshots" "$INSERT_DADOS/cartao"
INSERT_LOG_ACESSO=/dev/stderr INSERT_RELOGIO_ARQ="$INSERT_DADOS/relogio.txt" \
    "$INSERT_SERVIDOR" --roms "$INSERT_ROMS" --web "$INSERT_RAIZ/src/insertServidor/res/conectar" \
    --fonte "$INSERT_RAIZ/static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf" \
    --estado "$estado" --recentes "$recentes" --chave "$INSERT_DADOS/steamgriddb.key" \
    --status "$status_servidor" --porta "$porta" --res "$INSERT_RAIZ/src/insertLauncher/res" \
    --fotos "$INSERT_DADOS/Screenshots" --logs "$INSERT_DADOS/logs" \
    --log "$INSERT_DADOS/logs/insertServidor.log" --fuso "$INSERT_DADOS/tz" \
    --raiz "$INSERT_DADOS/cartao" \
    --celulares "$INSERT_DADOS/celulares" --resposta /tmp/insert_conectar_resposta &
servidor=$!

pronto() { escrever etapa=pronto rede=insertOS-1A2B senha=k7mxq2pazr "url=http://$ip:$porta" "$@"; }
pronto
echo "[simulador] Conectar celular: http://$ip:$porta (PIN na tela)" >&2

# No aparelho, o insert_conectar.sh ve o celular na tabela ARP; aqui, o tempo
espera=${INSERT_NA_REDE:-6}
if [ "$espera" -gt 0 ]; then
    (
        trap - TERM INT
        sleep "$espera"
        pronto na_rede=1
    ) &
    vigia=$!
fi

wait "$servidor"
servidor=""
[ -n "$vigia" ] && kill "$vigia" 2> /dev/null
escrever etapa=erro "erro=O servidor parou."
while :; do sleep 1; done
