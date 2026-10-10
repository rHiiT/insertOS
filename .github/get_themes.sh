#!/bin/bash

# insertOS: so o tema de sistema "Silky by DiMo" entra no build (bootScreen,
# infoPanel e tweaks ainda leem o tema de sistema). Os outros temas do
# repositorio OnionUI/Themes nao sao baixados nem empacotados.
theme="Silky by DiMo"

mkdir -p cache
cd cache

zipfile="$theme.zip"

if [[ ! -f "$zipfile" ]]; then
    echo "-- downloading theme: $theme"
    wget -O "$zipfile" "https://github.com/OnionUI/Themes/raw/main/release/$zipfile" -q --show-progress || exit 1
fi

mkdir -p ../dist/Themes

echo "-- extracting theme: $theme"
unzip -oq "$zipfile" -d ../dist/Themes
# troca o logo do Onion no tema padrao (static/tema-padrao, gerado por
# tools/marca/gerar_marca.py)
cp -r ../static/tema-padrao/. "../dist/Themes/$theme/"
