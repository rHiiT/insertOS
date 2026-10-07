#!/usr/bin/env bash
# Cria uma biblioteca de exemplo com arquivos vazios, para testar o launcher
# no simulador: varias letras (salto L2/R2), nomes longos, tags No-Intro.
#
# Uso: tools/simulador/roms-exemplo.sh <pasta-destino>
set -euo pipefail

DESTINO=${1:-}
if [ -z "$DESTINO" ]; then
    echo "uso: $0 <pasta-destino>" >&2
    exit 2
fi
mkdir -p "$DESTINO"
cd "$DESTINO"

touch \
    "Alleyway (World).gb" \
    "Dr. Mario (World).gb" \
    "Kirby's Dream Land (USA, Europe).gb" \
    "Legend of Zelda, The - Link's Awakening (USA, Europe).gb" \
    "Metroid II - Return of Samus (World).gb" \
    "Pokemon - Red Version (USA, Europe).gb" \
    "Super Mario Land (World).gb" \
    "Tetris (World).gb" \
    "Wario Land - Super Mario Land 3 (World).gb" \
    "Dragon Warrior Monsters (USA, Europe).gbc" \
    "Legend of Zelda, The - Oracle of Ages (USA).gbc" \
    "Legend of Zelda, The - Oracle of Seasons (USA).gbc" \
    "Pokemon - Crystal Version (USA, Europe).gbc" \
    "Pokemon Pinball (USA).gbc" \
    "Shantae (USA).gbc" \
    "Super Mario Bros. Deluxe (USA, Europe).gbc" \
    "Wario Land 3 (World).gbc" \
    "Advance Wars (USA).gba" \
    "Castlevania - Aria of Sorrow (USA).gba" \
    "Fire Emblem (USA).gba" \
    "Golden Sun (USA, Europe).gba" \
    "Kirby & The Amazing Mirror (USA).gba" \
    "Legend of Zelda, The - The Minish Cap (USA).gba" \
    "Mario & Luigi - Superstar Saga (USA).gba" \
    "Mario Kart - Super Circuit (USA).gba" \
    "Metroid Fusion (USA).gba" \
    "Pokemon - Emerald Version (USA, Europe).gba" \
    "Pokemon - FireRed Version (USA, Europe).gba" \
    "Wario Ware, Inc. - Mega Microgame\$ (USA).gba" \
    "celeste.p8.png" \
    "celeste_classic_2.p8.png" \
    "poom.p8" \
    "porklike.p8.png" \
    "dank_tomb.p8.png" \
    "foto-solta.png"

echo "Biblioteca de exemplo em $(pwd): $(ls | wc -l) arquivos (foto-solta.png deve ser ignorado)"
