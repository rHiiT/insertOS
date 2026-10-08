#!/bin/sh

# insertOS: jogar como no console original. Os remaps herdados do Onion
# deixavam turbo no X/Y (Gambatte e gpSP), troca de paleta no L2/R2 (Gambatte)
# e acelerar no R2 (gpSP). Reescreve os botoes nos remaps de core ja
# instalados; a imagem nova traz os .rmp corrigidos (instalacao limpa).
remaps=/mnt/SDCARD/Saves/CurrentProfile/config/remaps

desligar() { # <arquivo> <botao>...
    arq=$1
    shift
    [ -f "$arq" ] || return
    for b in "$@"; do
        chave="input_player1_btn_$b"
        if grep -q "^$chave = " "$arq"; then
            sed -i "s/^$chave = .*/$chave = \"-1\"/" "$arq"
        else
            echo "$chave = \"-1\"" >> "$arq"
        fi
    done
}

desligar $remaps/Gambatte/Gambatte.rmp l r l2 r2 x y
desligar $remaps/gpSP/gpSP.rmp l2 r2 x y
exit 0
