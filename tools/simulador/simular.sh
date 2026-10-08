#!/usr/bin/env bash
# Simulador de mesa do insertOS: o launcher no PC, para testes de UX e UI.
#
# Faz o papel do runtime.sh do aparelho, sem rodar jogos: ao inserir um
# cartucho, mostra no terminal o jogo que abriria e reabre o launcher, como
# se a pessoa tivesse voltado do jogo. Estado e recentes persistem entre as
# rodadas, como no aparelho.
#
# Uso: tools/simulador/simular.sh <pasta-de-roms>
#
# Teclado: setas, espaco = A, Ctrl esq. = B, Shift esq. = X, Alt esq. = Y, E/T = L1/R1, Tab/Backspace =
# L2/R2, Enter = START, Esc = MENU. Controle USB/Bluetooth: ver README.md.
# Feche a janela para encerrar.
set -euo pipefail

RAIZ=$(cd "$(dirname "$0")/../.." && pwd)
ROMS=${1:-}
if [ -z "$ROMS" ] || [ ! -d "$ROMS" ]; then
    echo "uso: $0 <pasta-de-roms>" >&2
    exit 2
fi
ROMS=$(cd "$ROMS" && pwd)

DADOS=${XDG_DATA_HOME:-$HOME/.local/share}/insertos-simulador # estado e recentes
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/insertos-simulador      # launcher compilado
# Pasta de dados do nome antigo do projeto (OrangeOS): muda de nome uma vez
antigo=${XDG_DATA_HOME:-$HOME/.local/share}/orangeos-simulador
[ -d "$antigo" ] && [ ! -e "$DADOS" ] && mv "$antigo" "$DADOS"
mkdir -p "$DADOS" "$CACHE"

LAUNCHER_SRC="$RAIZ/src/insertLauncher"
FONTE="$RAIZ/static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf"
CMD="$CACHE/cmd_to_run.sh"

# Launcher e insertServidor (tela Conectar celular)
compilar_launcher() {
    if docker image inspect insertos-dev:latest > /dev/null 2>&1; then
        docker run --rm -u "$(id -u):$(id -g)" -v "$RAIZ":/workspace -v "$CACHE":/out \
            -w /workspace/src insertos-dev:latest \
            sh -c 'make -s -C insertLauncher BUILD_DIR=/out && make -s -C insertServidor BUILD_DIR=/out'
    elif command -v sdl-config > /dev/null; then
        make -s -C "$LAUNCHER_SRC" BUILD_DIR="$CACHE"
        make -s -C "$RAIZ/src/insertServidor" BUILD_DIR="$CACHE"
    else
        echo "Para compilar o launcher: construa a imagem dev (make dev-image) ou" >&2
        echo "instale libsdl1.2-dev libsdl-ttf2.0-dev libsdl-image1.2-dev." >&2
        exit 1
    fi
}

compilar_launcher

# Processador falso para os perfis de desempenho do menu rapido (MENU + A): o
# desempenho.sh escreve aqui, nunca no /sys do PC
CPUFREQ="$DADOS/cpufreq"
if [ ! -f "$CPUFREQ/cpuinfo_max_freq" ]; then
    mkdir -p "$CPUFREQ"
    echo 1200000 > "$CPUFREQ/cpuinfo_max_freq"
    echo 400000 > "$CPUFREQ/cpuinfo_min_freq"
    echo "conservative ondemand userspace powersave performance" > "$CPUFREQ/scaling_available_governors"
    echo ondemand > "$CPUFREQ/scaling_governor"
    echo 1200000 > "$CPUFREQ/scaling_max_freq"
fi

while true; do
    rm -f "$CMD"
    INSERT_ESCALA=${INSERT_ESCALA:-2} INSERT_CONTROLE=${INSERT_CONTROLE:-1} INSERT_BATERIA=${INSERT_BATERIA:-76} \
        INSERT_SAVES="$DADOS/saves" INSERT_CONECTAR="$RAIZ/tools/simulador/conectar.sh" \
        INSERT_WIFI="$RAIZ/tools/simulador/wifi.sh" \
        INSERT_DESEMPENHO="$RAIZ/static/build/.tmp_update/script/desempenho.sh" INSERT_CPUFREQ="$CPUFREQ" \
        INSERT_SERVIDOR="$CACHE/insertServidor" INSERT_ROMS="$ROMS" INSERT_RAIZ="$RAIZ" INSERT_DADOS="$DADOS" \
        "$CACHE/insertLauncher" \
        "$ROMS" "$LAUNCHER_SRC/res" "$FONTE" "$CMD" \
        "$DADOS/estado.txt" "$DADOS/recentes.json" > /dev/null || true

    # Janela fechada sem escolher nada: fim da simulacao
    [ -s "$CMD" ] || break
    cmd=$(cat "$CMD")

    if [[ "$cmd" == *"./retroarch"* ]]; then
        echo "[simulador] menu rapido > Ajustes do RetroArch: abriria o RetroArch sem jogo"
    else
        # Mesmo formato que o runtime.sh le: ... "<launch.sh>" "<rom>"
        resto=${cmd#*\"}
        launch=${resto%%\"*}
        rom=${cmd#*\" \"}
        rom=${rom%\"}
        echo "[simulador] $(basename "$(dirname "$launch")"): abriria $(basename "$rom")"
    fi
    sleep 1
done
