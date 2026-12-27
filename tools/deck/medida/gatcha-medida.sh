#!/bin/bash
# Prueba en modo juego, lanzada desde Steam: la misma demo tres veces, a velocidad normal y con sonido.
# La demo empieza hacia los 70 s de cada pasada.
cd "$HOME/gatcha-force-dev/runtime" || exit 1
unset LD_PRELOAD  # la superposición de Steam no entra en la medida
una() { n=$1; shift; rm -f $n.csv
  { echo "sesion ${XDG_CURRENT_DESKTOP:-?} gamescope=${GAMESCOPE_WAYLAND_DISPLAY:-no}"; cat /sys/devices/system/cpu/cpu0/cpufreq/{scaling_governor,energy_performance_preference}; } > $n.log
  ./muestra.sh $PWD/$n.txt 110 &
  timeout -s INT 110 ./gatcha-runtime --iso "Gotcha Force (USA).iso" --sin-tarjeta --console devkit --guion "600:UP,660:A" --semilla 0x1234 --tiempos $n.csv "$@" >> $n.log 2>&1
  wait; }
rm -f juego.fin
una g0 --espera-activa 0                     # durmiendo en las esperas
una gA --espera-activa auto                  # espera automática
una gE --espera-activa auto --gx-entero      # igual, sin la opción 1
echo fin > juego.fin
