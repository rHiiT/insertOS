#!/bin/sh
# Vigia do Wi-Fi de casa (cliente, wlan0): desliga o Wi-Fi depois de
# INSERT_WIFI_OCIOSO_S segundos (300 por padrao) ligado e sem uso, como o
# "desligar" de Ajustes > Wi-Fi (interruptor do system.json incluido: o boot
# nao religa). Wi-Fi ligado gasta muita bateria no Miyoo.
#
# Uso: insert_wifi_vigia.sh <script-do-wifi>
#   O insert_wifi.sh (ou o wifi.sh do simulador) o inicia ao ligar e ao
#   conectar; um so por vez (pid em /tmp/insert_wifi_vigia.pid). Ao fim da
#   espera ele chama "<script-do-wifi> desligar sem_uso <segundos parado>".
#
# Uso = a marca /tmp/insert_wifi_uso existir: quem usa a internet a cria
# (": > /tmp/insert_wifi_uso" ou touch) e o vigia a apaga quando a ve, zerando
# a contagem. Hoje criam a marca: ligar e conectar, a busca de capas do
# SteamGridDB (sgdb.c) e a tela Ajustes > Wi-Fi aberta (wifi.c); o download de
# atualizacao, quando existir, deve cria-la a cada pedaco baixado.
# Existencia, e nao a data do arquivo: o relogio muda (NTP, a hora do celular
# no Conectar) e uma data comparada com "agora" daria um salto. O tempo parado
# soma a diferenca do /proc/uptime entre duas voltas, que nunca volta atras.
#
# Com a tela Conectar celular aberta (/tmp/insert_conectar existe), o chip
# esta no hotspot e o cliente esta fora: a contagem fica em zero e recomeca
# quando a tela fecha e devolve o Wi-Fi.
#
# Custo: acorda a cada 30 s (um "sleep"), le dois arquivos em /tmp e volta a
# dormir. Sai sozinho quando o Wi-Fi e desligado por outro caminho.

script=$1
status=/tmp/insert_wifi
uso=/tmp/insert_wifi_uso
pidf=/tmp/insert_wifi_vigia.pid
conectar=/tmp/insert_conectar

ocioso=${INSERT_WIFI_OCIOSO_S:-300}
case $ocioso in
'' | *[!0-9]*) ocioso=300 ;;
esac
[ "$ocioso" -gt 0 ] || ocioso=300
# 30 s por volta; com um tempo curto (testes), um terco dele
passo=30
[ "$ocioso" -lt 90 ] && passo=$((ocioso / 3))
[ "$passo" -ge 1 ] || passo=1

[ -n "$script" ] || exit 2

# Um vigia por vez: o do pid salvo ainda roda (e e mesmo um vigia)?
if read -r p 2> /dev/null < $pidf && [ -n "$p" ] && grep -q insert_wifi_vigia "/proc/$p/cmdline" 2> /dev/null; then
    exit 0
fi
echo $$ > $pidf
sair() {
    read -r p 2> /dev/null < $pidf && [ "$p" = $$ ] && rm -f $pidf
    exit 0
}
trap sair TERM INT

# Segundos desde o boot em $agora, sem processo novo
ler_uptime() {
    read -r agora _ < /proc/uptime 2> /dev/null || agora=0
    agora=${agora%.*}
}

# Interruptor em $ligado, pelo status do script. Sem o arquivo (o launcher o
# apaga por um instante ao dar um comando), vale o que ja se sabia.
ler_ligado() {
    [ -f $status ] || return
    while IFS='=' read -r k v; do
        [ "$k" = ligado ] && ligado=$v
    done < $status
}

ligado=1
parado=0
ler_uptime
antes=$agora
while :; do
    sleep $passo
    ler_ligado
    [ "$ligado" = 1 ] || break # desligado pela tela, pelo menu rapido...
    ler_uptime
    passou=$((agora - antes))
    antes=$agora
    [ $passou -ge 0 ] || passou=0
    if [ -e $uso ]; then
        rm -f $uso
        parado=0
    elif [ -e $conectar ]; then
        parado=0
    else
        parado=$((parado + passou))
    fi
    if [ $parado -ge "$ocioso" ]; then
        sh "$script" desligar sem_uso $parado
        break
    fi
done
sair
