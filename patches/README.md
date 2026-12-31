# Parches sobre los submódulos

`lib/ModernGekko` y `lib/DolRecomp` son de terceros. Los cambios que necesita Gatcha Force
van aquí como parches.

| Carpeta | Se aplica sobre | Cuándo |
|---|---|---|
| `ModernGekko/` | `lib/ModernGekko` (el submódulo, con `git apply`) | `make moderngekko`: si ya están aplicados, no hace nada; si no encajan, falla |
| `DolRecomp/` | Una copia de `lib/ModernGekko/vendor/dolphin/DolRecomp` en `build/dolrecomp-src` (con `patch -p1`) | `make dolrecomp-patched`, que también compila ese `dolrecomp`. Es el que lleva la release (`make dist`) |
| `DolRecomp/` (runtime nativo) | Una copia de `lib/DolRecomp` (`git archive` de su commit) en `<build>/dolrecomp-src`, con `git apply` | Al configurar `runtime/` con `-DGATCHA_ISO=…` (`runtime/cmake/DolRecompPatched.cmake` y `PatchedCopy.cmake`). No usa nada de ModernGekko |
| `aurora/` | Una copia de `lib/aurora` en `<build>/aurora-src`, con `git apply` | Al configurar `runtime/` (`runtime/cmake/PatchedCopy.cmake`, que también hace la copia de DolRecomp) |
| `dawn/` | Las fuentes de Dawn que descarga `tools/win/dependencias.py`, con `git apply` | Solo en Windows, con `build.ps1 -Compiler llvm-mingw` |
| `DolRecomp/GXRuntime/` | La copia de `vendor/dolphin/GXRuntime` que `make dist` deja en `dist/gatcha-force/module/GXRuntime` | `make dist` |

El `dolrecomp` y el `GXRuntime` que usa la release son los que trae ModernGekko en
`vendor/dolphin`. Los fuentes de DolRecomp son idénticos a los de `lib/DolRecomp`, pero se
parte de los de ModernGekko porque son los que compila (`docs/RUNTIME-NATIVO.md`, sección
16.1). Los parches de `DolRecomp/` no se aplican sobre `lib/` en ningún caso.

