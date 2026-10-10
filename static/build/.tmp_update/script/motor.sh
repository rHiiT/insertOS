#!/bin/sh
# Escolha do motor de um jogo: insertMotor ou RetroArch (docs/motor/levantamento.md, marco 6).
#
# Os launch.sh dos sistemas fazem
#     . /mnt/SDCARD/.tmp_update/script/motor.sh
#     motor_se_ativo <core> "$1"
# antes da linha do RetroArch. Se o core estiver em config/motor_cores.conf
# (um nome por linha, sem "_libretro": gambatte, gpsp, mgba, fake08) e o
# binario existir, este processo vira o insertMotor e o launch.sh termina
# ali. Senao a funcao volta sem fazer nada e o RetroArch abre como sempre.
#
# Lista vazia (o padrao): tudo segue no RetroArch. Para voltar de um sistema
# ao RA basta tirar o core da lista; saves e estados valem nos dois.
#
# INSERT_MOTOR_SYS troca a pasta do sistema (teste no PC).

# motor_ativo <core>: 0 se o core abre no insertMotor (binario, core e lista)
motor_ativo() {
    _sys=${INSERT_MOTOR_SYS:-/mnt/SDCARD/.tmp_update}
    _ra=${INSERT_MOTOR_RA:-/mnt/SDCARD/RetroArch}

    [ -x "$_sys/bin/insertMotor" ] || return 1
    [ -f "$_ra/.retroarch/cores/${1}_libretro.so" ] || return 1
    grep -qx "$1" "$_sys/config/motor_cores.conf" 2> /dev/null || return 1
}

motor_se_ativo() {
    _core=$1
    _rom=$2
    motor_ativo "$_core" || return 0

    echo "insertMotor: $_core $_rom"
    # Ajustes > Ao abrir o jogo > Do inicio: o launcher cria este marcador ao
    # inserir o cartucho (o RetroArch le o mesmo no runtime.sh)
    [ -f "${INSERT_FUNDO:-/tmp}/insert_sem_retomar" ] && export INSERT_SEM_ESTADO=1
    cd "$_ra" || return 0
    exec "$_sys/bin/insertMotor" ".retroarch/cores/${_core}_libretro.so" "$_rom"
}
