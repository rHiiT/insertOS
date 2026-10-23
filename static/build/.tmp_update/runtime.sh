#!/bin/sh
sysdir=/mnt/SDCARD/.tmp_update
miyoodir=/mnt/SDCARD/miyoo
export LD_LIBRARY_PATH="/lib:/config/lib:$miyoodir/lib:$sysdir/lib:$sysdir/lib/parasyte"
export PATH="$sysdir/bin:$PATH"

logfile=$(basename "$0" .sh)
. $sysdir/script/log.sh
# Registro de uso (docs/registro.md): boot, jogo aberto e fechado, desligar
if [ -f $sysdir/script/registro.sh ]; then
    . $sysdir/script/registro.sh
else
    registro() { :; }
    registro_ms() { echo 0; }
fi

MODEL_MM=283
MODEL_MMP=354
screen_resolution="640x480"

main() {
    # Set model ID
    axp 0 > /dev/null
    export DEVICE_ID=$([ $? -eq 0 ] && echo $MODEL_MMP || echo $MODEL_MM)
    echo -n "$DEVICE_ID" > /tmp/deviceModel

    SERIAL_NUMBER=$(read_uuid)
    echo -n "$SERIAL_NUMBER" > /tmp/deviceSN

    touch /tmp/is_booting
    check_installer
    clear_logs

    init_system
    update_time

    # Economia fixa do processador (desempenho.sh) e o diagnostico do
    # aparelho, em segundo plano: so le o sistema e grava logs/diagnostico.txt
    $sysdir/script/desempenho.sh aplicar
    $sysdir/script/diagnostico.sh > /dev/null 2>&1 &

    # Remount passwd/group to add our own users
    mount -o bind $sysdir/config/passwd /etc/passwd
    mount -o bind $sysdir/config/group /etc/group

    # Start the battery monitor
    batmon &

    # Reapply theme
    system_theme="$(/customer/app/jsonval theme)"
    active_theme="$(cat $sysdir/config/active_theme)"

    if [ "$system_theme" == "./" ] || [ "$system_theme" != "$active_theme" ] || [ ! -d "$system_theme" ]; then
        themeSwitcher --reapply_icons
    fi

    # Check is charging
    if [ $DEVICE_ID -eq $MODEL_MM ]; then
        is_charging=$(cat /sys/devices/gpiochip0/gpio/gpio59/value)
    elif [ $DEVICE_ID -eq $MODEL_MMP ]; then
        axp_status="0x$(axp 0 | cut -d':' -f2)"
        is_charging=$([ $(($axp_status & 0x4)) -eq 4 ] && echo 1 || echo 0)
    fi

    # Show charging animation
    if [ $is_charging -eq 1 ]; then
        cd $sysdir
        chargingState
    fi

    # Make sure MainUI doesn't show charging animation
    touch /tmp/no_charging_ui

    # Check if blf needs enabling
    if [ -f $sysdir/config/.blf ]; then
        /mnt/SDCARD/.tmp_update/script/blue_light.sh check &
    elif [ -f $sysdir/config/.blfOn ]; then
        /mnt/SDCARD/.tmp_update/script/blue_light.sh enable &
    fi

    cd $sysdir
    # Em segundo plano: o cartucho 3D gira enquanto o boot segue, ate o
    # launcher (ou parar_boot_animado) cobrir a tela
    bootScreen "Boot" &

    # Set filebrowser branding to "insertOS" and apply custom theme
    if [ -f "$sysdir/config/filebrowser/first.run" ]; then
        $sysdir/bin/filebrowser config set --branding.name "insertOS" -d $sysdir/config/filebrowser/filebrowser.db
        $sysdir/bin/filebrowser config set --branding.files "$sysdir/config/filebrowser/theme" -d $sysdir/config/filebrowser/filebrowser.db

        rm "$sysdir/config/filebrowser/first.run"
    fi

    # Start networking (Checks networking, checks timezone)
    start_networking

    # Start the key monitor
    keymon &

    # Init
    rm /tmp/.offOrder 2> /dev/null
    HOME=/mnt/SDCARD/RetroArch/

    # Disable VNC server flag at boot
    if [ -f "$sysdir/config/.vncServer" ]; then
        rm "$sysdir/config/.vncServer"
    fi

    # Detect if MENU button is held
    detectKey 1
    menu_pressed=$?

    if [ $menu_pressed -eq 0 ]; then
        rm -f "$sysdir/cmd_to_run.sh" 2> /dev/null
    fi

    if [ $DEVICE_ID -eq $MODEL_MMP ] && [ -f /mnt/SDCARD/RetroArch/retroarch_miyoo354 ]; then
        # Mount miyoo354 RA version
        mount -o bind /mnt/SDCARD/RetroArch/retroarch_miyoo354 /mnt/SDCARD/RetroArch/retroarch
    fi

    # Bind arcade name library to customer path
    mount -o bind $miyoodir/lib/libgamename.so /customer/lib/libgamename.so

    rm -rf /tmp/is_booting

    #EmuDeck - Startup scripts
    mkdir -p "$sysdir/startup"
    mkdir -p "$sysdir/checkoff"
    startup_scripts=$(find "$sysdir/startup" -type f -name "*.sh")

    for startup_script in $startup_scripts; do
        sh "$startup_script"
    done

    # Auto launch
    if [ ! -f $sysdir/config/.noAutoStart ]; then
        state_change check_game
    else
        rm -f "$sysdir/cmd_to_run.sh" 2> /dev/null
    fi

    # Only launch startup app if not quick switching
    if [ ! -f /tmp/quick_switch ]; then
        startup_app=$(cat $sysdir/config/startup/app)

        # O GameSwitcher saiu do insertOS: startup_app=1 nao abre mais nada
        if [ $startup_app -eq 2 ] && [ -x ./retroarch ]; then
            log "\n\n:: STARTUP APP: RetroArch\n\n"
            echo "LD_PRELOAD=$miyoodir/lib/libpadsp.so ./retroarch -v" > $sysdir/cmd_to_run.sh
            touch /tmp/quick_switch
        elif [ $startup_app -eq 3 ]; then
            log "\n\n:: STARTUP APP: AdvanceMENU\n\n"
            touch /tmp/run_advmenu
        fi
    fi

    state_change check_switcher
    set_startup_tab
    # ms: do kernel ate aqui (o launcher abre em seguida)
    registro runtime sistema_ligado "modelo=$DEVICE_ID" "versao=$(cat $sysdir/onionVersion/version.txt 2> /dev/null)" \
        "ms=$(registro_ms)"
    registro_bateria runtime ligado &
    # Bateria a cada 5 min em qualquer estado (jogo, biblioteca, suspenso): o %/hora sai de uma sessao
    # longa, sem depender de abrir e fechar jogo. A analise separa os estados pela linha do tempo.
    # Abaixo de 20% o intervalo cai para 1 min: o fim da descarga e onde o medidor e a tensao divergem.
    (
        while true; do
            _bat=100
            read -r _bat 2> /dev/null < /tmp/percBat
            if [ "${_bat:-100}" -lt 20 ] 2> /dev/null; then sleep 60; else sleep 300; fi
            registro_bateria runtime periodico
            sync # descarregar ate apagar: sem isso o ultimo ponto da curva fica no cache e se perde
        done
    ) &
    # Main runtime loop
    while true; do
        state_change check_main_ui
        state_change check_game_menu
        state_change check_game
        state_change check_switcher
    done
}

