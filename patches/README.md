# Parches sobre los submódulos

`lib/ModernGekko` y `lib/DolRecomp` son de terceros. Los cambios que necesita Gatcha Force
van aquí como parches.

| Carpeta | Se aplica sobre | Cuándo |
|---|---|---|
| `ModernGekko/` | `lib/ModernGekko` (el submódulo, con `git apply`) | `make moderngekko`: si ya están aplicados, no hace nada; si no encajan, falla |
| `DolRecomp/` | Una copia de `lib/ModernGekko/vendor/dolphin/DolRecomp` en `build/dolrecomp-src` (con `patch -p1`) | `make dolrecomp-patched`, que también compila ese `dolrecomp`. Es el que lleva la release (`make dist`) |
| `DolRecomp/GXRuntime/` | La copia de `vendor/dolphin/GXRuntime` que `make dist` deja en `dist/gatcha-force/module/GXRuntime` | `make dist` |

El `dolrecomp` y el `GXRuntime` que usa la release son los que trae ModernGekko en
`vendor/dolphin`. Los fuentes de DolRecomp son idénticos a los de `lib/DolRecomp`, pero se
parte de los de ModernGekko porque son los que compila (`docs/RUNTIME-NATIVO.md`, sección
16.1). Los parches de `DolRecomp/` no se aplican sobre `lib/` en ningún caso.

| Parche | Qué cambia | Por qué |
|---|---|---|
| `ModernGekko/0001-exit-hotkey.patch` | `src/runtime/dolphin_runtime.cpp`: un hilo lee el atajo `General/Exit` de `Hotkeys.ini` y para el juego cuando lleva 1 s pulsado, con la misma compuerta de foco que la entrada del juego. | Los `Platform` de NoGUI solo atienden el teclado: sin esto, con el mando no se puede salir (issue #5). Candidato a proponer upstream. |
| `DolRecomp/0001-c-direct-calls.patch` | `src/app/cli.{c,h}`, `src/app/pipeline.c`: opción `--c-direct-calls`, que pasa al emisor la tabla de chunks. Así un `bl` a otro chunk se emite como llamada directa (`emit_cross_chunk_call`, ya en DolRecomp desde `98f77b6`, pero sin conectar desde `f0a86be`). Sin la opción, el C generado no cambia. | Hito 0: cada llamada entre chunks volvía al despachador de ModernGekko. Demo +28 % sobre la opción de memoria (`docs/RUNTIME-NATIVO.md`, sección 16). Candidato a upstream. |
| `DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch` | `include/core/cpu.h`: con `DOLRECOMP_CPU_GEKKO` el C generado no comprueba MEM2 (`exram`). Con `DOLRECOMP_NO_MEM_WRITE_JOURNAL` los stores no llaman al diario de escrituras. | Hito 0: demo +19 % (sección 16). El diario solo lo usa el verificador lockstep de ModernGekko: `gatcha-force --prepare` lo compila dentro con `GATCHA_MEM_JOURNAL=1`. |

Para rehacer un parche de `ModernGekko/`: cambia el submódulo y luego
`git -C lib/ModernGekko diff -- <fichero> > patches/ModernGekko/<nombre>.patch`.

Para los de `DolRecomp/`: copia los fuentes originales y los modificados fuera de `lib/` y
genera el parche con `diff -u --label a/<ruta> --label b/<ruta> <original> <modificado>`,
con las rutas relativas a la raíz de DolRecomp (o de GXRuntime).
