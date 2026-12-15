# Gatcha Force: componentes y licencias

Esta release **no contiene ningún dato de Gotcha Force**: ni el DOL, ni los AFS, ni audio,
texturas o código generado a partir del juego. `gatcha-force --prepare` lo construye en tu
máquina a partir de tu propio disco.

No incluye BIOS ni IPL de GameCube: el arranque se hace por HLE y las fuentes y la ROM de DSP
de `bin/Sys/GC` son sustitutos libres de Dolphin.

Los textos completos de las licencias están en `licenses/`.

| Componente | Ficheros | Licencia | Texto | Código fuente |
|---|---|---|---|---|
| Gatcha Force | `gatcha-force`, `check-system.sh`, `recomplauncher.json` | GPL-3.0-or-later | `licenses/GPL-3.0.txt` | https://github.com/Crosus97/gatcha-force (tag de esta versión) |
| ModernGekko | `bin/moderngekko-run`, `module/`; en `gatcha-force`, su generador de perfiles de mando (`tools/frontend_config.cpp`) | GPL-3.0 | `licenses/ModernGekko-LICENSE.txt` | https://github.com/ExpansionPak/ModernGekko, submódulo `lib/ModernGekko` del tag, con los parches de `patches/ModernGekko/` |
| SDL 3.4.4 y libusb (las de `Externals` de Dolphin), enlazadas en `gatcha-force` para detectar mandos y para `--input-test` | `gatcha-force` | SDL: zlib; libusb: LGPL-2.1-or-later | `licenses/SDL-LICENSE.txt`, `licenses/libusb-COPYING.txt` | `lib/ModernGekko/vendor/dolphin/Externals/SDL`, `.../Externals/libusb` |
| Dolphin (núcleo dentro de ModernGekko) | `bin/moderngekko-run`, `bin/Sys/`, `module/GXRuntime`, `module/abi` | GPL-2.0-or-later; algunas partes BSD-3-Clause, MIT o CC0-1.0 | `licenses/Dolphin-COPYING.txt`, `licenses/Dolphin-LICENSES/` | `lib/ModernGekko/vendor/dolphin` |
| Bibliotecas externas de Dolphin enlazadas en `moderngekko-run` (SDL, zlib-ng, fmt, imgui, glslang, etc.) | `bin/moderngekko-run` | Varias, listadas por Dolphin | `licenses/Dolphin-Externals-licenses.md` | `lib/ModernGekko/vendor/dolphin/Externals` |
| Fuentes de GameCube de Dolphin (basadas en Droid Sans) | `bin/Sys/GC/font_western.bin`, `bin/Sys/GC/font_japanese.bin` | Apache-2.0 | `bin/Sys/GC/font-licenses.txt` | `lib/ModernGekko/vendor/dolphin/Data/Sys/GC` |
| ROM de DSP libre de Dolphin (no es un volcado de Nintendo) | `bin/Sys/GC/dsp_rom.bin`, `bin/Sys/GC/dsp_coef.bin` | GPL-2.0-or-later (Dolphin) | `licenses/Dolphin-COPYING.txt` | `lib/ModernGekko/vendor/dolphin/Data/Sys/GC`, `Source/Core/Core/DSP/DSPCore.cpp` |
| DolRecomp | `bin/dolrecomp` | GPL-3.0 | `licenses/DolRecomp-LICENSE.txt` | https://github.com/ExpansionPak/DolRecomp, submódulo `lib/DolRecomp` del tag |
| LLVM 23.1.3 (clang, lld) | `toolchain/bin/clang*`, `toolchain/bin/lld`, `toolchain/bin/ld.lld`, `toolchain/lib/clang/23/include/` | Apache-2.0 WITH LLVM-exception | `licenses/LLVM-LICENSE.txt` | https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.3 |
| ninja 1.13.2 | `toolchain/bin/ninja` | Apache-2.0 | `licenses/ninja-COPYING.txt` | https://github.com/ninja-build/ninja/releases/tag/v1.13.2 |
| Cabeceras de glibc 2.31 (Debian `libc6-dev` 2.31-13+deb11u14) | `toolchain/sysroot/usr/include/` | LGPL-2.1-or-later y otras (ver copyright) | `licenses/glibc-COPYRIGHT.txt` | https://snapshot.debian.org/package/glibc/2.31-13%2Bdeb11u14/ |

Los binarios de LLVM y ninja son los oficiales de sus releases, sin modificar salvo
`strip --strip-all`. Las versiones y los hashes están en `tools/deps.json` del repositorio.

Las bibliotecas del sistema que usa `moderngekko-run` (libc, libstdc++, PulseAudio, X11,
Wayland, etc.) no van en la release: son las de tu sistema.

## Previstos para el runtime nativo (todavía no van en esta release)

Diseño en `docs/RUNTIME-NATIVO.md` del repositorio. Se añadirán a la tabla de arriba, con su
texto de licencia en `licenses/`, cuando entren en una release.

| Componente | Uso | Licencia | Código fuente |
|---|---|---|---|
| nod | Lectura del disco (ISO, RVZ, GCZ…) | MIT OR Apache-2.0, a elección (`LICENSE-MIT`, `LICENSE-APACHE` de su repositorio) | https://github.com/encounter/nod |
| aurora (incluye su CARD, derivado de kabufuda, en `lib/card`) | Backend GX (WebGPU), mandos, tarjeta, ventana | MIT | https://github.com/encounter/aurora |
| Dawn | WebGPU: Vulkan en la Deck, D3D12 en Windows | BSD-3-Clause | https://dawn.googlesource.com/dawn |
| SDL 3 | Ventana, mandos, audio | zlib | https://github.com/libsdl-org/SDL |
| Melee Unlocked (mezclador AX, reloj de AI, sustituciones de E/S, adaptados) | Audio y funciones del SDK | GPL-3.0-or-later; esos ficheros, GPL-2.0-or-later (cabecera de cada uno) | https://github.com/Hero88go/melee-unlocked |
