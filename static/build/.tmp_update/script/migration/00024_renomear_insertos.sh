#!/bin/sh

# insertOS: o projeto se chamava OrangeOS (0.1.0-alpha.1 e alpha.2). Renomeia
# o que essas versoes gravaram no cartao com o nome antigo e apaga o launcher,
# o servidor e os scripts antigos, que a atualizacao nao remove (ela so
# descompacta por cima). Nao mexe na chave do SteamGridDB, saves nem ROMs.
sysdir=/mnt/SDCARD/.tmp_update
config=$sysdir/config

# Estado do launcher (ultimo sistema e jogo), capas escolhidas e a tela de
# atalhos que o keymon mostra no jogo (<estado>.atalhos.png + marca .atalhos)
for sufixo in "" .capas .atalhos .atalhos.png; do
    antigo=$config/orangeLauncher.state$sufixo
    novo=$config/insertLauncher.state$sufixo
    [ -e "$antigo" ] || continue
    if [ -e "$novo" ]; then
        rm -f "$antigo"
    else
        mv -f "$antigo" "$novo"
    fi
done

# Rede do console (Conectar celular): mesmo sufixo e mesma senha, nome novo.
# O celular ve uma rede nova (insertOS-XXXX) e pede a senha uma vez.
antigo=$config/orange_hotspot
novo=$config/insert_hotspot
if [ -f "$antigo" ]; then
    if [ ! -s "$novo" ]; then
        sed 's/^rede=OrangeOS-/rede=insertOS-/' "$antigo" > "$novo"
    fi
    rm -f "$antigo"
fi

# Nome do filebrowser: o runtime.sh grava "insertOS" no proximo boot
if [ -f "$config/filebrowser/filebrowser.db" ]; then
    touch "$config/filebrowser/first.run"
fi

rm -f \
    $sysdir/bin/orangeLauncher \
    $sysdir/bin/orangeServidor \
    $sysdir/script/network/orange_conectar.sh \
    $sysdir/script/network/orange_wifi.sh \
    2> /dev/null
exit 0
