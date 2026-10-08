#!/bin/sh
# Registro de uso do insertOS para scripts: o mesmo uso.jsonl e o mesmo
# formato da biblioteca em C (src/common/registro, docs/registro.md).
#
# Como funcao (. registro.sh):  registro <origem> <evento> [chave=valor ...]
# Como comando:                 registro.sh <origem> <evento> [chave=valor ...]
#
# Valor so com digitos vira numero; o resto, texto (escapado; byte que nao e
# UTF-8 valido vira U+FFFD). As chaves resultado=... e ms=... saem dos dados
# e vao para o topo do evento, como na biblioteca. Para medir:
#   t0=$(registro_ms); ...; registro runtime jogo_fechado ms=$(($(registro_ms) - t0))
#
# Custo: tres processos curtos por evento (date, awk, wc), entao so em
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

registro() {
    _reg_arq=${INSERT_REGISTRO-/mnt/SDCARD/.tmp_update/logs/uso.jsonl}
    [ -n "$_reg_arq" ] && [ $# -ge 2 ] || return 0
    _reg_t=$(date -u +%Y-%m-%dT%H:%M:%SZ 2> /dev/null)
    _reg_linha=$(LC_ALL=C awk -v t="${_reg_t:-1970-01-01T00:00:00Z}" -v mono="$(registro_ms)" '
        BEGIN {
            for (i = 1; i < 256; i++) ord[sprintf("%c", i)] = i
            linha = "{\"t\":\"" t "\",\"mono\":" mono ",\"origem\":" texto(ARGV[1]) ",\"evento\":" texto(ARGV[2]) ",\"dados\":{"
            n = 0; topo = ""
            for (a = 3; a < ARGC; a++) {
                k = index(ARGV[a], "=")
                if (k < 2) continue
                chave = substr(ARGV[a], 1, k - 1); valor = substr(ARGV[a], k + 1)
                if (chave == "resultado") { topo = topo ",\"resultado\":" texto(valor); continue }
                if (chave == "ms") { if (valor ~ /^[0-9]+$/) ms = valor; continue }
                linha = linha (n++ ? "," : "") texto(chave) ":" (valor ~ /^-?[0-9]+$/ && length(valor) < 16 ? valor : texto(valor))
            }
            linha = linha "}" topo
            if (ms != "") linha = linha ",\"ms\":" ms
            print linha "}"
            exit
        }
        # String JSON: escapa aspas, barra e controle; UTF-8 invalido vira U+FFFD
        function texto(s,    o, i, n, c, b, k, j, ok) {
            o = "\""; n = length(s)
            if (n > 256) { s = substr(s, 1, 256); n = 256 }
            for (i = 1; i <= n; i++) {
                c = substr(s, i, 1); b = ord[c]
                if (c == "\"" || c == "\\") { o = o "\\" c; continue }
                if (b < 32) { o = o (b == 10 ? "\\n" : b == 9 ? "\\t" : sprintf("\\u%04x", b)); continue }
                if (b < 128) { o = o c; continue }
                k = b >= 194 && b <= 223 ? 1 : b >= 224 && b <= 239 ? 2 : b >= 240 && b <= 244 ? 3 : 0
                ok = k > 0 && i + k <= n
                for (j = 1; ok && j <= k; j++) ok = ord[substr(s, i + j, 1)] >= 128 && ord[substr(s, i + j, 1)] < 192
                # sobrelongos e surrogates (E0 80-9F, ED A0-BF, F0 80-8F, F4 90+)
                if (ok && k > 1) {
                    j = ord[substr(s, i + 1, 1)]
                    if ((b == 224 && j < 160) || (b == 237 && j >= 160) || (b == 240 && j < 144) || (b == 244 && j >= 144)) ok = 0
                }
                if (!ok) { o = o "\\ufffd"; continue }
                o = o substr(s, i, k + 1); i += k
            }
            return o "\""
        }' "$@" 2> /dev/null) || return 0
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

# Chamado como comando (nao com "."): grava um evento e sai
case "${0##*/}" in
registro.sh) registro "$@" ;;
esac
