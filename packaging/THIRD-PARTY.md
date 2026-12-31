# Gatcha Force: componentes y licencias

Esta release **no contiene ningún dato de Gotcha Force**: ni el DOL, ni los AFS, ni audio, texturas o
código generado a partir del juego. `gatcha-force --prepare` traduce y compila el programa del juego en
tu máquina a partir de tu propio disco, y el resto se lee de tu disco al jugar.

No incluye BIOS ni IPL de GameCube. La fuente del sistema (`bin/font_ansi.bin`) está generada a partir de
Droid Sans, una tipografía libre.

Los textos completos de las licencias están en `licenses/`. El conjunto se distribuye con la
GPL-3.0-or-later; el código fuente es el del tag de esta versión en
https://github.com/Crosus97/gatcha-force, con sus submódulos.

| Componente | Dónde va | Licencia | Texto en `licenses/` | Código fuente |
|---|---|---|---|---|
| Gatcha Force | `gatcha-force`, `bin/gatcha-runtime`, `bin/gatcha-dol`, `bin/gatcha-texturas`, `module/`, `check-system.sh`, `recomplauncher.json` | GPL-3.0-or-later | `GPL-3.0.txt` | `runtime/` del repositorio |
| Mezclador de AX, adaptado de Dolphin | `bin/gatcha-runtime` (`runtime/src/ax/mixer.cpp`) | GPL-2.0-or-later | `GPL-3.0.txt` | https://github.com/dolphin-emu/dolphin |
| GXRuntime (ExpansionPak/RecompCore `10f7ac4f`), con parches propios | `module/GXRuntime`, `bin/gatcha-runtime` | GPL-3.0-or-later | `GPL-3.0.txt` | `runtime/third_party/GXRuntime` |
| DolRecomp, con los parches de `patches/DolRecomp/` | `bin/dolrecomp` | GPL-3.0 | `DolRecomp-LICENSE.txt` | https://github.com/ExpansionPak/DolRecomp, submódulo `lib/DolRecomp` |
| aurora `f77492f7` | `bin/gatcha-runtime`, `bin/gatcha-dol` | MIT | `aurora-LICENSE.txt` | https://github.com/encounter/aurora, submódulo `lib/aurora` |
| Dawn, paquete `v20260807.225922` de encounter (google/dawn `d6b3caf6`) | `bin/gatcha-runtime` | BSD-3-Clause | `Dawn-LICENSE.txt` | https://github.com/encounter/dawn |
| Dentro de Dawn: SPIRV-Tools, SPIRV-Headers, Vulkan-Headers, Vulkan-Utility-Libraries y Abseil | `bin/gatcha-runtime` | Apache-2.0, MIT y las que indica cada texto | `Dawn-dependencias.txt` | Repositorio y revisión, en el mismo fichero |
| nod `v2.0.0-alpha.12` (`ebd80cac`) | `bin/gatcha-runtime`, `bin/gatcha-dol` | MIT OR Apache-2.0 | `nod-LICENSE-MIT.txt`, `nod-LICENSE-APACHE.txt` | https://github.com/encounter/nod |
| Dentro de nod: bibliotecas de Rust y de C (zstd, bzip2, liblzma, zlib…) | `bin/gatcha-runtime`, `bin/gatcha-dol` | MIT, Apache-2.0, BSD, zlib y otras; lista en el texto | `nod-dependencias.txt` | https://crates.io, con la versión de la lista |
| SDL 3.4.20 | `bin/gatcha-runtime` | zlib | `SDL-LICENSE.txt` | https://github.com/libsdl-org/SDL |
| Dear ImGui 1.91.9b-docking | `bin/gatcha-runtime` | MIT | `imgui-LICENSE.txt` | https://github.com/ocornut/imgui |
| Abseil 20240722.0 | `bin/gatcha-runtime` | Apache-2.0 | `abseil-LICENSE.txt` | https://github.com/abseil/abseil-cpp |
| xxHash 0.8.3 | `bin/gatcha-runtime` | BSD-2-Clause | `xxHash-LICENSE.txt` | https://github.com/Cyan4973/xxHash |
| {fmt} 12.1.0 | `bin/gatcha-runtime` | MIT | `fmt-LICENSE.txt` | https://github.com/fmtlib/fmt |
| Tracy (cliente) 0.14.1 | `bin/gatcha-runtime` | BSD-3-Clause | `tracy-LICENSE.txt` | https://github.com/wolfpld/tracy |
| JSON for Modern C++ 3.12.0 | `bin/gatcha-runtime` | MIT | `nlohmann-json-LICENSE.txt` | https://github.com/nlohmann/json |
| ncnn 20261020 | `bin/gatcha-texturas` | BSD-3-Clause; partes con zlib y BSD-2-Clause | `ncnn-LICENSE.txt` | https://github.com/Tencent/ncnn |
| glslang, la copia que trae ncnn | `bin/gatcha-texturas` | BSD-3-Clause y las demás que indica el texto | `glslang-LICENSE.txt` | https://github.com/KhronosGroup/glslang |
| bc7enc (richgel999/bc7enc_rdo) | `bin/gatcha-texturas` | MIT o dominio público | `bc7enc-LICENSE.txt` | https://github.com/richgel999/bc7enc_rdo |
| Modelo Real-CUGAN, (c) 2022 bilibili; pesos en formato ncnn, (c) 2019 nihui | `bin/modelos/realcugan-se-x4.*` | MIT | `Real-CUGAN-LICENSE.txt`, `realcugan-ncnn-vulkan-LICENSE.txt` | https://github.com/bilibili/ailab/tree/main/Real-CUGAN, https://github.com/nihui/realcugan-ncnn-vulkan |
| Modelo 4x-PBRify_UpscalerSPANV4 (Kim2091), convertido a ncnn | `bin/modelos/pbrify-span-x4.*` | CC0-1.0 | `PBRify-LICENSE.txt` | https://github.com/Kim2091/PBRify_Remix, `Extras/Old_Models` |
| SQLite 3.51.3 | `bin/gatcha-runtime` | Dominio público | (no necesita) | https://sqlite.org |
| Droid Sans (google/fonts `bfd28d00`) | `bin/font_ansi.bin`, generada con ella, y `bin/DroidSans.ttf` (letra del menú) | Apache-2.0 | `DroidSans-LICENSE.txt` y `bin/font_ansi-LICENSE.txt` | https://github.com/google/fonts |
| Lilita One (google/fonts `0b034111`), de Juan Montoreano, sin modificar | `bin/LilitaOne-Regular.ttf` (letra de los avisos de la tarjeta) | SIL OFL 1.1 | `LilitaOne-OFL.txt` y `bin/LilitaOne-OFL.txt` | https://github.com/google/fonts/tree/main/ofl/lilitaone |
| LLVM 23.1.3 (clang, lld) | `toolchain/bin/clang*`, `toolchain/bin/lld`, `toolchain/bin/ld.lld`, `toolchain/lib/clang/23/include/` | Apache-2.0 WITH LLVM-exception | `LLVM-LICENSE.txt` | https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.3 |
| ninja 1.13.2 | `toolchain/bin/ninja` | Apache-2.0 | `ninja-COPYING.txt` | https://github.com/ninja-build/ninja/releases/tag/v1.13.2 |
| Cabeceras de glibc 2.31 (Debian `libc6-dev` 2.31-13+deb11u14) | `toolchain/sysroot/usr/include/` | LGPL-2.1-or-later y otras (ver el texto) | `glibc-COPYRIGHT.txt` | https://snapshot.debian.org/package/glibc/2.31-13%2Bdeb11u14/ |

