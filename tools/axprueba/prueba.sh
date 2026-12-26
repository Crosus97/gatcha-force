#!/bin/bash
# prueba.sh <nombre> <semilla> <lecturas del mando> [forzar]: graba en ModernGekko (sin ventana, de una
# en una y con tope de memoria) y compara con el mezclador del runtime. Ver README.md.
set -u
cd "$(dirname "$0")/../.." || exit 2
R=$PWD; B=$R/build/axprueba; M=$B/mods/gatcha_axprueba.mgm; D=$B/$1
pgrep -x moderngekko-run > /dev/null && { echo "ya hay un ModernGekko en marcha"; exit 2; }
mkdir -p "$M" "$D/user"
gcc -shared -fPIC -O2 -Wall -I lib/ModernGekko/include tools/axprueba/graba.c -o "$M/mod.so" || exit 2
g++ -std=c++20 -O2 -Wall -Wextra tools/axprueba/compara.cpp runtime/src/ax/mixer.cpp -o "$B/compara" || exit 2
export SEMILLA=$2 AXP_SALIDA="gzip -1 > '$D/grabacion.gz'"
[ -n "${4:-}" ] && export AXP_FORZAR=1
cd "$D" || exit 2
"$R/lib/ModernGekko/build/moderngekko-run" --game "$R/extracted/Gotcha-Force-USA" \
  --module "$R/$(cat "$R/build/modules/GG4E08/active-module.txt")" --user-dir "$D/user" --graphics Null \
  --audio "No Audio Output" --mods "$B/mods" > run.log 2>&1 &
p=$!; max=0; n=0
for i in $(seq 420); do
  kill -0 $p 2> /dev/null || { echo "ModernGekko ha terminado solo: ver $D/run.log"; break; }
  m=$(awk '/VmRSS/{print int($2/1024)}' /proc/$p/status); [ "${m:-0}" -gt $max ] && max=$m
  [ "${m:-0}" -gt 5000 ] && { echo "tope de memoria"; break; }
  n=$(grep ^AXP run.log | tail -1 | awk '{print $2}'); [ "${n:-0}" -ge "$3" ] && break
  sleep 1
done
kill $p 2> /dev/null; wait $p 2> /dev/null
echo "== $1: semilla $2${4:+, casos forzados}; ${n:-0} lecturas en ${i} s, memoria máxima ${max} MiB"
gzip -dc grabacion.gz | "$B/compara" salida.s16
