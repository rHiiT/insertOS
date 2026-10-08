#!/bin/sh

# insertOS: o PDF (atalhos do leitor e wiki do Onion) e o video (save state
# do MAME) eram exemplos do Onion e sairam da imagem. Remove as copias e as
# pastas que ficarem vazias; arquivos da pessoa em Media/ nao sao tocados.
rm -f \
    "/mnt/SDCARD/Media/PDF/Onion/PDF Reader Shortcuts & Onion Wiki.pdf" \
    "/mnt/SDCARD/Media/Videos/Onion/Mame2003Plus Save State Tutorial.mp4" \
    2> /dev/null
rmdir /mnt/SDCARD/Media/PDF/Onion /mnt/SDCARD/Media/Videos/Onion 2> /dev/null
rmdir /mnt/SDCARD/Media/PDF /mnt/SDCARD/Media/Videos /mnt/SDCARD/Media 2> /dev/null
exit 0