state_change() {
    log "state change: $1"
    runifnecessary "keymon" keymon
    check_networking
    touch /tmp/state_changed
    sync
    eval "$1"
}

set_prev_state() {
    echo "$1" > /tmp/prev_state
}

clear_logs() {
    mkdir -p $sysdir/logs

    cd $sysdir/logs
    rm -f \
        ./MainUI.log \
        ./keymon.log \
        ./game_list_options.log \
        ./dnsmasq.log \
        ./ftp.log \
        ./runtime.log \
        ./update_networking.log \
        ./easy_netplay.log \
        2> /dev/null
}

check_main_ui() {
    if [ ! -f $sysdir/cmd_to_run.sh ]; then
        if [ -f /tmp/run_advmenu ]; then
            rm /tmp/run_advmenu
            $sysdir/bin/adv/run_advmenu.sh
        else
            launch_main_ui
        fi

        check_off_order "End"
    fi
}

insert_launcher=$sysdir/bin/insertLauncher

# O bootScreen "Boot" gira o cartucho em segundo plano (pid em
# /tmp/boot_animado.pid) ate alguem cobrir a tela. O launcher o para sozinho
# antes do primeiro quadro; os outros caminhos (jogo retomado ao ligar,
# MainUI de reserva, desligar) chamam esta funcao antes de desenhar.
parar_boot_animado() {
    [ -f /tmp/boot_animado.pid ] || return 0
    _pid=$(cat /tmp/boot_animado.pid)
    rm -f /tmp/boot_animado.pid
    # so se o pid ainda for o bootScreen (um arquivo velho apontaria para outro processo)
    grep -q '^bootScreen' "/proc/$_pid/comm" 2> /dev/null || return 0
    kill -USR1 "$_pid" 2> /dev/null
    _i=0
    while kill -0 "$_pid" 2> /dev/null && [ $_i -lt 30 ]; do
        usleep 10000
        _i=$((_i + 1))
    done
    kill -0 "$_pid" 2> /dev/null && kill -9 "$_pid" 2> /dev/null
}

# O insertOS usa o proprio launcher no lugar do MainUI. Para voltar ao
# MainUI (diagnostico): touch $sysdir/config/.useStockMainUI
launch_main_ui() {
    if [ -x "$insert_launcher" ] && [ ! -f $sysdir/config/.useStockMainUI ]; then
        launch_insert_launcher
        return
    fi

    log "\n:: Launch MainUI"
    parar_boot_animado

    cd $sysdir

    # Generate battery percentage image
    mainUiBatPerc

    # Hide any new recents if applicable
    check_hide_recents

    # Ensure we've mounted the correct MainUI binary
    mount_main_ui

    # Wifi state before
    wifi_setting=$(/customer/app/jsonval wifi)

    start_audioserver

    mute_theme_bgm

    # MainUI launch
    cd $miyoodir/app
    PATH="$miyoodir/app:$PATH" \
        LD_LIBRARY_PATH="$miyoodir/lib:/config/lib:/lib" \
        LD_PRELOAD="$miyoodir/lib/libpadsp.so" \
        ./MainUI 2>&1 > /dev/null

    # Merge the last game launched into the recent list
    check_hide_recents

    # Check if wifi setting changed
    if [ $(/customer/app/jsonval wifi) -ne $wifi_setting ]; then
        touch /tmp/network_changed
        rm /tmp/ntp_synced 2> /dev/null
        sync
    fi

    $sysdir/bin/freemma
    mv -f /tmp/cmd_to_run.sh $sysdir/cmd_to_run.sh

    set_prev_state "mainui"
}

launch_insert_launcher() {
    log "\n:: Launch insertLauncher"

    cd $sysdir
    rm -f /tmp/mapa_controles_na_tela

    # Mesma lista que o MainUI usaria: oculta quando "Mostrar recentes" esta desligado
    if [ -f $sysdir/config/.showRecents ]; then
        recents=$recentlist
    else
        recents=$recentlist_hidden
    fi

    registro runtime launcher_lancado
    # o launcher cria o proprio fundo; o gerado pelo runtime (--fundo-jogo) deixa de valer
    rm -f /tmp/insert_fundo_gerado
    # Sons da interface (docs/ux/sons.md): o audioserver segura o /dev/dsp e o libpadsp leva o open do
    # launcher a ele, o mesmo caminho do motor. O servidor sobe em segundo plano (o primeiro som vem
    # bem depois do primeiro quadro) e o launcher tira o LD_PRELOAD do proprio ambiente ao abrir, para
    # os processos que ele inicia (Wi-Fi, curl) nao herdarem o libpadsp.
    start_audioserver &
    LD_PRELOAD="$miyoodir/lib/libpadsp.so" "$insert_launcher" \
        /mnt/SDCARD/Roms \
        $sysdir/res \
        $sysdir/res/fonts/DepartureMono-Regular.otf \
        /tmp/cmd_to_run.sh \
        $sysdir/config/insertLauncher.state \
        "$recents" 2>&1 > /dev/null

    t_saida_launcher=$(registro_ms) # medicao: do launcher fechar ate o jogo abrir
    parar_boot_animado # o launcher ja o parou no primeiro quadro; aqui so por garantia
    # Libera a memoria de video antes do jogo, como depois do MainUI
    $sysdir/bin/freemma
    # Jogo escolhido na biblioteca: o ultimo quadro do launcher e o mapa dos
    # controles (controles_jogo.c), que fica na tela enquanto o jogo carrega
    # no lugar do aviso CARREGANDO
    [ -f /tmp/cmd_to_run.sh ] && touch /tmp/mapa_controles_na_tela
    mv -f /tmp/cmd_to_run.sh $sysdir/cmd_to_run.sh 2> /dev/null

    set_prev_state "mainui"
}

