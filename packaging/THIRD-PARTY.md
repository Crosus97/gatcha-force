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

## Runtime nativo (rama `runtime/m0`; todavía no va en esta release)

Diseño en `docs/RUNTIME-NATIVO.md` del repositorio. Se añadirán a la tabla de arriba, con su
texto de licencia en `licenses/`, cuando entren en una release.

Componentes que ya usa `runtime/` (paso 1 del M0). aurora es el submódulo `lib/aurora`; el resto
lo descarga aurora al configurar con CMake, en las versiones fijadas por su `CMakeLists.txt` y
`cmake/`. La licencia sale del texto que trae cada descarga, salvo Dawn y nod, cuyos paquetes
precompilados no lo incluyen: sus textos están descargados del repositorio original, en la
misma versión, y van en `licenses/` (`Dawn-LICENSE.txt`, `nod-LICENSE-MIT.txt`,
`nod-LICENSE-APACHE.txt`; procedencia en `packaging/licenses/FUENTES.md` del repositorio).

| Componente | Versión | Uso | Licencia | Código fuente |
|---|---|---|---|---|
| aurora | `f77492f74b0a81895511220bafa6bdc7e8bb9734` | Backend GX (WebGPU), ventana, entrada | MIT | https://github.com/encounter/aurora |
| Dawn (paquete precompilado de encounter) | `v20260807.225922` (google/dawn `d6b3caf6`) | WebGPU: Vulkan en la Deck, D3D12 en Windows | BSD-3-Clause | https://github.com/encounter/dawn (de https://dawn.googlesource.com/dawn) |
| SDL 3 (paquete precompilado de encounter) | 3.4.20 | Ventana, mandos, audio | zlib | https://github.com/libsdl-org/SDL, paquete de https://github.com/encounter/sdl3-build |
| nod (paquete precompilado) | `v2.0.0-alpha.12` (`ebd80cac`) | Lectura del disco (ISO, RVZ, GCZ…) | MIT OR Apache-2.0, a elección | https://github.com/encounter/nod |
| GXRuntime (copia en `runtime/third_party/GXRuntime`, con los parches 0001 y 0002) | ExpansionPak/RecompCore `10f7ac4f` | Núcleo de CPU compartido con el módulo traducido | GPL-3.0-or-later | `runtime/third_party/GXRuntime/README.md` |
| Dear ImGui | 1.91.9b-docking | Interfaz de depuración de aurora | MIT | https://github.com/ocornut/imgui |
| Abseil | 20240722.0 | Dependencia de aurora | Apache-2.0 | https://github.com/abseil/abseil-cpp |
| xxHash | 0.8.3 | Hashes de la caché de aurora | BSD-2-Clause | https://github.com/Cyan4973/xxHash |
| {fmt} | 12.1.0 | Formato de texto en aurora | MIT | https://github.com/fmtlib/fmt |
| zlib-ng | 2.3.3 | Compresión (libpng) | zlib | https://github.com/zlib-ng/zlib-ng |
| libpng | 1.6.58 | Volcado de texturas y capturas de aurora | PNG Reference Library License v2 (libpng-2.0) | https://github.com/pnggroup/libpng |
| FreeType | 2.14.3 | Fuentes de ImGui | FTL o GPL-2.0-or-later, a elección (se elige GPL) | https://gitlab.freedesktop.org/freetype/freetype |
| SQLite | 3.51.3 | Caché de pipelines de aurora | Dominio público | https://sqlite.org |
| Zstandard | 1.5.7 | Compresión de la caché de aurora | BSD-3-Clause OR GPL-2.0, a elección | https://github.com/facebook/zstd |
| Tracy (cliente) | 0.14.1 | Perfilado opcional de aurora | BSD-3-Clause | https://github.com/wolfpld/tracy |
| JSON for Modern C++ | 3.12.0 | Dependencia de aurora | MIT | https://github.com/nlohmann/json |
| Droid Sans (tipografía) | google/fonts `bfd28d00`, `apache/droidsans/DroidSans.ttf` (sha256 `90f0a053…ab4fa`) | `gatcha-fontgen` genera con ella `font_ansi.bin`, la fuente ANSI del sistema que el juego lee de la ROM del IPL (no está en la ISO); va junto al ejecutable | Apache-2.0 (`licenses/DroidSans-LICENSE.txt`, y `font_ansi-LICENSE.txt` junto a la fuente) | https://github.com/google/fonts |
| stb_truetype | nothings/stb `21866938`, `stb_truetype.h` (sha256 `428cfe93…67ec5f`) | Rasteriza Droid Sans en `gatcha-fontgen` (herramienta de compilación; no va en el ejecutable) | MIT o dominio público, a elección (texto al final del fichero) | https://github.com/nothings/stb |
| Dolphin (cálculos del mezclador AX, adaptados en `runtime/src/ax/mixer.cpp`) | la versión de `lib/ModernGekko/vendor/dolphin`: `AX.cpp`, `AXVoice.h`, `AXStructs.h`, `DSPAccelerator.cpp` | Audio: mezcla de las voces de AX | GPL-2.0-or-later (cabecera del fichero) | https://github.com/dolphin-emu/dolphin |

Previstos para pasos posteriores:

| Componente | Uso | Licencia | Código fuente |
|---|---|---|---|
| Melee Unlocked (reloj de AI, sustituciones de E/S, adaptados) | Audio y funciones del SDK | GPL-3.0-or-later; esos ficheros, GPL-2.0-or-later (cabecera de cada uno) | https://github.com/Hero88go/melee-unlocked |
