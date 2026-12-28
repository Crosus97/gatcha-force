#!/bin/sh
# muestra.sh FICHERO SEGUNDOS: cada segundo, frecuencia mayor de CPU (MHz), potencia (W), GPU % y MHz, temperatura y
# memoria en MB: gráfica reservada (VRAM), gráfica compartida (GTT) y del juego (RSS)
H=$(grep -l amdgpu /sys/class/hwmon/hwmon*/name | head -1 | xargs dirname)
i=0; while [ $i -lt $2 ]; do
F=$(cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq | sort -n | tail -1)
P=$(cat $H/power1_average 2>/dev/null || cat $H/power1_input 2>/dev/null)
M=$(cat /sys/class/drm/card*/device/mem_info_vram_used | head -1); T=$(cat /sys/class/drm/card*/device/mem_info_gtt_used | head -1)
R=0; for e in /proc/[0-9]*/exe; do case $(readlink $e) in */gatcha-runtime|*/gatcha-hd) R=$(sed -n "s/^VmRSS:[^0-9]*\([0-9]*\).*/\1/p" ${e%exe}status);; esac; done 2>/dev/null
echo "$i $((F/1000)) $((${P:-0}/1000000)) $(cat /sys/class/drm/card*/device/gpu_busy_percent | head -1) $(($(cat $H/freq1_input)/1000000)) $(($(cat $H/temp1_input)/1000)) $((M/1000000)) $((T/1000000)) $((${R:-0}/1000))"
sleep 1; i=$((i+1)); done > $1
