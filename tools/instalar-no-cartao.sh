#!/usr/bin/env bash
# Instala uma build do insertOS direto no cartao microSD montado no PC, sem
# refazer a instalacao: copia so o que mudou, guarda os arquivos antigos e
# confere tudo no fim. Atualizar assim e o caminho enquanto nao ha OTA
# (docs/versao.md, docs/ux/atualizacao-no-console.md).
#
# Uso: tools/instalar-no-cartao.sh [opcoes] [caminho...]
#   -z ZIP    release a instalar (padrao: o mais novo de release/)
#   -c PASTA  raiz do cartao (padrao: /run/media/$USER/ORANGEOS)
#   -b PASTA  onde guardar os arquivos antigos (padrao: ~/backup-cartao-insertos)
#   -n        so mostra o que mudaria
#   -y        nao pergunta antes de copiar
#   -f        aceita uma pasta que nao e um cartao montado (testes)
#   caminho   relativo a raiz do cartao, ex.: .tmp_update/bin/keymon; so o que
#             comecar assim entra (e passa por cima das exclusoes abaixo)
#
# Sem caminho, o escopo e .tmp_update/ menos config/ e logs/ (ajustes e registros
# da pessoa). Jogos, saves, capas e temas nunca entram.
set -u

zip=""
cartao="/run/media/${USER:-$(id -un)}/ORANGEOS"
backup_raiz="$HOME/backup-cartao-insertos"
so_mostrar=0
sem_perguntar=0
forcar=0

while getopts "z:c:b:nyfh" op; do
    case $op in
    z) zip=$OPTARG ;;
    c) cartao=$OPTARG ;;
    b) backup_raiz=$OPTARG ;;
    n) so_mostrar=1 ;;
    y) sem_perguntar=1 ;;
    f) forcar=1 ;;
    *)
        sed -n '2,/^set -u/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//'
        exit 2
        ;;
    esac
done
shift $((OPTIND - 1))
filtros=("$@")

erro() {
    echo "Erro: $*" >&2
    exit 1
}

raiz_repo=$(cd "$(dirname "$0")/.." && pwd)
command -v 7z > /dev/null || erro "precisa do 7z (p7zip) para abrir o onion.pak."

if [ -z "$zip" ]; then
    zip=$(ls -t "$raiz_repo"/release/insertOS-v*.zip 2> /dev/null | head -n 1)
    [ -n "$zip" ] || erro "nenhum zip em release/. Gere a build ou use -z."
fi
[ -f "$zip" ] || erro "zip não encontrado: $zip"

[ -d "$cartao" ] || erro "cartão não encontrado em $cartao (use -c)."
if [ $forcar -eq 0 ]; then
    mountpoint -q "$cartao" || erro "$cartao não é um cartão montado (use -f para testes)."
fi
[ -f "$cartao/.tmp_update/onionVersion/version.txt" ] ||
    erro "o cartão não tem um insertOS instalado (.tmp_update/onionVersion/version.txt). Use a instalação normal (docs/instalacao.md)."

tmp=$(mktemp -d) || erro "não criou a pasta temporária."
trap 'rm -rf "$tmp"' EXIT

echo "Abrindo $(basename "$zip")..."
7z x -bso0 -bsp0 -o"$tmp/zip" "$zip" miyoo/app/.tmp_update/onion.pak || erro "o zip não tem o onion.pak."
7z x -bso0 -bsp0 -o"$tmp/pak" "$tmp/zip/miyoo/app/.tmp_update/onion.pak" || erro "não abriu o onion.pak."
pak=$tmp/pak
[ -f "$pak/.tmp_update/onionVersion/version.txt" ] || erro "o pacote não traz a versão."

echo "Cartão: $(cat "$cartao/.tmp_update/onionVersion/version.txt")"
echo "Build:  $(cat "$pak/.tmp_update/onionVersion/version.txt")"
echo

no_escopo() { # $1 = caminho relativo
    local f
    if [ ${#filtros[@]} -gt 0 ]; then
        for f in "${filtros[@]}"; do
            [[ $1 == "$f"* ]] && return 0
        done
        return 1
    fi
    [[ $1 == .tmp_update/* ]] || return 1
    [[ $1 == .tmp_update/config/* || $1 == .tmp_update/logs/* ]] && return 1
    return 0
}

# Ler o cartao e a parte lenta (alguns minutos na primeira vez): tamanho diferente ja
# basta para mudar, e so o resto e lido byte a byte pelo cmp.
echo "Comparando com o cartão (pode levar alguns minutos)..."
mudam=() # existem no cartao e diferem
novos=() # nao existem no cartao
lidos=0
while IFS= read -r -d '' rel; do
    rel=${rel#./}
    no_escopo "$rel" || continue
    lidos=$((lidos + 1))
    [ $((lidos % 100)) -eq 0 ] && echo "  $lidos arquivos conferidos..." >&2
    if [ ! -e "$cartao/$rel" ]; then
        novos+=("$rel")
    elif [ "$(stat -c %s "$pak/$rel")" != "$(stat -c %s "$cartao/$rel")" ] || ! cmp -s "$pak/$rel" "$cartao/$rel"; then
        mudam+=("$rel")
    fi
done < <(cd "$pak" && find . -type f -print0 | sort -z)

total=$((${#mudam[@]} + ${#novos[@]}))
if [ $total -eq 0 ]; then
    echo "Nada a copiar: o cartão já tem estes arquivos."
    exit 0
fi

for rel in "${mudam[@]+"${mudam[@]}"}"; do echo "  muda  $rel"; done
for rel in "${novos[@]+"${novos[@]}"}"; do echo "  novo  $rel"; done
echo
echo "${#mudam[@]} mudam, ${#novos[@]} novos."

[ $so_mostrar -eq 1 ] && exit 0
if [ $sem_perguntar -eq 0 ]; then
    read -r -p "Copiar para $cartao? [s/N] " resp
    [[ $resp == [sS]* ]] || {
        echo "Cancelado, nada foi copiado."
        exit 0
    }
fi

backup="$backup_raiz/$(date +%Y%m%d-%H%M%S)"
for rel in "${mudam[@]+"${mudam[@]}"}"; do
    mkdir -p "$backup/$(dirname "$rel")" && cp -p "$cartao/$rel" "$backup/$rel" ||
        erro "não guardou o arquivo antigo $rel. Nada foi copiado."
done
[ ${#mudam[@]} -gt 0 ] && echo "Antigos guardados em $backup"

for rel in "${mudam[@]+"${mudam[@]}"}" "${novos[@]+"${novos[@]}"}"; do
    mkdir -p "$cartao/$(dirname "$rel")" && cp "$pak/$rel" "$cartao/$rel" || erro "falhou ao copiar $rel."
done
sync

falhas=0
for rel in "${mudam[@]+"${mudam[@]}"}" "${novos[@]+"${novos[@]}"}"; do
    if ! cmp -s "$pak/$rel" "$cartao/$rel"; then
        echo "  DIFERE depois de copiar: $rel" >&2
        falhas=$((falhas + 1))
    fi
done
[ $falhas -eq 0 ] || erro "$falhas arquivos não conferem. Os antigos estão em $backup."

echo "Copiados e conferidos: $total arquivos. Versão no cartão: $(cat "$cartao/.tmp_update/onionVersion/version.txt")"
echo "Ejete o cartão com segurança antes de tirar."
