# Parches sobre los submódulos

`lib/ModernGekko` y `lib/DolRecomp` son de terceros. Los cambios que necesita Gatcha Force
van aquí como parches.

| Carpeta | Se aplica sobre | Cuándo |
|---|---|---|
| `ModernGekko/` | `lib/ModernGekko` (el submódulo, con `git apply`) | `make moderngekko`: si ya están aplicados, no hace nada; si no encajan, falla |
| `DolRecomp/` | Una copia de `lib/ModernGekko/vendor/dolphin/DolRecomp` en `build/dolrecomp-src` (con `patch -p1`) | `make dolrecomp-patched`, que también compila ese `dolrecomp`. Es el que lleva la release (`make dist`) |
| `DolRecomp/GXRuntime/` | La copia de `vendor/dolphin/GXRuntime` que `make dist` deja en `dist/gatcha-force/module/GXRuntime` | `make dist` |
| `pl_mpeg/` | Una copia de `third_party/pl_mpeg/pl_mpeg.h` en `build/sofdec` (con `patch`) | `make sofdec-tools` |

El `dolrecomp` y el `GXRuntime` que usa la release son los que trae ModernGekko en
`vendor/dolphin`. Los fuentes de DolRecomp son idénticos a los de `lib/DolRecomp`, pero se
parte de los de ModernGekko porque son los que compila (`docs/RUNTIME-NATIVO.md`, sección
16.1). Los parches de `DolRecomp/` no se aplican sobre `lib/` en ningún caso.

| Parche | Qué cambia | Por qué |
|---|---|---|
| `ModernGekko/0001-exit-hotkey.patch` | `src/runtime/dolphin_runtime.cpp`: un hilo lee el atajo `General/Exit` de `Hotkeys.ini` y para el juego cuando lleva 1 s pulsado, con la misma compuerta de foco que la entrada del juego. | Los `Platform` de NoGUI solo atienden el teclado: sin esto, con el mando no se puede salir (issue #5). Candidato a proponer upstream. |
| `DolRecomp/0001-c-direct-calls.patch` | `src/app/cli.{c,h}`, `src/app/pipeline.c`: opción `--c-direct-calls`, que pasa al emisor la tabla de chunks. Así un `bl` a otro chunk se emite como llamada directa (`emit_cross_chunk_call`, ya en DolRecomp desde `98f77b6`, pero sin conectar desde `f0a86be`). Sin la opción, el C generado no cambia. | Hito 0: cada llamada entre chunks volvía al despachador de ModernGekko. Demo +28 % sobre la opción de memoria (`docs/RUNTIME-NATIVO.md`, sección 16). Candidato a upstream. |
| `DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch` | `include/core/cpu.h`: con `DOLRECOMP_CPU_GEKKO` el C generado no comprueba MEM2 (`exram`). Con `DOLRECOMP_NO_MEM_WRITE_JOURNAL` los stores no llaman al diario de escrituras. | Hito 0: demo +19 % (sección 16). El diario solo lo usa el verificador lockstep de ModernGekko: `gatcha-force --prepare` lo compila dentro con `GATCHA_MEM_JOURNAL=1`. |
| `pl_mpeg/0001-intra-dc-precision.patch` | `pl_mpeg.h`: variable `plm_video_intra_dc_precision` (0 por defecto, sin cambios para MPEG-1 estándar) que fija la precisión del DC intra (predictor inicial `128 << p`, multiplicador `8 >> p`) y tablas de tamaño del DC hasta 11, como en MPEG-2. | El MPV de CRI codifica los vídeos con `IDCPREC = 3` (DC de 11 bits): sin esto, pl_mpeg los decodifica como basura (`docs/ANALISIS.md`, "Vídeos Sofdec"). |
| `pl_mpeg/0002-sequence-header-matrices.patch` | `pl_mpeg.h`: `plm_video_decode` ya no se salta las cabeceras de secuencia que vienen después de la primera; en cada una recarga las matrices de cuantificación (el tamaño y la cadencia se suponen iguales). | El opening cambia la matriz intra en su segunda secuencia (imágenes 1302-1544): sin esto, esas imágenes salen pixeladas (`docs/ANALISIS.md`, "Vídeos Sofdec"). Candidato a upstream. |

Para rehacer un parche de `ModernGekko/`: cambia el submódulo y luego
`git -C lib/ModernGekko diff -- <fichero> > patches/ModernGekko/<nombre>.patch`.

Para los de `DolRecomp/`: copia los fuentes originales y los modificados fuera de `lib/` y
genera el parche con `diff -u --label a/<ruta> --label b/<ruta> <original> <modificado>`,
con las rutas relativas a la raíz de DolRecomp (o de GXRuntime).
