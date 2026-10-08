#!/bin/sh

# insertOS: o Quick Guide era o manual do Onion e saiu da imagem. Remove a
# copia instalada e o pacote do gerenciador em cartoes que vieram do Onion
# ou de uma versao anterior do insertOS.
rm -rf \
    /mnt/SDCARD/App/Onion_Manual \
    "/mnt/SDCARD/App/PackageManager/data/App/Quick Guide" \
    2> /dev/null
