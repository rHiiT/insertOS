#!/bin/sh
# Teste do registro.sh no busybox (o shell do aparelho). Grava eventos com
# aspas, controle, UTF-8 valido e invalido, rotacao e falhas; depois o
# valida_jsonl.py confere cada linha.
#
# Uso (da raiz do repo):
#   docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/w:ro -v /tmp/reg-sh:/o alpine sh /w/tools/registro/teste_registro_sh.sh /o
#   python3 -I src/common/registro/valida_jsonl.py /tmp/reg-sh
set -u
SAIDA=${1:-/tmp/reg-sh}
SCRIPT=$(dirname "$0")/../../static/build/.tmp_update/script/registro.sh
mkdir -p "$SAIDA"
rm -f "$SAIDA"/*.jsonl
export INSERT_REGISTRO="$SAIDA/uso.jsonl"

# Como comando
sh "$SCRIPT" runtime jogo_aberto sistema=GBA 'nome=Pokémon - "Esmeralda" \ x' core=gpsp n=12 neg=-3 resultado=ok ms=1830

# Como funcao
. "$SCRIPT"
registro wifi conectar "rede=Casa	tab" "ctl=$(printf 'a\001b\nc')" "lat=$(printf 'caf\351 \377')" \
    "sur=$(printf '\355\240\200')" "longo=$(printf '\340\200\200')" "ok=$(printf '\360\237\216\256')" \
    resultado=senha_errada ms=abc a=b=c semigual
registro x y
registro x # sem evento: nada
t0=$(registro_ms)
echo "mono agora: $t0 ms"

# Rotacao: limite pequeno, so dois arquivos
i=0
while [ $i -lt 30 ]; do
    INSERT_REGISTRO="$SAIDA/rot.jsonl" INSERT_REGISTRO_MAX=600 registro teste rotacao i=$i
    i=$((i + 1))
done
[ -f "$SAIDA/rot.1.jsonl" ] && echo "rotacao: ok" || echo "rotacao: FALHOU"
[ -f "$SAIDA/rot.2.jsonl" ] && echo "rotacao: arquivo a mais (FALHOU)"

# Falhas: desligado e arquivo impossivel nao quebram quem chama
INSERT_REGISTRO="" registro teste desligado
INSERT_REGISTRO=/proc/nao/existe/uso.jsonl registro teste falha
echo "status depois da falha: $?"

# Custo de um evento (date + awk + wc)
t0=$(registro_ms)
i=0
while [ $i -lt 50 ]; do
    INSERT_REGISTRO="$SAIDA/custo.jsonl" registro runtime custo i=$i nome=Tetris
    i=$((i + 1))
done
echo "custo: $((($(registro_ms) - t0) * 1000 / 50)) us por evento"
rm -f "$SAIDA/custo.jsonl"
busybox 2> /dev/null | head -n 1
registro teste fim
cat "$SAIDA/uso.jsonl"
