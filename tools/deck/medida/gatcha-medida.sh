#!/bin/bash
# Medida en modo juego, lanzada desde Steam: dos pasadas solas, con sonido y sin tocar nada. Acaba en unos 4 min.
#   v: el vídeo del opening entero (empieza hacia los 35 s). Escuchar si suena bien de principio a fin.
#   d: la demo de combate (empieza hacia los 70 s), la misma de siempre para comparar.
# Los datos quedan en v.* y d.* (.csv de --tiempos, .txt de muestra.sh, .log); los anteriores, en antes/.
cd "$HOME/gatcha-force-dev/runtime" || exit 1
unset LD_PRELOAD  # la superposición de Steam no entra en la medida
mkdir -p antes && mv -f v.csv v.txt v.log d.csv d.txt d.log antes/ 2>/dev/null
una() { n=$1; s=$2; g=$3
  { date; echo "sesion ${XDG_CURRENT_DESKTOP:-?} gamescope=${GAMESCOPE_WAYLAND_DISPLAY:-no}"
    cat /sys/devices/system/cpu/cpu0/cpufreq/{scaling_governor,energy_performance_preference}; } > $n.log
  ./muestra.sh $PWD/$n.txt $s &
  timeout -s INT $s ./gatcha-runtime --iso "Gotcha Force (USA).iso" --sin-tarjeta --console devkit --semilla 0x1234 \
    --guion "$g" --tiempos $n.csv >> $n.log 2>&1
  wait; }
rm -f juego.fin
una v 150 "600:UP,660:A,1450:START,1750:A,2000:UP,2060:A"
una d 110 "600:UP,660:A"
echo fin > juego.fin