| Parche | Qué cambia | Por qué |
|---|---|---|
| `ModernGekko/0001-exit-hotkey.patch` | `src/runtime/dolphin_runtime.cpp`: un hilo lee el atajo `General/Exit` de `Hotkeys.ini` y para el juego cuando lleva 1 s pulsado, con la misma compuerta de foco que la entrada del juego. | Los `Platform` de NoGUI solo atienden el teclado: sin esto, con el mando no se puede salir (issue #5). Candidato a proponer upstream. |
| `DolRecomp/0001-c-direct-calls.patch` | `src/app/cli.{c,h}`, `src/app/pipeline.c`: opción `--c-direct-calls`, que pasa al emisor la tabla de chunks. Así un `bl` a otro chunk se emite como llamada directa (`emit_cross_chunk_call`, ya en DolRecomp desde `98f77b6`, pero sin conectar desde `f0a86be`). Sin la opción, el C generado no cambia. | Hito 0: cada llamada entre chunks volvía al despachador de ModernGekko. Demo +28 % sobre la opción de memoria (`docs/RUNTIME-NATIVO.md`, sección 16). Candidato a upstream. |
| `DolRecomp/0002-entry-hooks.patch` | `src/app/cli.{c,h}`, `src/app/pipeline.c`, `src/backend/emitter.{c,h}`: opción `--entry-hooks <fichero>` (una dirección hexadecimal por línea). En la etiqueta de cada dirección de la lista, el backend C emite `if (ctx->host_call && ppc_host_call(ctx, 0x…u)) return;`. Sin la opción, el C generado no cambia (comprobado byte a byte con el DOL de GG4E08). | Runtime nativo (`docs/RUNTIME-NATIVO.md`, 3.3 y 17): una llamada dentro del mismo chunk es un `goto` y una a otro chunk, con `--c-direct-calls`, una llamada directa; ninguna pasa por el despachador, así que solo una comprobación en la etiqueta ve todas las llamadas a una función del SDK sustituida. Candidato a upstream. |
| `DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch` | `include/core/cpu.h`: con `DOLRECOMP_CPU_GEKKO` el C generado no comprueba MEM2 (`exram`). Con `DOLRECOMP_NO_MEM_WRITE_JOURNAL` los stores no llaman al diario de escrituras. | Hito 0: demo +19 % (sección 16). El diario solo lo usa el verificador lockstep de ModernGekko: `gatcha-force --prepare` lo compila dentro con `GATCHA_MEM_JOURNAL=1`. |
| `DolRecomp/0003-fprf-sync.patch` | `src/backend/emitter.c`: antes de `mffs`, `mtfsf`, `mtfsfi`, `mtfsb0/1` y `mcrfs` llama a `gxrt_fprf_sync(ctx)`, solo si la cabecera de CPU define `GXRT_LAZY_FPRF`. | Runtime nativo: FPRF se calcula solo cuando se lee (17.29). Con otra cabecera no cambia nada. |
| `DolRecomp/0004-reduced-entries.patch` | `src/analysis/entry_points.{c,h}` (nuevos), `src/app/cli.{c,h}`, `src/app/pipeline.c`, `src/backend/*`: opción `--c-reduced-entries`. Solo son entradas de cada función las direcciones a las que el DOL puede saltar (83.056 de 701.464); entre ellas el compilador puede tener los registros del juego en los del procesador. `pc` se guarda solo donde se lee. Cada bloque tiene además en `chunks_reserve/` una copia con todas las entradas, por si se salta a otra dirección: cuenta la entrada con `dolrecomp_reserve_entry()`. Sin la opción, el C generado es idéntico al de antes. | Bajadas en combate (17.33) |
| `aurora/0001-shaders-en-paralelo.patch` | `lib/gfx/pipeline_cache.cpp`, `lib/gfx/frame.*`, `lib/imgui.*` y `include/aurora/pipeline_wait.hpp`: hasta 4 hilos compilan los shaders; con `AuroraSetDrawsBlocking(true)` se esperan al codificar el dibujo y no al grabarlo; durante la espera se presenta otra vez el último fotograma con un aviso. | Paradas la primera vez que sale cada efecto, #12 (`docs/RUNTIME-NATIVO.md`, 17.31). |
| `aurora/0002-escalador-de-textos.patch` | `include/aurora/texture_upscale.hpp` y `lib/gfx/texture_upscale.*` (nuevos), `lib/gx/texture.cpp`: amplía de 2 a 4 veces, al cargarlas, las texturas C4 e IA4 sin mipmaps ni repetición, y las C8 de una lista. Con factor 1 no cambia nada. | Textos, menús y HUD nítidos, #3 (`docs/RUNTIME-NATIVO.md`, 17.34). |
| `aurora/0003-texturas-hd.patch` | `include/aurora/texture.hpp` y `lib/gfx/texture_replacement.cpp`: el límite de memoria de las texturas de reemplazo, que era fijo (4 GB), se puede cambiar, y se sabe cuántas hay cargadas, lo que ocupan y lo que tardan en aparecer. | Texturas HD (`docs/TEXTURAS-HD.md`, fase 3). |
| `aurora/0004-mingw-w64.patch` | `cmake/aurora_core.cmake`: `comsuppw.lib` se enlaza solo con MSVC. | mingw-w64 no la tiene ni la necesita: `_bstr_t` está entero en `comutil.h`. Candidato a proponer upstream |
| `dawn/0001-mingw-w64.patch` | Ocho ficheros de Dawn, Tint y Abseil: cabeceras y tipos de Windows que mingw-w64 declara de otra forma. | Compilar Dawn con llvm-mingw, sin el runtime de Visual C++ (`docs/WINDOWS.md`, apartado 11) |
| `dawn/0002-dxc-mingw-w64.patch` | DXC, en `third_party/directx-shader-compiler`: once ficheros y `MinGWAtl.h` (nuevo), con las clases de ATL que usa, sacadas de su `WinAdapter.h`. Sin trazas ETW ni PDB. | mingw-w64 no tiene ATL. DXC reduce a la mitad la espera por los shaders en D3D12 |
| `dawn/0003-dxc-sin-dxil-dll.patch` | Dawn compila DXC también con mingw-w64 y no exige `dxil.dll`. | `dxil.dll` no es libre, y DXC firma los shaders sin ella desde la 1.8.2502 |
| `runtime-GXRuntime/0003-ps-sse2-fprf-perezoso.patch` | `runtime/third_party/GXRuntime`: `ps_add/sub/mul`, `psq_l` y `psq_st` con SSE2 y siempre en línea, y FPRF aplazado. | El vídeo del opening en la Deck (17.29). Ya está aplicado en esa copia. |
| `runtime-GXRuntime/0004-ps-madd-sse2.patch` | `runtime/third_party/GXRuntime`: `ps_madd/msub/nmadd/nmsub`, `ps_madds0/1`, `ps_muls0/1` y `ps_sum0` con SSE2, sin llamar a `fma()`; los empates y los casos raros van a la función de siempre. | Bajadas en combate (17.33). `tools/fpcheck` las compara bit a bit con las originales. Ya está aplicado en esa copia. |
| `runtime-GXRuntime/0005-reduced-entries-mem.patch` | `runtime/third_party/GXRuntime`: accesos a memoria para `--c-reduced-entries`, con una sola comparación para la RAM; lo demás (la FIFO de GX, el hardware) va por la función de siempre, que recibe `pc`. `psq_st` avisa al diario de escrituras. | Bajadas en combate (17.33). Ya está aplicado en esa copia. |

Los de Dawn, DXC y aurora, fichero a fichero y con los pasos para actualizarlos: `patches/DETALLE.md`.

Para rehacer un parche de `ModernGekko/`: cambia el submódulo y luego
`git -C lib/ModernGekko diff -- <fichero> > patches/ModernGekko/<nombre>.patch`.

Para los de `DolRecomp/`: copia los fuentes originales y los modificados fuera de `lib/` y
genera el parche con `diff -u --label a/<ruta> --label b/<ruta> <original> <modificado>`,
con las rutas relativas a la raíz de DolRecomp (o de GXRuntime).
