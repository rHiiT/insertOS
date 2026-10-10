#!/bin/sh
echo $0 $*
progdir=`dirname "$0"`
homedir=`dirname "$1"`

cd $progdir
./cpufreq.sh

. /mnt/SDCARD/.tmp_update/script/motor.sh
motor_se_ativo fake08 "$1"

cd /mnt/SDCARD/RetroArch/
HOME=/mnt/SDCARD/RetroArch/ $progdir/../../RetroArch/retroarch -v --log-file retroarch.log -L $progdir/../../RetroArch/.retroarch/cores/fake08_libretro.so "$1"
