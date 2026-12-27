# GXRuntime (copia para el runtime nativo)

Núcleo de CPU que DolRecomp compila dentro del módulo traducido: `CPUState`, el intérprete de
respaldo y la coma flotante y paired single del Gekko. El runtime nativo comparte con el módulo
la definición de `CPUState` (`include/core/cpu.h`), así que tiene que ser la misma copia.

Licencia: GPL-3.0-or-later (`LICENSE`).

## Procedencia

- Copiado de `lib/ModernGekko/vendor/dolphin/GXRuntime/` (submódulo ModernGekko en `edd460a`).
- Ese directorio es el vendor de ExpansionPak/RecompCore en el commit
  `10f7ac4fe48f74485fbc161ebf4d67242e11e671`; el último commit que toca GXRuntime es `52c6b46a`.
- Solo los ficheros que usa el módulo: `include/core/{cpu.h,types.h}` y
  `src/core/{cpu.c,cpu_exception.c,cpu_interpreter*.c,cpu_interpreter_private.h}`.

## Parches aplicados (en este orden, con `patch -p1` desde este directorio)

| Parche | sha256 |
|---|---|
| `patches/DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch` | `9acc5193e6b0c44a8938bc045c2c11bd4dc8f9a9eb2e676e9ec13e95f3fee928` |
| `0002-paired-single-fast-path.patch` (commit `e3d91e1`, rama `perf/paired-single`) | `e1ca00fcd8b960e7d67393873dbe69c4588acfe8cad56abe1adbd4c4b44cfdae` |
| `patches/runtime-GXRuntime/0003-ps-sse2-fprf-perezoso.patch` (27-12-2026; los comentarios del código lo citan como `patches/DolRecomp/GXRuntime/0003`) | `4f8a6834f6b1abdcf1eb3e4e9339729bc2aa79e7c47c7adbd5b2ae8569510302` |

El 0003 solo se aplica a esta copia: necesita el 0002, que la release de ModernGekko no lleva.

Cuando ModernGekko se retire, esta copia pasa a ser la referencia. Cualquier cambio posterior se
apunta aquí como parche nuevo, igual que los dos de arriba.
