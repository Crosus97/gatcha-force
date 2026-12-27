#!/bin/sh
# lanza.sh NOMBRE SEGUNDOS [args]: ejecuta el runtime en la sesión gráfica de la Deck
cd "$HOME/gatcha-force-dev/runtime" || exit 1
for p in plasmashell gamescope steam; do pid=$(pgrep -u "$(id -u)" -x $p | head -n1); [ -n "$pid" ] && break; done
eval "$(tr "\0" "\n" < /proc/$pid/environ | grep -E "^(DISPLAY|WAYLAND_DISPLAY|XAUTHORITY|XDG_RUNTIME_DIR|DBUS_SESSION_BUS_ADDRESS|XDG_SESSION_TYPE)=" | sed "s/^/export /; s/=\(.*\)$/=\"\1\"/")"
n=$1; s=$2; shift 2
echo "sesion $p $XDG_SESSION_TYPE" > $n.log
timeout -s INT $s ./${EXE:-gatcha-runtime} --iso "Gotcha Force (USA).iso" --sin-tarjeta --console devkit --guion "600:UP,660:A" --tiempos $n.csv "$@" >> $n.log 2>&1
echo "rc=$?" >> $n.log
