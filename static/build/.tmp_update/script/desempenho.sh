#!/bin/sh
# Perfis de desempenho do processador (docs/ux/menu-rapido.md).
#
#   desempenho.sh aplicar [rom]   perfil do jogo, se ele tiver um, ou o geral
#   desempenho.sh perfil <nome>   aplica economia, equilibrado ou maximo
#   desempenho.sh qual [rom]      so imprime o perfil que valeria
#
# Quem chama: o runtime.sh (no boot e ao voltar a biblioteca, o geral; ao
# abrir um jogo, o dele) e o menu rapido do launcher (MENU + A), na hora em
# que a pessoa troca. Os valores de cada perfil moram so aqui.
#
# Escolhas: "<estado do launcher>.desempenho", gravado pelo menu rapido, uma
# linha "<chave><TAB><perfil>"; chave "*" e o perfil geral, o resto e o
# caminho da ROM de um jogo com perfil proprio.
#
# O processador (SSD202D, dois Cortex-A7) muda pelo cpufreq do kernel: o
# governor e a frequencia maxima (scaling_max_freq). Nunca acima de
# cpuinfo_max_freq, o maximo de fabrica do kernel (1,2 GHz): nada de
# overclock (o cpuclock do Onion mexe direto no PLL e passa disso).
#
# INSERT_CPUFREQ e INSERT_DESEMPENHO_ESCOLHAS trocam os caminhos (teste no
# PC com uma pasta falsa: nada de /sys de verdade).

CPUFREQ=${INSERT_CPUFREQ:-/sys/devices/system/cpu/cpu0/cpufreq}
ESCOLHAS=${INSERT_DESEMPENHO_ESCOLHAS:-/mnt/SDCARD/.tmp_update/config/insertLauncher.state.desempenho}
PADRAO=equilibrado
ECONOMIA_MAX=800000 # kHz: 2/3 do maximo de fabrica, sobra para GB, GBC e a maior parte do GBA

# Registro de uso (docs/registro.md): so quando o perfil muda de fato. O
# ultimo aplicado fica em /tmp (INSERT_PERFIL_ATUAL no PC).
ATUAL=${INSERT_PERFIL_ATUAL:-/tmp/insert_perfil_atual}
motivo=menu
if [ -f "${0%/*}/registro.sh" ]; then
    . "${0%/*}/registro.sh"
else
    registro() { :; }
fi

ler() {
    cat "$CPUFREQ/$1" 2> /dev/null
}

# Perfil escolhido para a chave ("*" = geral), ou nada
escolha() {
    [ -f "$ESCOLHAS" ] || return 0
    # Tab de verdade em -F: o awk do firmware nao entende '\t' (nao achava o perfil)
    CHAVE="$1" awk -F "$(printf '\t')" '$1 == ENVIRON["CHAVE"] { p = $2 } END { print p }' "$ESCOLHAS"
}

qual() {
    p=""
    [ -n "$1" ] && p=$(escolha "$1")
    [ -z "$p" ] && p=$(escolha "*")
    case "$p" in
        economia | equilibrado | maximo) echo "$p" ;;
        *) echo "$PADRAO" ;;
    esac
}

perfil() {
    max=$(ler cpuinfo_max_freq)
    if [ -z "$max" ]; then
        echo "desempenho: sem cpufreq em $CPUFREQ" >&2
        return 1
    fi
    case "$1" in
        economia)
            governor=ondemand
            alvo=$ECONOMIA_MAX
            ;;
        maximo)
            governor=performance
            alvo=$max
            ;;
        *)
            governor=ondemand # o que o Onion ja fazia ao sair de cada jogo
            alvo=$max
            ;;
    esac
    [ "$alvo" -gt "$max" ] && alvo=$max
    min=$(ler cpuinfo_min_freq)
    [ -n "$min" ] && [ "$alvo" -lt "$min" ] && alvo=$min

    # Governor so se o kernel tiver; sem ele, fica o atual e vale so o teto
    if grep -qw "$governor" "$CPUFREQ/scaling_available_governors" 2> /dev/null; then
        echo "$governor" > "$CPUFREQ/scaling_governor" 2> /dev/null
    fi
    echo "$alvo" > "$CPUFREQ/scaling_max_freq" 2> /dev/null
    echo "desempenho: $1 ($governor, ate $alvo kHz)"
    antes=""
    [ -f "$ATUAL" ] && read -r antes < "$ATUAL"
    if [ "$antes" != "$1" ]; then
        echo "$1" > "$ATUAL" 2> /dev/null
        registro runtime perfil_aplicado "perfil=$1" "anterior=${antes:-nenhum}" "motivo=$motivo" \
            "governor=$governor" "max_khz=$alvo"
    fi
}

case "$1" in
    aplicar)
        motivo=geral
        [ -n "$2" ] && motivo=jogo
        perfil "$(qual "$2")"
        ;;
    perfil) perfil "$2" ;;
    qual) qual "$2" ;;
    *)
        echo "uso: $0 aplicar [rom] | perfil <economia|equilibrado|maximo> | qual [rom]" >&2
        exit 2
        ;;
esac
