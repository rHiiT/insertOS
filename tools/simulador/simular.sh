#!/usr/bin/env bash
# Simulador de mesa do OrangeOS: o launcher no PC, para testes de UX e UI.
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

DADOS=${XDG_DATA_HOME:-$HOME/.local/share}/orangeos-simulador # estado e recentes
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/orangeos-simulador      # launcher compilado
mkdir -p "$DADOS" "$CACHE"

LAUNCHER_SRC="$RAIZ/src/orangeLauncher"
FONTE="$RAIZ/static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf"
CMD="$CACHE/cmd_to_run.sh"

# Launcher e orangeServidor (tela Conectar celular)
compilar_launcher() {
    if docker image inspect orangeos-dev:latest > /dev/null 2>&1; then
        docker run --rm -u "$(id -u):$(id -g)" -v "$RAIZ":/workspace -v "$CACHE":/out \
            -w /workspace/src orangeos-dev:latest \
            sh -c 'make -s -C orangeLauncher BUILD_DIR=/out && make -s -C orangeServidor BUILD_DIR=/out'
    elif command -v sdl-config > /dev/null; then
        make -s -C "$LAUNCHER_SRC" BUILD_DIR="$CACHE"
        make -s -C "$RAIZ/src/orangeServidor" BUILD_DIR="$CACHE"
    else
        echo "Para compilar o launcher: construa a imagem dev (make dev-image) ou" >&2
        echo "instale libsdl1.2-dev libsdl-ttf2.0-dev libsdl-image1.2-dev." >&2
        exit 1
    fi
}

compilar_launcher

while true; do
    rm -f "$CMD"
    ORANGE_ESCALA=${ORANGE_ESCALA:-2} ORANGE_CONTROLE=${ORANGE_CONTROLE:-1} ORANGE_BATERIA=${ORANGE_BATERIA:-76} \
        ORANGE_SAVES="$DADOS/saves" ORANGE_CONECTAR="$RAIZ/tools/simulador/conectar.sh" \
        ORANGE_WIFI="$RAIZ/tools/simulador/wifi.sh" \
        ORANGE_SERVIDOR="$CACHE/orangeServidor" ORANGE_ROMS="$ROMS" ORANGE_RAIZ="$RAIZ" ORANGE_DADOS="$DADOS" \
        "$CACHE/orangeLauncher" \
        "$ROMS" "$LAUNCHER_SRC/res" "$FONTE" "$CMD" \
        "$DADOS/estado.txt" "$DADOS/recentes.json" > /dev/null || true

    # Janela fechada sem escolher nada: fim da simulacao
    [ -s "$CMD" ] || break
    cmd=$(cat "$CMD")

    if [[ "$cmd" == *"./retroarch"* ]]; then
        echo "[simulador] MENU + A: abriria os ajustes do RetroArch"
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