check_game_menu() {
    if [ ! -f /tmp/launch_alt ]; then
        return
    fi

    rm -f /tmp/launch_alt

    if [ ! -f $sysdir/cmd_to_run.sh ]; then
        return
    fi

    launch_game_menu
}

launch_game_menu() {
    log "\n\n:: GLO\n\n"

    cd $sysdir
    ./script/game_list_options.sh

    if [ $? -ne 0 ]; then
        log "\n\n< Back to MainUI\n\n"
        rm -f $sysdir/cmd_to_run.sh 2> /dev/null
        check_off_order "End"
    fi
}

check_game() {
    # Game launch
    if [ -f $sysdir/cmd_to_run.sh ]; then
        # O cartucho do boot segue girando se o insertMotor assume a tela (launch_game decide)
        launch_game
    fi
}

check_is_game() {
    echo "$1" | grep -q "retroarch/cores" || echo "$1" | grep -q "/../../Roms/" || echo "$1" | grep -q "/mnt/SDCARD/Roms/"
}

change_resolution() {
    res_x=""
    res_y=""

    if [ -n "$1" ]; then
        res_x=$(echo "$1" | cut -d 'x' -f 1)
        res_y=$(echo "$1" | cut -d 'x' -f 2)
    else
        res_x=$(echo "$screen_resolution" | cut -d 'x' -f 1)
        res_y=$(echo "$screen_resolution" | cut -d 'x' -f 2)
    fi
    log "Changing resolution to $res_x x $res_y"

    bootScreen clear

    fbset -g "$res_x" "$res_y" "$res_x" "$((res_y * 2))" 32
    # inform batmon and keymon of resolution change
    killall -SIGUSR1 batmon
    killall -SIGUSR1 keymon
}

