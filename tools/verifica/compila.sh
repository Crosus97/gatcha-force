#!/bin/bash
# Compila lo que hace falta para comparar dos módulos (verifica.cpp):
#   tools/verifica/compila.sh modulo <generated> <dol_info> <GXRuntime> <salida.so>   módulo con diario
#   tools/verifica/compila.sh doble <salida.so>                                       el módulo doble
# <generated> es la carpeta generated/ de DolRecomp y <dol_info> la de gatcha-dol: salen de la ISO del jugador y no
# van nunca al repo. Usa el toolchain de la release (make release).
set -e
cd "$(dirname "$0")/../.."
REL="$PWD/dist/nativo/gatcha-force"; HERE="$PWD/tools/verifica"
case "$1" in
doble)
  g++ -O2 -std=c++20 -fPIC -shared -DDOLRECOMP_CPU_GEKKO -DGATCHA_MODULE_SHARED -Iruntime/third_party/GXRuntime/include \
    -Iruntime/module "$HERE/verifica.cpp" -ldl -o "$2" ;;
modulo)
  gen="$(realpath "$2")"; dol="$(realpath "$3")"; gx="$(realpath "$4")"; out="$(realpath -m "$5")"
  obj="$out.obj"; mkdir -p "$obj"
  # El diario, con una llamada fija en vez de una comprobación por escritura: con ella clang necesita varios GB.
  mkdir -p "$obj/gx"; cp -r "$gx/." "$obj/gx/"; gx="$obj/gx"
  python3 "$HERE/diario.py" "$gx/include/core/cpu.h"
  {
    echo "cc = $REL/toolchain/bin/clang --sysroot=$REL/toolchain/sysroot"
    echo "opt = -O3"
    # Las opciones de prepare (runtime/launcher/main.cpp), pero con el diario de escrituras.
    echo "cflags = -std=gnu11 -fPIC -fvisibility=hidden -ffp-contract=off -fno-fast-math -DNDEBUG -DGATCHA_MODULE_SHARED '-DDOLRECOMP_CPU_HEADER=\"core/cpu.h\"' -I$gen -I$dol -I$gx/include -I$PWD/runtime/module"
    printf 'rule cc\n  command = $cc $opt $cflags -c $in -o $out\n'
    printf 'rule link\n  command = $cc -shared -fuse-ld=lld -nostdlib -o $out @$out.rsp\n  rspfile = $out.rsp\n  rspfile_content = $in\n'
    objs=""
    add() { echo "build $1.o: cc $2"; [ -z "$3" ] || echo "  opt = $3"; objs="$objs $1.o"; }
    for f in $(ls -S "$gen"/chunks/*.c); do add "$(basename "$f" .c)" "$f"; done
    for f in $(ls -S "$gen"/chunks_reserve/*.c 2>/dev/null); do add "r_$(basename "$f" .c)" "$f" -O0; done  # con -O1 y el diario, clang agota la memoria
    add glue "$PWD/runtime/module/module_glue.c"; add diario "$HERE/diario.c"
    for f in cpu cpu_exception cpu_interpreter cpu_interpreter_table cpu_interpreter_float cpu_interpreter_integer; do
      add "$f" "$gx/src/core/$f.c"
    done
    echo "build $out: link$objs"
  } > "$obj/build.ninja"
  "$REL/toolchain/bin/ninja" -C "$obj" -j"${JOBS:-$(nproc)}" ;;
*) sed -n 2,8p "$0"; exit 2 ;;
esac
