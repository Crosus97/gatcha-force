#!/bin/bash
# Coste de ampliar las texturas de textos (--escalado-textos), en modo juego y lanzada desde Steam: la demo de
# combate cuatro veces, sin / con / con / sin, para que el calentamiento no favorezca a ninguna. Unos 8 min.
# Los datos quedan en t1, tA, tB y t2 (.csv, .txt, .log). t1 y t2: sin ampliar; tA y tB: automático (x2 aquí).
cd "$HOME/gatcha-force-dev/runtime" || exit 1
unset LD_PRELOAD  # la superposición de Steam no entra en la medida
una() { n=$1; e=$2
  { date; echo "sesion ${XDG_CURRENT_DESKTOP:-?} gamescope=${GAMESCOPE_WAYLAND_DISPLAY:-no} escalado=$e"
    cat /sys/devices/system/cpu/cpu0/cpufreq/{scaling_governor,energy_performance_preference}; } > $n.log
  ./muestra.sh $PWD/$n.txt 110 &
  timeout -s INT 110 ./gatcha-runtime --iso "Gotcha Force (USA).iso" --sin-tarjeta --console devkit --semilla 0x1234 \
    --guion "600:UP,660:A" --escalado-textos $e --tiempos $n.csv >> $n.log 2>&1
  wait; }
rm -f juego.fin
una t1 1
una tA auto
una tB auto
una t2 1
echo fin > juego.fin