launch_game() {
    log "\n:: Launch game"
    t_lg0=$(registro_ms)
    . "$sysdir/script/motor.sh"
    cmd=$(cat $sysdir/cmd_to_run.sh)
    TZ_VALUE=$(cat "$sysdir/config/.tz")

    is_game=0
    rompath=""
    romext=""
    romcfgpath=""
    retroarch_core=""
    full_resolution_path=""
    launch_script=""
    t_jogo=""

    start_audioserver
    save_settings

    if check_is_game "$cmd"; then
        # Extract rom path
        rompath=$(echo "$cmd" | awk '{ st = index($0,"\" \""); print substr($0,st+3,length($0)-st-3)}')

        # Check for custom launch script
        if echo "$rompath" | grep -q ":"; then
            launch_script=$(echo "$rompath" | awk '{split($0,a,":"); print a[1]}')
            rompath=$(echo "$rompath" | awk '{split($0,a,":"); print a[2]}')
            echo "LD_PRELOAD=/mnt/SDCARD/miyoo/app/../lib/libpadsp.so \"$launch_script\" \"$rompath\"" > $sysdir/cmd_to_run.sh
        fi

        orig_path="$rompath"
        romext=$(echo "$(basename "$rompath")" | awk -F. '{print tolower($NF)}')

        if [ "$romext" != "miyoocmd" ]; then
            # Resolve real path
            if [ -f "$rompath" ]; then
                rompath=$(realpath "$rompath")
            fi

            # Update cmd_to_run with resolved path
            if [ "$rompath" != "$orig_path" ]; then
                temp=$(cat $sysdir/cmd_to_run.sh)
                cmd_replaced=$(echo "$temp" | rev | sed 's/^"[^"]*"//g' | rev)"\"$rompath\""
                echo "$cmd_replaced" > $sysdir/cmd_to_run.sh
            fi

            # Game config path
            romcfgpath="$(dirname "$rompath")/.game_config/$(basename "$rompath" ".$romext").cfg"
            log "rompath: $rompath (ext: $romext)"
            log "romcfgpath: $romcfgpath"
            is_game=1
        fi
    fi

    full_resolution_path="$(get_full_resolution_path)"

    if [ -z "$launch_script" ]; then
        launch_script=$(echo "$cmd" | awk -F'"' '{print $2}')
    fi

    if [ $is_game -eq 1 ]; then
        if [ -f "$launch_script" ] && cat "$launch_script" | grep -q '.retroarch/cores'; then
            # Override core if needed
            override_game_core "$romcfgpath" "$launch_script"
        fi

        t_lg2=$(registro_ms)
        # Handle dollar sign
        if echo "$rompath" | grep -q "\$"; then
            temp=$(cat $sysdir/cmd_to_run.sh)
            echo "$temp" | sed 's/\$/\\\$/g' > $sysdir/cmd_to_run.sh
        fi

        # Kill services for maximum performance
        if [ ! -f $sysdir/config/.keepServicesAlive ]; then
            for process in dropbear bftpd filebrowser telnetd smbd; do
                if is_running $process; then
                    killall -9 $process
                fi
            done
        fi

        t_lg3=$(registro_ms)
        playActivity start "$rompath"
        t_lg4=$(registro_ms)
        # Historico de versoes do save (docs/ux/conectar-celular.md): guarda o
        # .srm de agora, se mudou desde a ultima versao (saves copiados por fora)
        [ -x "$insert_launcher" ] && "$insert_launcher" --historico "$rompath"

        t_lg5=$(registro_ms)
        # Economia fixa do processador (desempenho.sh)
        $sysdir/script/desempenho.sh aplicar
        t_lg6=$(registro_ms)
    fi

    # Prevent quick switch loop
    rm -f /tmp/quick_switch 2> /dev/null
    rm -f /tmp/.forceKillRetroarch 2> /dev/null # do jogo anterior (keymon matou um RetroArch travado)
    rm -f /tmp/force_auto_load_state 2> /dev/null

    log "----- COMMAND:"
    log "$(cat $sysdir/cmd_to_run.sh)"

    if [ $is_game -eq 0 ] || [ -f "$rompath" ]; then
        if [ "$romext" == "miyoocmd" ]; then
            parar_boot_animado
            /mnt/SDCARD/.tmp_update/script/remove_last_recent_entry.sh
            emupath=$(dirname $(echo "$cmd" | awk '{ gsub(/"/, "", $2); st = index($2,".."); if (st) { print substr($2,0,st) } else { print $2 } }'))
            cd "$emupath"
            chmod a+x "$rompath"
            "$rompath" "$rompath" "$emupath"
            retval=$?
        else
            # Resumo ao ligar: o cartucho do boot gira ate o primeiro quadro do jogo, quando o
            # insertMotor o para (cobre os ~2,3 s do init de video e a leitura da ROM). Com o
            # RetroArch, ou fora de jogo, o cartucho sai antes de qualquer desenho na tela.
            if [ $is_game -eq 1 ]; then
                registro_jogo
            fi
            if ! { [ $is_game -eq 1 ] && motor_ativo "$reg_core"; }; then
                parar_boot_animado
            fi

            # Change resolution if needed
            if [ -f /tmp/new_res_available ] && [ -f "$full_resolution_path" ]; then
                log "Found full_resolution file, changing resolution to 560p"
                change_resolution
            fi

            if [ -f /tmp/mapa_controles_na_tela ]; then
                rm -f /tmp/mapa_controles_na_tela
            elif [ $is_game -eq 1 ] && [ ! -f /tmp/new_res_available ] && ! motor_algum_ativo; then
                # Jogo que nao saiu da biblioteca (volta depois de desligar,
                # troca de jogo): "Abrindo o jogo..." no visual do launcher,
                # no lugar do painel CARREGANDO do Onion. Sem &: o quadro fica
                # pronto antes de o RetroArch desenhar por cima.
                bootScreen Loading
                sync
            fi

            # GAME LAUNCH
            cd /mnt/SDCARD/RetroArch
            # force_retroarch_cfg regrava o retroarch.cfg linha a linha (patch_ra_cfg.sh: ~2,2 s
            # medidos no aparelho) e so serve ao RetroArch; o motor le o .opt, o .btn e os marcadores
            if [ $is_game -eq 1 ]; then
                registro_jogo
            fi
            if [ $is_game -eq 1 ] && motor_ativo "$reg_core"; then
                log "insertMotor: $reg_core, sem retroarch.cfg"
                # Jogo aberto sem passar pela biblioteca (o resumo ao ligar o
                # aparelho): o launcher nao criou o fundo e o marcador de tela
                # cheia em /tmp. Gera a partir do estado, para a imagem seguir
                # Ajustes > Imagem do jogo.
                # /tmp/insert_fundo_gerado marca o fundo criado aqui (nao pelo
                # launcher): ele e de um jogo anterior, entao descarta e gera de
                # novo. O fundo do launcher (sem o marcador) e respeitado.
                if [ -f /tmp/insert_fundo_gerado ]; then
                    rm -f /tmp/insert_fundo.raw /tmp/insert_cheia /tmp/insert_fundo_gerado
                fi
                if [ ! -f /tmp/insert_fundo.raw ] && [ -x "$insert_launcher" ]; then
                    t_fundo=$(registro_ms)
                    "$insert_launcher" --fundo-jogo "$sysdir/config/insertLauncher.state" "$rompath"
                    touch /tmp/insert_fundo_gerado
                    registro runtime fundo_jogo "ms=$(($(registro_ms) - t_fundo))"
                    log "fundo do jogo gerado a partir do estado"
                fi
            else
                force_retroarch_cfg
            fi

            if [ $is_game -eq 1 ]; then
                registro_jogo
                registro runtime jogo_aberto "sistema=$reg_sistema" "core=$reg_core" "arquivo=${rompath##*/}"
                registro_bateria runtime jogo_aberto &
                t_jogo=$(registro_ms)
            fi

            if [ $is_game -eq 1 ]; then # onde os segundos entre o launcher fechar e o jogo abrir vao
                t_lg7=$(registro_ms)
                registro runtime abrindo_fases "desde_launcher_ms=$((t_lg0 - ${t_saida_launcher:-t_lg0}))" \
                    "preparo_ms=$((t_lg2 - t_lg0))" "servicos_ms=$((t_lg3 - t_lg2))" "atividade_ms=$((t_lg4 - t_lg3))" \
                    "historico_ms=$((t_lg5 - t_lg4))" "economia_ms=$((t_lg6 - t_lg5))" "ate_o_comando_ms=$((t_lg7 - t_lg6))"
            fi
            # make the cmd_to_run shell env aware of the new timezone
            # INSERT_SEM_ESTADO so vale para esta abertura: nao fica no cmd_to_run.sh,
            # que o resumo ao ligar reexecuta e deve retomar o ponto salvo
            if [ -n "$sem_estado_agora" ]; then
                INSERT_SEM_ESTADO=1 TZ="$TZ_VALUE" $sysdir/cmd_to_run.sh
            else
                TZ="$TZ_VALUE" $sysdir/cmd_to_run.sh
            fi
            retval=$?
            sem_estado_agora=""
            parar_boot_animado # o motor o para no primeiro quadro; aqui so se ele caiu antes

            if [ -f /tmp/new_res_available ]; then
                # Restore resolution
                change_resolution "640x480"
            fi

            if [ $is_game -eq 1 ] && [ ! -f /tmp/.offOrder ] && [ -f /tmp/.displaySavingMessage ]; then
                rm /tmp/.displaySavingMessage
                bootScreen Saving
                sync
            fi
        fi
    else
        retval=404
    fi

    log "cmd retval: $retval"

    if [ $is_game -eq 1 ]; then
        reg_resultado=ok
        if [ $retval -eq 404 ]; then
            reg_resultado=nao_encontrado
        elif [ $retval -ge 128 ] && [ $retval -ne 143 ] && [ $retval -ne 255 ] && [ ! -f /tmp/.forceKillRetroarch ]; then
            reg_resultado=fechou_sozinho
        fi
        reg_ms="" # duracao da partida (sem ela se o jogo nem abriu)
        if [ -n "$t_jogo" ]; then
            reg_ms="ms=$(($(registro_ms) - t_jogo))"
        else
            registro_jogo
        fi
        registro runtime jogo_fechado "sistema=$reg_sistema" "core=$reg_core" "arquivo=${rompath##*/}" \
            "codigo=$retval" "resultado=$reg_resultado" $reg_ms
        registro_bateria runtime jogo_fechado &
        if [ "$reg_resultado" = fechou_sozinho ]; then
            guardar_falha "$retval" "$reg_sistema" "$reg_core" "${rompath##*/}"
        fi
    fi

    if [ $retval -eq 404 ]; then
        bootScreen ErroArquivo
        sleep 3
    elif [ $retval -ge 128 ] && [ $retval -ne 143 ] && [ $retval -ne 255 ] && [ ! -f /tmp/.forceKillRetroarch ]; then
        bootScreen ErroJogo "Código do erro: $retval"
        sleep 3
    fi

    launch_game_postprocess $is_game "$launch_script" "$rompath"
}

