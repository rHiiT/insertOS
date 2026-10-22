#!/bin/sh
# Registro de uso do insertOS para scripts: o mesmo uso.jsonl e o mesmo
# formato da biblioteca em C (src/common/registro, docs/registro.md).
#
# Como funcao (. registro.sh):  registro <origem> <evento> [chave=valor ...]
# Como comando:                 registro.sh <origem> <evento> [chave=valor ...]
#
# Valor so com digitos vira numero; o resto, texto (escapado; byte que nao e
# UTF-8 valido vira U+FFFD; controle e tirado). As chaves resultado=... e ms=... saem dos dados
# e vao para o topo do evento, como na biblioteca. Para medir:
#   t0=$(registro_ms); ...; registro runtime jogo_fechado ms=$(($(registro_ms) - t0))
#
# Custo: dois processos curtos por evento (date, wc), entao so em
# eventos (abrir jogo, ligar Wi-Fi...), nunca num laco. Falhou: segue calado.
#
# INSERT_REGISTRO troca o arquivo (vazio desliga); INSERT_REGISTRO_MAX, o
# limite da rotacao em bytes (padrao 1 MiB: uso.jsonl vira uso.1.jsonl).

# ms desde que o aparelho ligou (o "mono" da biblioteca), sem processo novo
registro_ms() {
    read -r _reg_up _reg_resto < /proc/uptime 2> /dev/null || _reg_up=0.00
    _reg_s=${_reg_up%.*}
    _reg_c=${_reg_up#*.}
    [ "$_reg_c" = "$_reg_up" ] && _reg_c=0
    _reg_c=${_reg_c#0} # "05" seria octal no $(( ))
    echo $((_reg_s * 1000 + ${_reg_c:-0} * 10))
}

# Texto JSON de $1 em $_reg_e: escapa barra e aspas, no maximo 256 bytes. So
# expansao do shell: o awk do firmware nao rodava o registro (os eventos com
# campos alem de ms= se perdiam).
_reg_esc() {
    _reg_r=$1
    [ ${#_reg_r} -gt 256 ] && _reg_r=$(printf '%.256s' "$_reg_r")
    _reg_e=""
    while :; do
        case $_reg_r in
        *[\\\"]*)
            _reg_pre=${_reg_r%%[\\\"]*}
            _reg_c=${_reg_r#"$_reg_pre"}
            _reg_c=${_reg_c%"${_reg_c#?}"}
            _reg_e="$_reg_e$_reg_pre\\$_reg_c"
            _reg_r=${_reg_r#"$_reg_pre$_reg_c"}
            ;;
        *)
            _reg_e="$_reg_e$_reg_r"
            break
            ;;
        esac
    done
}

# Bytes que nao sao UTF-8 valido viram U+FFFD (sobrelongos e surrogates
# incluidos). Sem awk que rode, fica so o ASCII: perder acento no registro
# e melhor que perder o evento.
_reg_utf8() {
    _reg_v=$(printf '%s' "$1" | LC_ALL=C awk '
        BEGIN { for (i = 1; i < 256; i++) ord[sprintf("%c", i)] = i }
        {
            n = length($0); o = ""
            for (i = 1; i <= n; i++) {
                c = substr($0, i, 1); b = ord[c]
                if (b < 128) { o = o c; continue }
                k = b >= 194 && b <= 223 ? 1 : b >= 224 && b <= 239 ? 2 : b >= 240 && b <= 244 ? 3 : 0
                ok = k > 0 && i + k <= n
                for (j = 1; ok && j <= k; j++) ok = ord[substr($0, i + j, 1)] >= 128 && ord[substr($0, i + j, 1)] < 192
                if (ok && k > 1) {
                    j = ord[substr($0, i + 1, 1)]
                    if ((b == 224 && j < 160) || (b == 237 && j >= 160) || (b == 240 && j < 144) || (b == 244 && j >= 144)) ok = 0
                }
                if (!ok) { o = o "\\ufffd"; continue }
                o = o substr($0, i, k + 1); i += k
            }
            printf "%s", o
        }' 2> /dev/null)
    [ -n "$_reg_v" ] || _reg_v=$(printf '%s' "$1" | tr -cd '\040-\176')
}

registro() {
    _reg_arq=${INSERT_REGISTRO-/mnt/SDCARD/.tmp_update/logs/uso.jsonl}
    [ -n "$_reg_arq" ] && [ $# -ge 2 ] || return 0
    _reg_t=$(date -u +%Y-%m-%dT%H:%M:%SZ 2> /dev/null)
    _reg_mono=$(registro_ms)
    _reg_esc "$1"
    _reg_origem=$_reg_e
    _reg_esc "$2"
    _reg_evento=$_reg_e
    shift 2
    _reg_dados="" _reg_topo="" _reg_ms=""
    for _reg_a in "$@"; do
        case $_reg_a in
        ?*=*) ;; # chave nao vazia
        *) continue ;;
        esac
        _reg_k=${_reg_a%%=*}
        _reg_v=${_reg_a#*=}
        case $_reg_k in
        resultado)
            _reg_esc "$_reg_v"
            _reg_topo="$_reg_topo,\"resultado\":\"$_reg_e\""
            continue
            ;;
        ms)
            case $_reg_v in
            '' | *[!0-9]*) ;;
            *) _reg_ms=$_reg_v ;;
            esac
            continue
            ;;
        esac
        _reg_esc "$_reg_k"
        _reg_k=$_reg_e
        _reg_n=${_reg_v#-}
        case $_reg_n in
        '' | *[!0-9]*) _reg_num=0 ;;
        *) [ ${#_reg_v} -lt 16 ] && _reg_num=1 || _reg_num=0 ;;
        esac
        if [ $_reg_num -eq 1 ]; then
            _reg_val=$_reg_v
        else
            _reg_esc "$_reg_v"
            _reg_val="\"$_reg_e\""
        fi
        _reg_dados="$_reg_dados${_reg_dados:+,}\"$_reg_k\":$_reg_val"
    done
    _reg_linha="{\"t\":\"${_reg_t:-1970-01-01T00:00:00Z}\",\"mono\":$_reg_mono,\"origem\":\"$_reg_origem\",\"evento\":\"$_reg_evento\",\"dados\":{$_reg_dados}$_reg_topo${_reg_ms:+,\"ms\":$_reg_ms}}"
    # Controle (tab, quebra de linha...) nao cabe em JSON sem escape: sai
    case $_reg_linha in
    *[[:cntrl:]]*) _reg_linha=$(printf '%s' "$_reg_linha" | tr -d '\001-\037') ;;
    esac
    case $_reg_linha in
    *[!\ -~]*)
        _reg_utf8 "$_reg_linha"
        _reg_linha=$_reg_v
        ;;
    esac
    [ -n "$_reg_linha" ] || return 0
    mkdir -p "${_reg_arq%/*}" 2> /dev/null
    # stderr antes do >>: o aviso de "nao deu para criar" tambem some
    { printf '%s\n' "$_reg_linha" >> "$_reg_arq"; } 2> /dev/null || return 0
    _reg_tam=$(wc -c < "$_reg_arq" 2> /dev/null)
    if [ "${_reg_tam:-0}" -ge "${INSERT_REGISTRO_MAX:-1048576}" ]; then
        mv -f "$_reg_arq" "${_reg_arq%.jsonl}.1.jsonl" 2> /dev/null
    fi
    return 0
}

# Bateria do momento: um evento "bateria" com nivel (%), tensao (mV) e se carrega, do axp_test
# (o mesmo do diagnostico). Um processo curto: so em momentos raros e de preferencia em segundo plano
# (registro_bateria runtime jogo_aberto &). Sem axp_test, fica o nivel do batmon (/tmp/percBat).
registro_bateria() {
    _rb_out=$(cd /customer/app 2> /dev/null && ./axp_test 2> /dev/null)
    _rb_nivel=${_rb_out#*\"battery\":}
    _rb_nivel=${_rb_nivel%%[!0-9]*}
    _rb_tensao=${_rb_out#*\"voltage\":}
    _rb_tensao=${_rb_tensao%%[!0-9]*}
    _rb_carga=${_rb_out#*\"charging\":}
    _rb_carga=${_rb_carga%%[!0-9]*}
    case $_rb_out in
    *battery*) ;;
    *)
        _rb_nivel="" _rb_tensao="" _rb_carga=""
        read -r _rb_nivel 2> /dev/null < /tmp/percBat
        ;;
    esac
    registro "$1" bateria "momento=$2" "nivel=${_rb_nivel:--1}" "tensao_mv=${_rb_tensao:--1}" "carregando=${_rb_carga:--1}" \
        $(registro_cpu)
}

# CPU em ticks (100/s), sempre acumulada: o custo vem da diferenca entre dois eventos. batmon_ticks soma o
# proprio batmon e os filhos que ele esperou (cada axp_test que ele chama); cpu_total e cpu_ocioso sao
# do sistema todo. Mede se o batmon pesa (ele chama o axp_test a cada 1 s para ver se carrega).
registro_cpu() {
    _rc_pid=""
    for _rc_d in /proc/[0-9]*; do
        read -r _rc_n 2> /dev/null < "$_rc_d/comm" && [ "$_rc_n" = batmon ] && _rc_pid=${_rc_d#/proc/} && break
    done
    if [ -n "$_rc_pid" ]; then
        _rc_s=$(cat "/proc/$_rc_pid/stat" 2> /dev/null)
        _rc_s=${_rc_s#*) }
        _rc_b=$(set -- $_rc_s && echo $((${12:-0} + ${13:-0} + ${14:-0} + ${15:-0})))
        echo "batmon_ticks=${_rc_b:--1}"
    fi
    read -r _rc_x _rc_u _rc_n _rc_s _rc_i _rc_w _rc_q _rc_r _rc_z 2> /dev/null < /proc/stat
    echo "cpu_total=$((${_rc_u:-0} + ${_rc_n:-0} + ${_rc_s:-0} + ${_rc_i:-0} + ${_rc_w:-0} + ${_rc_q:-0} + ${_rc_r:-0}))"
    echo "cpu_ocioso=$((${_rc_i:-0} + ${_rc_w:-0}))"
}

# Chamado como comando (nao com "."): grava um evento e sai
case "${0##*/}" in
registro.sh) registro "$@" ;;
esac
