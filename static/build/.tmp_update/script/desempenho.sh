#!/bin/sh
# Economia fixa do processador: sem perfis para escolher.
#
#   desempenho.sh aplicar [rom]   aplica a economia (o argumento e ignorado)
#
# Quem chama: o runtime.sh, no boot, ao abrir um jogo e ao voltar a
# biblioteca (apps e emuladores mexem no governor). GB, GBC, GBA e PICO-8
# rodam bem a 800 MHz; o ondemand sobe ate la so quando a cena pesa, o que
# poupa bateria (antes o padrao ia ate 1,2 GHz e ficava em 1,0-1,1 GHz).
#
# O processador (SSD202D, dois Cortex-A7) muda pelo cpufreq do kernel: o
# governor e a frequencia maxima (scaling_max_freq). Nunca acima de
# cpuinfo_max_freq, o maximo de fabrica do kernel (1,2 GHz): nada de
# overclock (o cpuclock do Onion mexe direto no PLL e passa disso).
#
# INSERT_CPUFREQ troca o caminho (teste no PC com uma pasta falsa: nada de
# /sys de verdade).

CPUFREQ=${INSERT_CPUFREQ:-/sys/devices/system/cpu/cpu0/cpufreq}
GOVERNOR=ondemand
ECONOMIA_MAX=800000 # kHz: 2/3 do maximo de fabrica

# Registro de uso (docs/registro.md): so quando algo muda de fato. O ultimo
# teto aplicado fica em /tmp (INSERT_PERFIL_ATUAL no PC).
ATUAL=${INSERT_PERFIL_ATUAL:-/tmp/insert_perfil_atual}
if [ -f "${0%/*}/registro.sh" ]; then
    . "${0%/*}/registro.sh"
else
    registro() { :; }
fi

ler() {
    cat "$CPUFREQ/$1" 2> /dev/null
}

economia() {
    max=$(ler cpuinfo_max_freq)
    if [ -z "$max" ]; then
        echo "desempenho: sem cpufreq em $CPUFREQ" >&2
        return 1
    fi
    alvo=$ECONOMIA_MAX
    [ "$alvo" -gt "$max" ] && alvo=$max
    min=$(ler cpuinfo_min_freq)
    [ -n "$min" ] && [ "$alvo" -lt "$min" ] && alvo=$min

    # Governor so se o kernel tiver; sem ele, fica o atual e vale so o teto
    if grep -qw "$GOVERNOR" "$CPUFREQ/scaling_available_governors" 2> /dev/null; then
        echo "$GOVERNOR" > "$CPUFREQ/scaling_governor" 2> /dev/null
    fi
    echo "$alvo" > "$CPUFREQ/scaling_max_freq" 2> /dev/null
    echo "desempenho: economia ($GOVERNOR, ate $alvo kHz)"
    antes=""
    [ -f "$ATUAL" ] && read -r antes < "$ATUAL"
    if [ "$antes" != "$alvo" ]; then
        echo "$alvo" > "$ATUAL" 2> /dev/null
        registro runtime economia_aplicada "anterior_khz=${antes:-nenhum}" "governor=$GOVERNOR" "max_khz=$alvo"
    fi
}

case "$1" in
    aplicar) economia ;;
    *)
        echo "uso: $0 aplicar [rom]" >&2
        exit 2
        ;;
esac