# Sistema (pasta do Emu) e core do jogo, para o registro de uso: o core do
# .game_config (override_game_core) ou o que o launch.sh chama
# Jogo que caiu sozinho (sinal, nao o desligar do keymon): alem do jogo_fechado, um evento
# jogo_falhou com o sinal (11 = SEGV, 7 = BUS, 6 = ABRT) e o arquivo falha_<mono>.txt com a cauda do
# motor.log, para ver o que o motor disse antes de cair. Guarda so as 5 ultimas.
guardar_falha() {
    _gf_dir=$sysdir/logs
    _gf_arq=$_gf_dir/falha_$(registro_ms).txt
    {
        echo "codigo=$1 sinal=$(($1 - 128)) sistema=$2 core=$3 arquivo=$4"
        echo "--- cauda do motor.log (so vale se o core e do motor)"
        tail -n 60 "$_gf_dir/motor.log" 2> /dev/null
    } > "$_gf_arq" 2> /dev/null
    registro runtime jogo_falhou "sistema=$2" "core=$3" "arquivo=$4" "codigo=$1" "sinal=$(($1 - 128))" \
        "log=${_gf_arq##*/}"
    ls -t "$_gf_dir"/falha_*.txt 2> /dev/null | tail -n +6 | while read -r _gf_velho; do
        rm -f "$_gf_velho"
    done
}

registro_jogo() {
    reg_sistema=${launch_script%/*}
    reg_sistema=${reg_sistema##*/}
    reg_core=${retroarch_core%_libretro}
    if [ -z "$reg_core" ] && [ -f "$launch_script" ]; then
        reg_core=$(sed -n -e 's/^default_core=\([a-z0-9_]*\).*/\1/p' \
            -e 's/.*cores\/\([a-z0-9_]*\)_libretro\.so.*/\1/p' "$launch_script" | head -n 1)
    fi
}

force_retroarch_cfg() {
    # Enable network commands in RetroArch
    # insertOS: jogo como no console original, sem hotkeys do RetroArch.
    # Reaplicado a cada jogo porque o MENU+A da biblioteca abre os ajustes do RA.
    # Imagem pixel perfect (padrao): escala inteira, sem filtro, proporcao do
    # core (GB/GBC em 3x, GBA em 2x). Tela cheia (Ajustes > Imagem do
    # jogo; o launcher cria /tmp/insert_cheia ao inserir o cartucho): maior
    # tamanho que cabe sem distorcer, com filtro bilinear. As bordas recebem o
    # fundo do launcher (/tmp/insert_fundo.cfg, overlay); sem ele, nenhum.
    if [ -f /tmp/insert_fundo.cfg ]; then
        overlay=/tmp/insert_fundo.cfg
    else
        overlay=""
    fi
    if [ -f /tmp/insert_cheia ]; then
        escala_inteira=false
        filtro_ipu=1
    else
        escala_inteira=true
        filtro_ipu=2
    fi
    # Ajustes > Ao abrir o jogo > Do inicio: o launcher cria /tmp/insert_sem_retomar
    # ao inserir o cartucho; sem ele, o jogo volta de onde parou (ponto salvo automatico)
    if [ -f /tmp/insert_sem_retomar ]; then
        auto_load=false
    else
        auto_load=true
    fi
    cat > /tmp/onion_ra_patch.cfg <<- EOM
network_cmd_enable = "true"
savestate_auto_load = "$auto_load"
video_scale_integer = "$escala_inteira"
video_scale_integer_overscale = "false"
video_smooth = "false"
video_dingux_ipu_filter_type = "$filtro_ipu"
aspect_ratio_index = "22"
input_overlay = "$overlay"
input_overlay_enable = "true"
input_overlay_opacity = "1.000000"
input_overlay_hide_in_menu = "true"
input_enable_hotkey_btn = "nul"
input_menu_toggle_btn = "nul"
input_fps_toggle_btn = "nul"
input_rewind_btn = "nul"
input_toggle_fast_forward_btn = "nul"
input_load_state_btn = "nul"
input_save_state_btn = "nul"
input_state_slot_decrease_btn = "nul"
input_state_slot_increase_btn = "nul"
input_toggle_fullscreen_btn = "nul"
EOM

    $sysdir/script/patch_ra_cfg.sh /tmp/onion_ra_patch.cfg

    rm /tmp/onion_ra_patch.cfg
}

