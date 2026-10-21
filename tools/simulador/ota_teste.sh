#!/bin/sh
# Testa a parte de rede do OTA (src/insertLauncher/atualizacao_rede.c) contra o
# GitHub falso (ota_falso.py), por HTTPS com um certificado gerado na hora.
# Cada cenario sobe o servidor com um modo e confere a linha final do
# ota_teste. Precisa de gcc, curl, openssl e python3.
#
# Uso: tools/simulador/ota_teste.sh
set -eu

RAIZ=$(cd "$(dirname "$0")/../.." && pwd)
TMP=$(mktemp -d /tmp/ota-teste.XXXXXX)
PORTA=${OTA_PORTA:-8766}
SERVIDOR_PID=
trap 'parar; rm -rf "$TMP"' EXIT INT TERM

L="$RAIZ/src/insertLauncher"
gcc -std=gnu18 -Wall -Wextra -g -fsanitize=address,undefined \
    -I"$L" -I"$RAIZ/src/common" -I"$RAIZ/include" \
    "$RAIZ/tools/simulador/ota_teste.c" "$L/atualizacao_rede.c" "$L/atualizacao_versoes.c" "$L/sha256.c" \
    "$RAIZ/src/common/registro/registro.c" "$RAIZ/include/cjson/cJSON.c" -lm -o "$TMP/ota_teste"

openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj "/CN=127.0.0.1" \
    -addext "subjectAltName=IP:127.0.0.1" -keyout "$TMP/chave.pem" -out "$TMP/cert.pem" 2> /dev/null

export INSERT_OTA_API="https://127.0.0.1:$PORTA/repos/rHiiT/insertOS"
export INSERT_REGISTRO="$TMP/registro.jsonl"

parar() {
    if [ -n "$SERVIDOR_PID" ]; then
        kill "$SERVIDOR_PID" 2> /dev/null || true
        wait "$SERVIDOR_PID" 2> /dev/null || true
        SERVIDOR_PID=
    fi
}

servidor() {
    parar
    python3 -I "$RAIZ/tools/simulador/ota_falso.py" --porta "$PORTA" --cert "$TMP/cert.pem" \
        --chave "$TMP/chave.pem" "$@" 2>> "$TMP/servidor.log" &
    SERVIDOR_PID=$!
    i=0
    until curl -s --cacert "$TMP/cert.pem" -o /dev/null "$INSERT_OTA_API/releases"; do
        i=$((i + 1))
        [ $i -lt 50 ] || { echo "servidor falso nao subiu"; exit 1; }
        sleep 0.1
    done
}

FALHAS=0
rodar() { # rodar <nome> <esperado (trecho da linha)> <args do ota_teste...>
    nome=$1
    esperado=$2
    shift 2
    canal=$1 instalada=$2 pasta=$3
    shift 3
    saida=$("$TMP/ota_teste" "$canal" "$instalada" "$pasta" "$TMP/cert.pem" "$@" 2>&1 | tail -1) || true
    case "$saida" in
    *"$esperado"*) echo "ok    $nome" ;;
    *)
        echo "FALHA $nome"
        echo "      esperado: $esperado"
        echo "      obtido:   $saida"
        FALHAS=$((FALHAS + 1))
        ;;
    esac
}

P="$TMP/pasta"
ZIP="$P/pacote.zip"
sha_de() { sha256sum "$1" | cut -d' ' -f1; }
anunciado() { curl -s --cacert "$TMP/cert.pem" "$INSERT_OTA_API/releases" |
    python3 -c "import json,sys;print([r for r in json.load(sys.stdin) if r['tag_name']=='$1'][0]['assets'][0]['digest'][7:])"; }

