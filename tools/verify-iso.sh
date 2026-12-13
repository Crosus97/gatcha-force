#!/usr/bin/env sh
# Comprueba que el ISO es el dump con el que se ha hecho el análisis.
# Uso: tools/verify-iso.sh "iso/Gotcha Force (USA).iso"
set -eu
EXPECTED="dfe963e5070b9bec02bbbefba3f038b04dac953e"
[ $# -eq 1 ] || { echo "uso: $0 <ruta al ISO>" >&2; exit 2; }
ID=$(dd if="$1" bs=1 count=6 2>/dev/null)
if [ "$ID" != "GG4E08" ]; then
  echo "ID de disco $ID; se esperaba GG4E08 (Gotcha Force USA)" >&2
  exit 1
fi
SUM=$(sha1sum "$1" 2>/dev/null | cut -d' ' -f1 || shasum "$1" | cut -d' ' -f1)
if [ "$SUM" = "$EXPECTED" ]; then
  echo "OK: GG4E08 rev 0, SHA-1 coincide"
else
  echo "AVISO: el ID es GG4E08 pero el SHA-1 ($SUM) no coincide con el de referencia" >&2
  exit 1
fi