override_game_core() {
    romcfgpath="$1"
    launch_path="$2"

    retroarch_core=""

    # Determine the appropriate appendconfig
    if [ -f /tmp/reset_game ]; then
        echo -e "savestate_auto_load = \"false\"\nconfig_save_on_exit = \"false\"\n" > /tmp/reset.cfg
        appendconfig="/tmp/reset.cfg"
        rm /tmp/reset_game
    elif [ -f /tmp/force_auto_load_state ]; then
        echo -e "savestate_auto_load = \"true\"\nconfig_save_on_exit = \"false\"\n" > /tmp/auto_load_state.cfg
        appendconfig="/tmp/auto_load_state.cfg"
        rm /tmp/force_auto_load_state
    else
        appendconfig=""
    fi

    # Extract the core name from the ROM's config file
    if [ -f "$romcfgpath" ]; then
        romcfg=$(cat "$romcfgpath")
        retroarch_core=$(get_info_value "$romcfg" core)
    fi

    # Check if core override is specified in the ROM's config
    if [ ! -z "$retroarch_core" ]; then
        corepath=".retroarch/cores/$retroarch_core.so"
        log "Overriding core to: $retroarch_core"

        if [ -f "/mnt/SDCARD/RetroArch/$corepath" ]; then
            . "$sysdir/script/motor.sh"
            if motor_ativo "${retroarch_core%_libretro}"; then
                # Troca de core (GBA: gpSP/mGBA) no insertMotor; "do inicio"
                # vale tambem para o jogo que o RA abriria com /tmp/reset.cfg
                # (so na execucao imediata: ver sem_estado_agora no lancamento)
                sem_estado_agora=""
                if [ -f /tmp/insert_sem_retomar ] || [ "$appendconfig" = "/tmp/reset.cfg" ]; then
                    sem_estado_agora=1
                fi
                echo "LD_PRELOAD=$miyoodir/lib/libpadsp.so $sysdir/bin/insertMotor \"$corepath\" \"$rompath\"" > $sysdir/cmd_to_run.sh
                log "insertMotor: core $retroarch_core"
            elif [ -z "$appendconfig" ]; then
                # No appendconfig needed
                echo "LD_PRELOAD=$miyoodir/lib/libpadsp.so ./retroarch -v -L \"$corepath\" \"$rompath\"" > $sysdir/cmd_to_run.sh
            else
                # Inject appendconfig directly into the final runtime command
                echo "LD_PRELOAD=$miyoodir/lib/libpadsp.so ./retroarch -v --appendconfig \"$appendconfig\" -L \"$corepath\" \"$rompath\"" > $sysdir/cmd_to_run.sh
            fi
            return 0 # Success
        else
            log "Specified core not found: $corepath"
        fi
    fi

    # Add appendconfig to the launch script if necessary
    if [ ! -z "$appendconfig" ]; then
        if grep -q -- "--appendconfig" "$launch_path"; then
            # Update existing appendconfig in the script
            sed -i "s|--appendconfig \".*\"|--appendconfig \"$appendconfig\"|g" "$launch_path"
            log "Updated existing appendconfig in launch script: $appendconfig (path: $launch_path)"
        else
            # Inject appendconfig argument into the command
            sed -i "s|./retroarch -v|& --appendconfig \"$appendconfig\"|g" "$launch_path"
            log "Injected appendconfig into launch script: $appendconfig (path: $launch_path)"
        fi
    fi
}

cleanup_appendconfig() {
    launch_path="$1"

    if [ ! -f /tmp/quick_switch ]; then
        # Cleanup `cmd_to_run.sh` by removing any existing appendconfig
        if [ -f "$sysdir/cmd_to_run.sh" ]; then
            cmd=$(cat $sysdir/cmd_to_run.sh)
            if echo "$cmd" | grep -q "/tmp/reset.cfg"; then
                echo "$cmd" | sed 's/ --appendconfig \"\/tmp\/reset.cfg\"//g' > $sysdir/cmd_to_run.sh
            elif echo "$cmd" | grep -q "/tmp/auto_load_state.cfg"; then
                echo "$cmd" | sed 's/ --appendconfig \"\/tmp\/auto_load_state.cfg\"//g' > $sysdir/cmd_to_run.sh
            fi
        fi
    fi

    # Clean up launch_path: Remove explicit appendconfig paths
    if [ -w "$launch_path" ]; then
        if grep -q '/tmp/reset.cfg' "$launch_path"; then
            sed -i 's| --appendconfig "/tmp/reset.cfg"||g' "$launch_path"
            log "Removed /tmp/reset.cfg from $launch_path"
        elif grep -q '/tmp/auto_load_state.cfg' "$launch_path"; then
            sed -i 's| --appendconfig "/tmp/auto_load_state.cfg"||g' "$launch_path"
            log "Removed /tmp/auto_load_state.cfg from $launch_path"
        fi
    fi
}

launch_game_postprocess() {
    is_game=$1
    launch_path="$2"
    rompath="$3"

    t_pp0=$(registro_ms)
    # De volta a economia (apps mexem no governor); sem o script, o ondemand
    # de sempre do Onion
    $sysdir/script/desempenho.sh aplicar || echo ondemand > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
    t_pp1=$(registro_ms)

    # Reset flags
    rm /tmp/stay_awake 2> /dev/null

    # TIMER END + SHUTDOWN CHECK
    if [ $is_game -eq 1 ]; then
        cd $sysdir
        playActivity stop "$rompath"
        t_pp2=$(registro_ms)
        # O jogo gravou: a versao nova do save entra no historico
        [ -x "$insert_launcher" ] && "$insert_launcher" --historico "$rompath"
        t_pp3=$(registro_ms)

        # Remove appended configs
        cleanup_appendconfig "$launch_path"

        if [ -f /tmp/.lowBat ]; then
            bootScreen lowBat
            sleep 3
            touch /tmp/.offOrder
        fi

        # Reset networking if needed
        if [ ! -f "$sysdir/config/.keepServicesAlive" ]; then
            for service in smbd http ssh ftp telnet; do
                if [ -f "$sysdir/config/.${service}State" ]; then
                    touch /tmp/network_changed
                    break
                fi
            done
        fi

        # Onde vao os ms entre jogo_fechado e o launcher (volta para a biblioteca)
        registro runtime volta_fases "economia_ms=$((t_pp1 - t_pp0))" "atividade_ms=$((t_pp2 - t_pp1))" \
            "historico_ms=$((t_pp3 - t_pp2))" "resto_ms=$(($(registro_ms) - t_pp3))"
        set_prev_state "game"
        check_off_order "End_Save"
    else
        set_prev_state "app"
        check_off_order "End"
    fi
}

