#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Ciclo de desarrollo con la Steam Deck por SSH (make deck-sync / deck-run / deck-bench).
#
#   deck.sh sync               copia la release (sin toolchain), el módulo y el juego
#                              preparados en el PC a ~/gatcha-force-dev en la Deck
#   deck.sh run [args...]      arranca el juego en la sesión gráfica de la Deck y trae el log
#   deck.sh bench [args...]    ejecuta tools/bench/bench.py en la Deck y trae el resultado
#   deck.sh savestate <nombre> guarda el estado del juego que está abierto con `run` en
#                              ~/$DECK_DIR/states/<nombre>.sav (para el benchmark de combate)
#
# Variables: DECK (usuario@host), DECK_DIR (por defecto gatcha-force-dev, relativo al
# home de la Deck), DATA (el {data} preparado en el PC), VARIANT (nombre del {data} en la
# Deck, para tener varias builds del módulo a la vez; por defecto "base").
#
# No toca la instalación de RecompLauncher: todo va a ~/$DECK_DIR.
set -eu

DECK=${DECK:?falta DECK=usuario@host (ponlo en local.mk)}
DECK_DIR=${DECK_DIR:-gatcha-force-dev}
VARIANT=${VARIANT:-base}
DATA=${DATA:-build/deck/data-$VARIANT}
APP=${APP:-dist/gatcha-force}
OUT=${OUT:-build/deck}
SSH="ssh -o BatchMode=yes -o ConnectTimeout=10"

# Entorno de la sesión gráfica de la Deck. Se lee de un proceso de la sesión
# (plasmashell en modo escritorio, gamescope o steam en modo juego) porque
# XAUTHORITY cambia en cada inicio de sesión.
REMOTE_ENV='
for p in plasmashell kwin_x11 kwin_wayland gamescope steam; do
  pid=$(pgrep -u "$(id -u)" -x "$p" | head -n1) && [ -n "$pid" ] && break
done
[ -n "${pid:-}" ] || { echo "deck: no hay sesión gráfica abierta" >&2; exit 1; }
eval "$(tr "\0" "\n" < /proc/$pid/environ | grep -E "^(DISPLAY|WAYLAND_DISPLAY|XAUTHORITY|XDG_RUNTIME_DIR|DBUS_SESSION_BUS_ADDRESS|XDG_SESSION_TYPE)=" | sed "s/^/export /; s/=\(.*\)$/=\"\1\"/")"
'

cmd=${1:-}
[ $# -gt 0 ] && shift

case "$cmd" in
sync)
  [ -x "$APP/gatcha-force" ] || { echo "falta $APP: make dist" >&2; exit 1; }
  [ -f "$DATA/build/prepared.txt" ] || { echo "falta $DATA preparado: make deck-module" >&2; exit 1; }
  $SSH "$DECK" "mkdir -p '$DECK_DIR/app' '$DECK_DIR/data-$VARIANT' '$DECK_DIR/bench' '$DECK_DIR/logs'"
  # La toolchain (377 MB) no hace falta: el módulo ya viene compilado.
  rsync -a --delete --info=stats1 --exclude=/toolchain/ "$APP/" "$DECK:$DECK_DIR/app/"
  # game/ y build/ del {data}; user/ y cache/ de la Deck se conservan (caché de shaders).
  rsync -a --delete --info=stats1 "$DATA/game" "$DATA/build" "$DECK:$DECK_DIR/data-$VARIANT/"
  rsync -a --delete --info=stats1 --exclude=__pycache__ tools/bench/ "$DECK:$DECK_DIR/bench/"
  $SSH "$DECK" "sha256sum '$DECK_DIR/data-$VARIANT/build/gGG4E08_recomp.so' | cut -c1-16"
  ;;
run)
  # Argumentos que se pasan a gatcha-force (y de ahí a moderngekko-run).
  # SECONDS_LIMIT=n lo corta con SIGINT a los n segundos.
  ts=$(date +%Y%m%d-%H%M%S)
  log="$DECK_DIR/logs/run-$VARIANT-$ts.log"
  args=""
  for a in "$@"; do args="$args '$(printf %s "$a" | sed "s/'/'\\\\''/g")'"; done
  limit=""
  [ -n "${SECONDS_LIMIT:-}" ] && limit="timeout -s INT ${SECONDS_LIMIT}"
  set +e
  $SSH "$DECK" "$REMOTE_ENV
    rm -rf '$DECK_DIR/automation-run'
    cd ~ && $limit '$DECK_DIR/app/gatcha-force' --data '$DECK_DIR/data-$VARIANT' \
      --automation-dir '$DECK_DIR/automation-run' $args > '$log' 2>&1
    code=\$?; echo \"exit=\$code\" >> '$log'; exit \$code"
  code=$?
  set -e
  mkdir -p "$OUT/logs"
  rsync -a "$DECK:$log" "$DECK:$DECK_DIR/data-$VARIANT/logs/gatcha-force.log" "$OUT/logs/" 2>/dev/null || true
  echo "log: $OUT/logs/$(basename "$log") (exit $code)"
  tail -n 5 "$OUT/logs/$(basename "$log")" 2>/dev/null || true
  # 124: lo ha cortado SECONDS_LIMIT, que es lo que se pidió.
  [ -n "${SECONDS_LIMIT:-}" ] && [ $code -eq 124 ] && code=0
  exit $code
  ;;
bench)
  args=""
  for a in "$@"; do args="$args '$(printf %s "$a" | sed "s/'/'\\\\''/g")'"; done
  set +e
  $SSH "$DECK" "$REMOTE_ENV
    cd ~ && python3 -I '$DECK_DIR/bench/bench.py' --app '$DECK_DIR/app' --data '$DECK_DIR/data-$VARIANT' \
      --variant '$VARIANT' --out '$DECK_DIR/bench-results' $args"
  code=$?
  set -e
  mkdir -p "$OUT/bench-results"
  rsync -a "$DECK:$DECK_DIR/bench-results/" "$OUT/bench-results/"
  exit $code
  ;;
savestate)
  # El juego tiene que estar abierto con `deck.sh run` (que activa la automatización; el
  # mando físico sigue mandando: el override se suelta en cuanto cambia un control).
  name=${1:?falta el nombre del estado}
  $SSH "$DECK" sh -s -- "$DECK_DIR" "$name" <<'EOS'
set -e
a="$HOME/$1/automation-run"; out="$HOME/$1/states/$2.sav"
[ -d "$a/commands" ] || { echo "no hay juego abierto con deck-run" >&2; exit 1; }
mkdir -p "$(dirname "$out")"
f="save-$(date +%s).txt"
printf 'command=save_state\npath=%s\n' "$out" > "$a/commands/$f"
i=0
while [ $i -lt 100 ]; do
  [ -e "$a/processed/$f" ] && break
  [ -e "$a/failed/$f" ] && { grep last_error "$a/status.txt" >&2; exit 1; }
  sleep 0.1; i=$((i + 1))
done
[ -e "$a/processed/$f" ] || { echo "el juego no ha procesado la orden" >&2; exit 1; }
sleep 1
ls -la "$out"
EOS
  ;;
*)
  echo "uso: deck.sh sync | run [args] | bench [args] | savestate <nombre>" >&2
  exit 2
  ;;
esac