Los binarios de LLVM y ninja son los oficiales de sus releases, sin modificar salvo quitarles los
símbolos. Las versiones y los hashes están en `tools/deps.json` del repositorio; la procedencia de los
textos de licencia que los paquetes no traen, en `packaging/licenses/FUENTES.md`.

Las bibliotecas del sistema que usa `gatcha-runtime` (libc, libstdc++, libpng, FreeType, Zstandard,
Vulkan, PipeWire, X11, Wayland, etc.) no van en la release: son las de tu sistema.

## Modelos de las texturas HD

`gatcha-texturas` amplía las texturas en la máquina del jugador, a partir de su disco. La release lleva los modelos, no texturas.

| Modelo | Ficheros en `bin/modelos/` | Para qué se usa | Licencia |
|---|---|---|---|
| Real-CUGAN `models-se/up4x-no-denoise` | `realcugan-se-x4.*` | Lo dibujado: caras, paneles, rótulos | MIT |
| 4x-PBRify_UpscalerSPANV4 | `pbrify-span-x4.*` | Cielos y superficies con grano, o todo si el jugador elige «Solo PBRify» | CC0-1.0 |

**Con qué se entrenó cada modelo**, según sus autores (consultado el 28-12-2026). No lo hemos podido comprobar:

- **Real-CUGAN:** su README dice «trained in a million scale anime dataset» y «million scale high quality patch training set». No
  publica las imágenes ni dice de dónde salen. La licencia MIT es del código y los pesos; de las imágenes no dice nada.
- **PBRify SPANV4:** las fuentes no coinciden.
  - El README del repositorio: «trained exclusively on high quality CC0 content from ambientCG».
  - La ficha de https://openmodeldb.info (`4x-PBRify_UpscalerSPANV4`): conjunto «ambientCG + UltraSharpV2», y en la descripción,
    texturas de sitios «like ambientCG and Polyhaven».

Con «Solo PBRify», Real-CUGAN no se usa.

## Solo para compilar (no van en la release)

| Componente | Uso | Licencia |
|---|---|---|
| stb_truetype (nothings/stb `21866938`) | Rasteriza Droid Sans en `gatcha-fontgen` | MIT o dominio público |
| Suma de firmas de Dolphin (`SignatureDB.cpp`), adaptada a Python en `tools/sdkmap/sigdb.py` | Localizar funciones del SDK en el DOL, al desarrollar | GPL-2.0-or-later, compatible con la GPL-3.0-or-later del proyecto |
| ModernGekko y Dolphin (`lib/ModernGekko`) | Referencia para las pruebas; iban en las releases 0.0.x | GPL-3.0 y GPL-2.0-or-later |