get_full_resolution_path() {
    if [ -f /tmp/new_res_available ]; then
        # Check if the program to be launched supports 560p
        # Different programs need different checks (Apps vs Ports vs the rest)
        if grep -qF "/mnt/SDCARD/App/" $sysdir/cmd_to_run.sh; then
            # ----- App launch ----- #

            echo "$(cat $sysdir/cmd_to_run.sh | cut -d' ' -f 2 | sed 's/;/\/full_resolution/')"

        elif grep -qF "/mnt/SDCARD/Roms/PORTS/" $sysdir/cmd_to_run.sh; then
            # ----- Port launch ----- #

            dot_port_path=$(grep -o '\/mnt\/SDCARD\/Roms\/PORTS.*\.port' $sysdir/cmd_to_run.sh)

            if grep -qF "FullResolution=1" "$dot_port_path"; then
                # Look for FullResolution=1 in the .port file
                # set full_resolution_path to a file that will always exist
                echo "/tmp/new_res_available"
            fi

        else
            # ----- Everything else ----- #
            echo "$(grep -o '".*launch\.sh"' $sysdir/cmd_to_run.sh | sed 's/"//g; s/launch\.sh/full_resolution/')"
        fi
    fi
}

is_running() {
    process_name="$1"
    pgrep "$process_name" > /dev/null
}

get_info_value() {
    echo "$1" | grep "$2\b" | awk '{split($0,a,"="); print a[2]}' | awk -F'"' '{print $2}' | tr -d '\n'
}

check_switcher() {
    # Sobra de uma instalacao Onion: o GameSwitcher nao existe mais
    rm -f $sysdir/.runGameSwitcher 2> /dev/null

    if [ -f /tmp/quick_switch ]; then
        # Quick switch
        rm -f /tmp/quick_switch
    else
        # Return to MainUI
        rm $sysdir/cmd_to_run.sh 2> /dev/null
        sync
    fi

    check_off_order "End"
}

check_off_order() {
    if [ -f /tmp/.offOrder ]; then
        touch /tmp/shutting_down

        #EmuDeck - CheckOff scripts
        check_off_scripts=$(find "$sysdir/checkoff" -type f -name "*.sh")

        for check_off_script in $check_off_scripts; do
            sh "$check_off_script"
        done

        registro runtime sistema_desligado "tela=$1" "ms=$(registro_ms)"
        sync
        parar_boot_animado
        bootScreen "$1" &
        sleep 1 # Allow the bootScreen to be displayed
        shutdown
    fi
}

recentlist=/mnt/SDCARD/Roms/recentlist.json
recentlist_hidden=/mnt/SDCARD/Roms/recentlist-hidden.json
recentlist_temp=/tmp/recentlist-temp.json

check_hide_recents() {
    # Hide recents on
    if [ ! -f $sysdir/config/.showRecents ]; then
        # Hide recents by removing the json file
        if [ -f $recentlist ]; then
            cat $recentlist $recentlist_hidden > $recentlist_temp
            mv -f $recentlist_temp $recentlist_hidden
            rm -f $recentlist
        fi
    else
        # Restore recentlist
        if [ -f $recentlist_hidden ]; then
            cat $recentlist $recentlist_hidden > $recentlist_temp
            mv -f $recentlist_temp $recentlist
            rm -f $recentlist_hidden
        fi
    fi
    sync
}

mainui_target=$miyoodir/app/MainUI

mount_main_ui() {
    mainui_mode=$([ -f $sysdir/config/.showExpert ] && echo "expert" || echo "clean")
    mainui_srcname="MainUI-$DEVICE_ID-$mainui_mode"
    mainui_mount=$(basename "$(cat /proc/self/mountinfo | grep $mainui_target | cut -d' ' -f4)")

    if [ "$mainui_mount" != "$mainui_srcname" ]; then
        if mount | grep -q "$mainui_target"; then
            umount $mainui_target 2> /dev/null
        fi

        if [ ! -f $mainui_target ]; then
            touch $mainui_target
        fi

        mount -o bind "$sysdir/bin/$mainui_srcname" $mainui_target
    fi
}

#
#   attempts to retrieve the physical screen resolution from mi_fb module
#   resolution is stored in /tmp/screen_resolution
#   times out after 5 seconds, defaults to 640x480
#
get_screen_resolution() {
    max_attempts=10
    attempt=0

    log "get_screen_resolution: start"
    while [ "$attempt" -lt "$max_attempts" ]; do
        screen_resolution=$(grep 'Current TimingWidth=' /proc/mi_modules/fb/mi_fb0 | sed 's/Current TimingWidth=\([0-9]*\),TimingWidth=\([0-9]*\),.*/\1x\2/')
        if [ -n "$screen_resolution" ]; then
            log "get_screen_resolution: success, resolution: $screen_resolution"
            break
        fi
        log "get_screen_resolution: attempt $attempt failed"
        attempt=$((attempt + 1))
        sleep 0.5
    done

    if [ -z "$screen_resolution" ]; then
        log "get_screen_resolution: failed to get screen resolution, fall back to 640x480"
        touch /tmp/get_screen_resolution_failed
    fi

    if [ "$screen_resolution" = "752x560" ] && [ "$(/etc/fw_printenv miyoo_version | cut -d'=' -f2)" -ge "202310271401" ]; then
        touch /tmp/new_res_available
    else
        # can't use 752x560 without appropriate firmware or screen
        screen_resolution="640x480"
    fi

    echo -n "$screen_resolution" > /tmp/screen_resolution
}

mute_theme_bgm() {
    system_theme="$(/customer/app/jsonval theme)"
    bgm_file="${system_theme}sound/bgm.mp3"
    muted_bgm_file="${system_theme}sound/bgm_muted.mp3"

    if [ -f "$sysdir/config/.bgmMute" ]; then
        if [[ -f "$bgm_file" ]]; then
            mv -f "$bgm_file" "$muted_bgm_file"
        fi
    else
        if [[ -f "$muted_bgm_file" ]]; then
            mv -f "$muted_bgm_file" "$bgm_file"
        fi
    fi
}

create_swap() {
    swapfile="/mnt/SDCARD/cachefile"
    if [ ! -e "$swapfile" ]; then
        log "Creating swap file"
        dd if=/dev/zero of="$swapfile" bs=1M count=128
        mkswap "$swapfile"
    fi
    log "Enabling swap"
    swapon "$swapfile"
}