servidor
rodar "estavel em dia" "etapa=em_dia" estavel v0.3.0 "$P"
rodar "beta so recebe pre-lancamento" "etapa=disponivel falha=nenhuma tag=v0.4.0-beta.1" beta v0.3.0 "$P" --so-buscar
rodar "estavel baixa a v0.3.0" "etapa=baixado falha=nenhuma tag=v0.3.0 inicio=0 baixados=3145728 total=3145728 usos_rede=sim" estavel v0.1.0 "$P"
if [ -f "$ZIP" ] && [ ! -e "$P/pacote.zip.parcial" ] && [ "$(sha_de "$ZIP")" = "$(anunciado v0.3.0)" ]; then
    echo "ok    pacote.zip com o sha256 anunciado e sem parcial"
else
    echo "FALHA pacote.zip ausente ou com outro sha256"
    FALHAS=$((FALHAS + 1))
fi
rodar "pacote ja baixado so e conferido" "etapa=baixado falha=nenhuma tag=v0.3.0 inicio=3145728" estavel v0.1.0 "$P"
rodar "release de outro canal descarta o pacote velho" "etapa=baixado falha=nenhuma tag=v0.4.0-beta.1 inicio=0" beta v0.3.0 "$P"
rm -rf "$P"

INSERT_ESPACO_LIVRE=1000 rodar "sem espaco nao baixa" "etapa=falhou falha=sem_espaco" estavel v0.1.0 "$P"
rm -rf "$P"

servidor --cair-a-cada 700000
rodar "rede caindo: retoma ate o fim" "etapa=baixado falha=nenhuma tag=v0.3.0 inicio=0 baixados=3145728" estavel v0.1.0 "$P"
if grep '"evento":"atualizacao_baixada"' "$INSERT_REGISTRO" | grep '"resultado":"ok"' | grep -q '"retomadas":4,'; then
    echo "ok    registro conta 4 retomadas"
else
    echo "FALHA registro sem as retomadas"
    grep -h atualizacao_baixada "$INSERT_REGISTRO" | tail -1
    FALHAS=$((FALHAS + 1))
fi
rm -rf "$P"

rodar "cancelar no meio guarda o parcial" "etapa=falhou falha=cancelado" estavel v0.1.0 "$P" --cancelar-apos 700000
servidor
rodar "baixar de novo retoma do parcial" "etapa=baixado falha=nenhuma tag=v0.3.0 inicio=700000 baixados=3145728" estavel v0.1.0 "$P"
rm -rf "$P"

servidor --sem-range
rodar "servidor sem Range: baixa inteiro" "etapa=baixado falha=nenhuma tag=v0.3.0" estavel v0.1.0 "$P"
rm -rf "$P"
servidor --sem-range --cair-a-cada 700000
rodar "sem Range e caindo: desiste" "etapa=falhou falha=rede" estavel v0.1.0 "$P"
rm -rf "$P"

servidor --hash-errado
rodar "sha256 errado apaga o pacote" "etapa=falhou falha=defeito" estavel v0.1.0 "$P"
if [ -z "$(ls -A "$P" 2> /dev/null)" ]; then
    echo "ok    pasta de preparo vazia depois do defeito"
else
    echo "FALHA sobrou na pasta: $(ls "$P")"
    FALHAS=$((FALHAS + 1))
fi
rm -rf "$P"

servidor --limite
rodar "limite da API" "etapa=falhou falha=limite" estavel v0.1.0 "$P"
parar

rodar "sem servidor = sem internet" "etapa=falhou falha=sem_internet" estavel v0.1.0 "$P"
servidor
rm -f "$TMP/cert.pem.bak"
mv "$TMP/cert.pem" "$TMP/cert.pem.bak"
openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj "/CN=outro" -keyout /dev/null \
    -out "$TMP/cert.pem" 2> /dev/null
rodar "certificado que nao confere nao passa" "etapa=falhou falha=resposta" estavel v0.1.0 "$P"
mv "$TMP/cert.pem.bak" "$TMP/cert.pem"

echo
if [ "$FALHAS" -eq 0 ]; then
    echo "todos os cenarios passaram"
else
    echo "$FALHAS cenario(s) falharam (servidor: $TMP/servidor.log)"
    trap - EXIT
    parar
    exit 1
fi
