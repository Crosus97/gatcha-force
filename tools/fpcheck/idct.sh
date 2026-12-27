#!/bin/sh
# Compara la traducción de 8027C0DC con dos copias de GXRuntime. Uso, desde la raíz del repo y con el módulo ya
# generado: tools/fpcheck/idct.sh <include de referencia> [cc]
set -eu
REF=$1; CC=${2:-cc}; G=build/linux-runtime/gg4e08; O=build/fp; X=runtime/third_party/GXRuntime
C=$(ls $G/dolrecomp-output/generated/chunks/chunk_*_802795E0.c)
F="-O3 -DNDEBUG -ffp-contract=off -fno-fast-math -DDOLRECOMP_NO_MEM_WRITE_JOURNAL -DDOLRECOMP_CPU_HEADER=\"core/cpu.h\" -I$G/dolrecomp-output/generated -Iruntime/module"
$CC $F -I"$REF" -Dfunc_802795E0=ref_chunk -c "$C" -o $O/ref.o &
$CC $F -I$X/include -Dfunc_802795E0=new_chunk -c "$C" -o $O/new.o &
wait
$CC -O2 -w -ffp-contract=off -DDOLRECOMP_CPU_GEKKO -DDOLRECOMP_NO_MEM_WRITE_JOURNAL -I$X/include -I$X/src tools/fpcheck/idct.c $X/src/core/cpu*.c $O/ref.o $O/new.o \
  $G/module-build/libgg4e08_module.a -lm -o $O/idct -Wl,--unresolved-symbols=ignore-all -Wl,--allow-multiple-definition
size $O/ref.o $O/new.o
$O/idct $O/ram.bin