init_system() {
    log "\n:: Init system"

    create_swap
    load_settings

    # init_lcd
    cat /proc/ls
    sleep 0.25

    # setup loopback interface for RetroArch CMDs
    ip addr add 127.0.0.1/8 dev lo
    ifconfig lo up

    if [ $DEVICE_ID -eq $MODEL_MMP ] && [ -f $sysdir/config/.lcdvolt ]; then
        $sysdir/script/lcdvolt.sh 2> /dev/null
    fi

    start_audioserver

    brightness=$(/customer/app/jsonval brightness)
    brightness_raw=$(awk "BEGIN { print int(3 * exp(0.350656 * $brightness) + 0.5) }")
    log "brightness: $brightness -> $brightness_raw"

    # init backlight
    echo 0 > /sys/class/pwm/pwmchip0/export
    pwmfile="$sysdir/config/.pwmfrequency"
    if [ -s $pwmfile ]; then
        # 0 - 9 = 100 - 1000 Hz
        frequency=$((($(cat "$pwmfile") + 1) * 100))
    else
        frequency=800
    fi
    echo $frequency > /sys/class/pwm/pwmchip0/pwm0/period
    echo $brightness_raw > /sys/class/pwm/pwmchip0/pwm0/duty_cycle
    echo 1 > /sys/class/pwm/pwmchip0/pwm0/enable

    get_screen_resolution
}

device_uuid=$(read_uuid)
device_settings="/mnt/SDCARD/.tmp_update/config/system/$device_uuid.json"

load_settings() {
    if [ -f "$device_settings" ]; then
        cp -f "$device_settings" /mnt/SDCARD/system.json
    fi

    # make sure MainUI settings exist
    if [ ! -f /mnt/SDCARD/system.json ]; then
        if [ -f /appconfigs/system.json ]; then
            cp -f /appconfigs/system.json /mnt/SDCARD/system.json
        else
            cp -f $sysdir/res/miyoo${DEVICE_ID}_system.json /mnt/SDCARD/system.json
        fi
    fi

    # link /appconfigs/system.json to SD card
    if [ -L /appconfigs/system.json ] && [ "$(readlink /appconfigs/system.json)" == "/mnt/SDCARD/system.json" ]; then
        rm /appconfigs/system.json
    fi
    ln -s /mnt/SDCARD/system.json /appconfigs/system.json

    if [ $DEVICE_ID -eq $MODEL_MM ]; then
        # init charger detection
        if [ ! -f /sys/devices/gpiochip0/gpio/gpio59/direction ]; then
            echo 59 > /sys/class/gpio/export
            echo in > /sys/devices/gpiochip0/gpio/gpio59/direction
        fi

        if [ $(/customer/app/jsonval vol) -ne 20 ] || [ $(/customer/app/jsonval mute) -ne 0 ]; then
            # Force volume and mute settings
            cat /mnt/SDCARD/system.json |
                sed 's/^\s*"vol":\s*[0-9][0-9]*/\t"vol":\t20/g' |
                sed 's/^\s*"mute":\s*[0-9][0-9]*/\t"mute":\t0/g' \
                    > temp
            mv -f temp /mnt/SDCARD/system.json
        fi
    fi

    default_volume="${sysdir}/config/.defaultVolume-${device_uuid}"
    if [ -f "$default_volume" ]; then
        volume=$(printf '%d' "$(cat "$default_volume")")
        if [ $? -eq 0 ]; then
            cat /mnt/SDCARD/system.json |
                sed 's/^\s*"vol":\s*[0-9][0-9]*/\t"vol":\t'$volume'/g' > temp
            mv -f temp /mnt/SDCARD/system.json
        fi
    fi
}

save_settings() {
    if [ -f /mnt/SDCARD/system.json ]; then
        cp -f /mnt/SDCARD/system.json "$device_settings"
    fi
}

update_time() {
    # Detect RTC, if available, do not restore time
    rtc_treshold=15 # usually around 3-5 at this point
    current_time=$(date +%s)

    if [ "$current_time" -gt "$rtc_treshold" ]; then
        log "RTC available, not restoring time. Current time: $current_time"
        touch /tmp/rtc_available
        return
    else
        log "RTC not available, restoring time. Current time: $current_time"
    fi

    timepath=/mnt/SDCARD/Saves/CurrentProfile/saves/currentTime.txt
    currentTime=0
    # Load current time
    if [ -f $timepath ]; then
        log "Restoring time"
        currentTime=$(cat $timepath)
    fi
    date +%s -s @$currentTime

    # Ensure that all play activities are closed
    playActivity stop_all

    #Add 4 hours to the current time
    hours=4
    if [ -f $sysdir/config/startup/addHours ]; then
        hours=$(cat $sysdir/config/startup/addHours)
    fi
    addTime=$(($hours * 3600))
    if [ ! -f $sysdir/config/.ntpState ]; then
        currentTime=$(($currentTime + $addTime))
    fi
    date +%s -s @$currentTime
}

set_startup_tab() {
    startup_tab=0
    if [ -f $sysdir/config/startup/tab ]; then
        startup_tab=$(cat $sysdir/config/startup/tab)
    fi

    cd $sysdir
    setState "$startup_tab"
}

start_audioserver() {
    defvol=$(echo $(/customer/app/jsonval vol) | awk '{ printf "%.0f\n", 48 * (log(1 + $1) / log(10)) - 60 }')
    runifnecessary "audioserver" $miyoodir/app/audioserver $defvol
}

runifnecessary() {
    cnt=0
    #a=`ps | grep $1 | grep -v grep`
    a=$(pgrep $1)
    while [ "$a" == "" ] && [ $cnt -lt 8 ]; do
        log "try to run: $2"
        $2 $3 &
        sleep 0.5
        cnt=$(expr $cnt + 1)
        a=$(pgrep $1)
    done
}

start_networking() {
    rm $sysdir/config/.hotspotState # dont start hotspot at boot

    touch /tmp/network_changed
    sync

    check_networking
}

check_networking() {
    if [ ! -f /tmp/network_changed ]; then
        return
    fi

    if pgrep -f update_networking.sh; then
        log "update_networking already running"
    else
        rm /tmp/network_changed
        $sysdir/script/network/update_networking.sh check
    fi
}

check_installer() {
    # Check if installer is present
    if [ -d $miyoodir/app/.tmp_update ] && fgrep -q "#!/bin/sh" "$miyoodir/app/MainUI"; then
        echo "Installer detected!"
        cd $miyoodir/app
        ./MainUI
        reboot
        sleep 10
        exit
    fi
}

if [ -f $sysdir/config/.logging ]; then
    main
else
    main 2>&1 > /dev/null
fi
