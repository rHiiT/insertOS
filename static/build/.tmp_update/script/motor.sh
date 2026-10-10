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

# motor_log <texto>: uma linha em logs/motor.log (so para quem investiga)
motor_log() {
    _l=${INSERT_MOTOR_SYS:-/mnt/SDCARD/.tmp_update}/logs
    mkdir -p "$_l" 2> /dev/null
    # o log do motor cresce a cada jogo (linhas [perf] a cada 5 s): recomeca acima de ~200 KB
    [ "$(wc -c < "$_l/motor.log" 2> /dev/null || echo 0)" -gt 200000 ] && : > "$_l/motor.log"
    echo "$(date +%T) $*" >> "$_l/motor.log" 2> /dev/null
}

# motor_ativo <core>: 0 se o core abre no insertMotor (binario, core e lista)
motor_ativo() {
    _sys=${INSERT_MOTOR_SYS:-/mnt/SDCARD/.tmp_update}
    _ra=${INSERT_MOTOR_RA:-/mnt/SDCARD/RetroArch}

    [ -x "$_sys/bin/insertMotor" ] || { motor_log "$1: binario ausente ou sem permissao ($_sys/bin/insertMotor)"; return 1; }
    [ -f "$_ra/.retroarch/cores/${1}_libretro.so" ] || { motor_log "$1: core ausente em $_ra/.retroarch/cores"; return 1; }
    motor_na_lista "$1" "$_sys/config/motor_cores.conf" || { motor_log "$1: fora de motor_cores.conf"; return 1; }
}

# motor_algum_ativo: 0 se o motor existe e ha algum core ligado em motor_cores.conf
# (o runtime.sh pula o painel Abrindo o jogo: o proprio motor mostra o fundo na hora)
motor_algum_ativo() {
    _sys=${INSERT_MOTOR_SYS:-/mnt/SDCARD/.tmp_update}
    [ -x "$_sys/bin/insertMotor" ] || return 1
    while IFS= read -r _linha || [ -n "$_linha" ]; do
        case "$_linha" in
            "" | "#"*) ;;
            *) return 0 ;;
        esac
    done < "$_sys/config/motor_cores.conf" 2> /dev/null
    return 1
}

# motor_na_lista <core> <arquivo>: linha exata, sem grep (o do Miyoo nao aceita -x)
motor_na_lista() {
    while IFS= read -r _linha || [ -n "$_linha" ]; do
        [ "$_linha" = "$1" ] && return 0
    done < "$2" 2> /dev/null
    return 1
}

motor_se_ativo() {
    _core=$1
    _rom=$2
    motor_log "$_core: motor_se_ativo chamado"
    motor_ativo "$_core" || return 0

    echo "insertMotor: $_core $_rom"
    # Ajustes > Ao abrir o jogo > Do inicio: o launcher cria este marcador ao
    # inserir o cartucho (o RetroArch le o mesmo no runtime.sh)
    [ -f "${INSERT_FUNDO:-/tmp}/insert_sem_retomar" ] && export INSERT_SEM_ESTADO=1
    cd "$_ra" || return 0
    # libmi_* (audio e sys da Miyoo) ficam em /customer/lib, fora do caminho
    # que o runtime.sh deixa para o jogo
    export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:/customer/lib:/config/lib"
    # logs/motor.log: saida do ultimo jogo (erro de biblioteca, core, etc.)
    mkdir -p "$_sys/logs" 2> /dev/null
    motor_log "$_core: exec insertMotor $_rom"
    exec "$_sys/bin/insertMotor" ".retroarch/cores/${_core}_libretro.so" "$_rom" >> "$_sys/logs/motor.log" 2>&1
}
