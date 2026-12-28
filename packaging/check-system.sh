#!/usr/bin/env sh
# Comprueba que los programas de Gatcha Force pueden arrancar en este sistema:
# versión de glibc y bibliotecas que falten. No cambia nada.
# Uso: ./check-system.sh   (desde la carpeta descomprimida)
cd "$(dirname "$0")" || exit 1
echo "== Sistema"
uname -srm
if [ -r /etc/os-release ]; then . /etc/os-release; echo "$PRETTY_NAME"; fi
echo "glibc: $(getconf GNU_LIBC_VERSION 2>/dev/null || ldd --version | head -1)"
echo "CPU: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2) ($(nproc) hilos)"
echo
fallo=0
for b in gatcha-force bin/gatcha-runtime bin/gatcha-dol bin/gatcha-texturas bin/dolrecomp toolchain/bin/clang-23 toolchain/bin/lld toolchain/bin/ninja; do
  if [ ! -x "$b" ]; then echo "FALTA $b"; fallo=1; continue; fi
  faltan=$(ldd "$b" 2>&1 | grep -E "not found|version .* not found" | sed 's/^\s*//')
  if [ -n "$faltan" ]; then
    echo "NO ARRANCA $b:"; echo "$faltan" | sed 's/^/    /'; fallo=1
  else
    echo "ok $b"
  fi
done
echo
if [ "$fallo" -eq 0 ]; then
  echo "Todo carga. Puedes seguir con --prepare."
else
  echo "Hay problemas: copia toda esta salida y mándala."
fi
exit "$fallo"
