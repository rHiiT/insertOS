#!/bin/sh
# Diagnostico do aparelho: o que o kernel e o hardware oferecem, para decidir
# com dados (perfis de desempenho, suspensao, memoria). Roda uma vez por boot,
# em segundo plano (runtime.sh), e grava logs/diagnostico.txt.
#
# So le: nao muda nada no sistema. Cada secao tem titulo; o que faltar
# (arquivo, comando) aparece como "(indisponivel)" e o script segue.
#
# INSERT_DIAGNOSTICO troca o arquivo de saida (teste no PC).

SAIDA=${INSERT_DIAGNOSTICO:-/mnt/SDCARD/.tmp_update/logs/diagnostico.txt}

secao() {
    printf '\n===== %s =====\n' "$1"
}

# Conteudo de cada arquivo que existir, com o nome antes
arquivos() {
    achou=0
    for a in "$@"; do
        [ -f "$a" ] || continue
        achou=1
        printf '%s: ' "$a"
        cat "$a" 2> /dev/null || echo "(sem leitura)"
    done
    [ $achou -eq 1 ] || echo "(indisponivel)"
}

# Saida de um comando, se ele existir
comando() {
    if command -v "$1" > /dev/null 2>&1; then
        "$@" 2> /dev/null || echo "(falhou: $*)"
    else
        echo "(indisponivel: $1)"
    fi
}

diagnostico() {
    echo "insertOS - diagnostico do aparelho"
    secao "Data"
    comando date
    arquivos /proc/uptime

    secao "Kernel"
    comando uname -a
    arquivos /proc/version /proc/cmdline

    secao "Firmware"
    # O mesmo que o Onion confere: a versao gravada pela Miyoo (util_netcheck.sh)
    # e a lib do firmware novo que o install.sh exige
    if [ -x /etc/fw_printenv ]; then
        printf 'miyoo_version: '
        /etc/fw_printenv miyoo_version 2> /dev/null || echo "(sem leitura)"
    else
        echo "fw_printenv: (indisponivel)"
    fi
    if [ -f /customer/lib/libpadsp.so ]; then
        echo "/customer/lib/libpadsp.so: presente"
    else
        echo "/customer/lib/libpadsp.so: ausente"
    fi
    arquivos /tmp/deviceModel /mnt/SDCARD/.tmp_update/onionVersion/version.txt /mnt/SDCARD/.tmp_update/onionVersion/base.txt
    echo

    secao "CPU (/proc/cpuinfo)"
    arquivos /proc/cpuinfo

    secao "Nucleos (online)"
    arquivos /sys/devices/system/cpu/online /sys/devices/system/cpu/possible /sys/devices/system/cpu/present
    for c in /sys/devices/system/cpu/cpu[0-9]*; do
        [ -d "$c" ] || continue
        arquivos "$c/online"
    done

    secao "cpufreq"
    achou=0
    for d in /sys/devices/system/cpu/cpu[0-9]*/cpufreq /sys/devices/system/cpu/cpufreq/policy[0-9]*; do
        [ -d "$d" ] || continue
        achou=1
        echo "-- $d"
        for f in scaling_available_governors scaling_governor scaling_available_frequencies \
            cpuinfo_min_freq cpuinfo_max_freq cpuinfo_cur_freq scaling_min_freq scaling_max_freq \
            scaling_cur_freq scaling_driver affected_cpus related_cpus; do
            [ -f "$d/$f" ] && printf '%s: %s\n' "$f" "$(cat "$d/$f" 2> /dev/null)"
        done
        [ -f "$d/stats/time_in_state" ] && {
            echo "stats/time_in_state:"
            cat "$d/stats/time_in_state" 2> /dev/null
        }
    done
    [ $achou -eq 1 ] || echo "(indisponivel)"
    echo "cpuclock (PLL, MHz): $(comando cpuclock)"

    secao "Energia (/sys/power)"
    arquivos /sys/power/state /sys/power/mem_sleep /sys/power/disk /sys/power/wakeup_count /sys/power/autosleep

    secao "Bateria e fontes (/sys/class/power_supply)"
    achou=0
    for p in /sys/class/power_supply/*; do
        [ -d "$p" ] || continue
        achou=1
        echo "-- $p"
        for f in "$p"/*; do
            [ -f "$f" ] && printf '%s: %s\n' "$(basename "$f")" "$(cat "$f" 2> /dev/null)"
        done
    done
    [ $achou -eq 1 ] || echo "(indisponivel)"
    arquivos /tmp/percBat
    if [ -x /customer/app/axp_test ]; then
        printf 'axp_test: '
        (cd /customer/app && ./axp_test 2> /dev/null) || echo "(falhou)"
    fi

    secao "Memoria (/proc/meminfo)"
    arquivos /proc/meminfo

    secao "Swap e zram"
    arquivos /proc/swaps
    achou=0
    for z in /sys/block/zram*; do
        [ -d "$z" ] || continue
        achou=1
        echo "-- $z"
        for f in disksize comp_algorithm mm_stat orig_data_size compr_data_size max_comp_streams; do
            [ -f "$z/$f" ] && printf '%s: %s\n' "$f" "$(cat "$z/$f" 2> /dev/null)"
        done
    done
    [ $achou -eq 1 ] || echo "zram: (indisponivel)"

    secao "Modulos"
    if command -v lsmod > /dev/null 2>&1; then
        lsmod 2> /dev/null || arquivos /proc/modules
    else
        arquivos /proc/modules
    fi

    secao "Fim"
    comando date
}

mkdir -p "$(dirname "$SAIDA")" 2> /dev/null
diagnostico > "$SAIDA.novo" 2>&1
mv -f "$SAIDA.novo" "$SAIDA" 2> /dev/null
