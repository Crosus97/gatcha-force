#!/bin/bash
# Texturas HD (docs/TEXTURAS-HD.md, fase 3), en modo juego y lanzada desde Steam: la demo de combate cuatro veces, sin
# texturas / x2 / x4 / sin texturas. Unos 8 min, se cierra sola; no hay que tocar nada.
# Los datos quedan en h1, h2, h4 y h0 (.csv, .txt, .log).
cd "$HOME/gatcha-force-dev/runtime" || exit 1
unset LD_PRELOAD  # la superposición de Steam no entra en la medida
una() { n=$1; shift
  { date; echo "sesion ${XDG_CURRENT_DESKTOP:-?} gamescope=${GAMESCOPE_WAYLAND_DISPLAY:-no} $*"
    cat /sys/devices/system/cpu/cpu0/cpufreq/{scaling_governor,energy_performance_preference}; } > $n.log
  ./muestra.sh $PWD/$n.txt 110 &
  timeout -s INT 110 hd/gatcha-hd --iso "Gotcha Force (USA).iso" --sin-tarjeta --console devkit --semilla 0x1234 \
    --guion "600:UP,660:A" --tiempos $n.csv "$@" >> $n.log 2>&1
  wait; }
rm -f juego.fin
una h1
una h2 --texturas-hd "$HOME/gatcha-force-dev/texturas-hd/x2"
una h4 --texturas-hd "$HOME/gatcha-force-dev/texturas-hd/x4"
una h0
echo fin > juego.fin
