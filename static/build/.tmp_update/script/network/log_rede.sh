#!/bin/sh
# Log dos scripts de rede do insertOS (insert_wifi.sh, insert_conectar.sh),
# sempre ligado: o log.sh do Onion so grava com config/.logging, e sem ele
# uma falha no aparelho (Wi-Fi sem redes, hotspot que nao sobe) nao deixa
# rastro. Tamanho limitado: passou de 256 KiB, vira <nome>.log.1.
#
# Uso: logfile=<nome>; . log_rede.sh; log "texto"; roda <comando> [args]

log() {
    mkdir -p $sysdir/logs
    f=$sysdir/logs/$logfile.log
    if [ -f "$f" ] && [ "$(wc -c < "$f")" -gt 262144 ]; then
        mv -f "$f" "$f.1"
    fi
    echo "($logfile) $(date +"%Y-%m-%d %H:%M:%S"): $*" >> "$f"
}

# Roda o comando e grava a linha de comando, o codigo de saida e a saida
# (primeiras linhas). Devolve o codigo do comando.
roda() {
    saida=$("$@" 2>&1)
    codigo=$?
    log "\$ $* -> $codigo$(printf '%s' "$saida" | head -n 8 | tr '\n' '|' | sed 's/^/: /;s/|$//')"
    return $codigo
}

# Retrato da rede para o log: interfaces, processos e o radio
retrato_rede() {
    log "interfaces: $(ls /sys/class/net 2> /dev/null | tr '\n' ' ')"
    log "processos: $(ps 2> /dev/null | grep -E 'wpa_supplicant|hostapd|dnsmasq|udhcpc' | grep -v grep | awk '{print $NF}' | tr '\n' ' ')"
    roda iw dev
}
