# Gatcha Force for Windows: components and licenses

This release **contains no Gotcha Force data**: no DOL, no AFS files, no audio, no textures and no code generated from the
game. `gatcha-force.exe --prepare` translates and compiles the game's program on your PC from your own disc image, and
everything else is read from that image while you play. It has no GameCube BIOS or IPL either: the system font
(`bin/font_ansi.bin`) is generated from Droid Sans, a free typeface.

It contains no Microsoft binaries and does not need the Visual C++ runtime. Everything is built with llvm-mingw.

The full license texts are in `licenses/`. The whole is distributed under the GPL-3.0-or-later; the source code is the one
at this version's tag in https://github.com/Crosus97/gatcha-force, with its submodules, its `patches/`, and the sources that
`tools/win/dependencias.py` downloads, with their URL and SHA-256.

| Component | Where | License | Text in `licenses/` | Source code |
|---|---|---|---|---|
| Gatcha Force | `gatcha-force.exe`, `bin/gatcha-runtime.exe`, `bin/gatcha-dol.exe`, `bin/gatcha-texturas.exe`, `module/`, `recomplauncher.json` | GPL-3.0-or-later | `GPL-3.0.txt` | `runtime/` in the repository |
| AX mixer, adapted from Dolphin | `bin/gatcha-runtime.exe` | GPL-2.0-or-later | `GPL-3.0.txt` | https://github.com/dolphin-emu/dolphin |
| GXRuntime (ExpansionPak/RecompCore `10f7ac4f`), with our patches | `module/GXRuntime`, `bin/gatcha-runtime.exe` | GPL-3.0-or-later | `GPL-3.0.txt` | `runtime/third_party/GXRuntime` |
| DolRecomp, with `patches/DolRecomp/` | `bin/dolrecomp.exe` | GPL-3.0 | `DolRecomp-LICENSE.txt` | https://github.com/ExpansionPak/DolRecomp |
| aurora `f77492f7`, with `patches/aurora/` | `bin/gatcha-*.exe` | MIT | `aurora-LICENSE.txt` | https://github.com/encounter/aurora |
| Dawn (encounter/dawn `1155e0ed`), with `patches/dawn/` | `bin/libwebgpu_dawn.dll` | BSD-3-Clause | `Dawn-LICENSE.txt` | https://github.com/encounter/dawn |
| Inside Dawn: SPIRV-Tools, SPIRV-Headers, Vulkan-Headers, Vulkan-Utility-Libraries, Abseil, DirectX-Headers and the RenderDoc header | `bin/libwebgpu_dawn.dll` | Apache-2.0, MIT and those in the text | `Dawn-dependencias.txt` | Dawn's `DEPS` file at that commit |
| DirectX Shader Compiler (DXC), with `patches/dawn/0002` | `bin/dxcompiler.dll` | NCSA (LLVM Release License) and those in the texts | `DXC-LICENSE.txt`, `DXC-ThirdPartyNotices.txt`, `DXC-DxilCompression-LICENSE.txt` | https://github.com/microsoft/DirectXShaderCompiler, at the commit in Dawn's `DEPS` |
| SDL 3.4.20 | `bin/SDL3.dll` | zlib | `SDL-LICENSE.txt` | https://github.com/libsdl-org/SDL |
| libusb 1.0.29, unmodified | `bin/SDL3.dll` | LGPL-2.1-or-later | `libusb-COPYING.txt` | https://github.com/libusb/libusb/tree/v1.0.29 |
| nod `v2.0.0-alpha.12` | `bin/gatcha-*.exe` | MIT OR Apache-2.0 | `nod-LICENSE-MIT.txt`, `nod-LICENSE-APACHE.txt` | https://github.com/encounter/nod |
| Inside nod: Rust and C libraries (zstd, bzip2, liblzma, zlib…) | `bin/gatcha-*.exe` | MIT, Apache-2.0, BSD, zlib and others; list in the text | `nod-dependencias.txt` | https://crates.io, at the listed version |
| Rust 1.101.0 standard library | `bin/gatcha-*.exe` | MIT OR Apache-2.0 and those in the text | `Rust-std-COPYRIGHT.html` | https://github.com/rust-lang/rust/tree/1.101.0 |
| Dear ImGui 1.91.9b-docking | `bin/gatcha-runtime.exe` | MIT | `imgui-LICENSE.txt` | https://github.com/ocornut/imgui |
| Abseil 20240722.0 | `bin/gatcha-runtime.exe` | Apache-2.0 | `abseil-LICENSE.txt` | https://github.com/abseil/abseil-cpp |
| xxHash 0.8.3 | `bin/gatcha-runtime.exe` | BSD-2-Clause | `xxHash-LICENSE.txt` | https://github.com/Cyan4973/xxHash |
| {fmt} 12.1.0 | `bin/gatcha-runtime.exe` | MIT | `fmt-LICENSE.txt` | https://github.com/fmtlib/fmt |
| Tracy (client) 0.14.1 | `bin/gatcha-runtime.exe` | BSD-3-Clause | `tracy-LICENSE.txt` | https://github.com/wolfpld/tracy |
| JSON for Modern C++ 3.12.0 | `bin/gatcha-runtime.exe` | MIT | `nlohmann-json-LICENSE.txt` | https://github.com/nlohmann/json |
| libpng 1.6.58 | `bin/libpng16.dll` | libpng-2.0 | `libpng-LICENSE.txt` | https://github.com/pnggroup/libpng |
| zlib-ng 2.3.3 | `bin/libzlib1.dll` | zlib | `zlib-ng-LICENSE.txt` | https://github.com/zlib-ng/zlib-ng |
| Zstandard 1.5.7 | `bin/gatcha-runtime.exe` | BSD-3-Clause | `zstd-LICENSE.txt` | https://github.com/facebook/zstd |
| FreeType 2.14.3 | `bin/gatcha-runtime.exe` | FTL | `FreeType-LICENSE.txt`, `FreeType-FTL-LICENSE.txt` | https://freetype.org |
| SQLite 3.51.3 | `bin/gatcha-runtime.exe` | Public domain | (none needed) | https://sqlite.org |
| ncnn 20261020 | `bin/gatcha-texturas.exe` | BSD-3-Clause; parts under zlib and BSD-2-Clause | `ncnn-LICENSE.txt` | https://github.com/Tencent/ncnn |
| glslang, the copy inside ncnn | `bin/gatcha-texturas.exe` | BSD-3-Clause and the others in the text | `glslang-LICENSE.txt` | https://github.com/KhronosGroup/glslang |
| bc7enc | `bin/gatcha-texturas.exe` | MIT or public domain | `bc7enc-LICENSE.txt` | https://github.com/richgel999/bc7enc_rdo |
| Real-CUGAN model, (c) 2022 bilibili; ncnn weights, (c) 2019 nihui | `bin/modelos/realcugan-se-x4.*` | MIT | `Real-CUGAN-LICENSE.txt`, `realcugan-ncnn-vulkan-LICENSE.txt` | https://github.com/bilibili/ailab/tree/main/Real-CUGAN, https://github.com/nihui/realcugan-ncnn-vulkan |
| 4x-PBRify_UpscalerSPANV4 model (Kim2091), converted to ncnn | `bin/modelos/pbrify-span-x4.*` | CC0-1.0 | `PBRify-LICENSE.txt` | https://github.com/Kim2091/PBRify_Remix |
| Droid Sans | `bin/font_ansi.bin`, generated from it, and `bin/DroidSans.ttf` | Apache-2.0 | `DroidSans-LICENSE.txt` | https://github.com/google/fonts |
| Lilita One, by Juan Montoreano, unmodified | `bin/LilitaOne-Regular.ttf` | SIL OFL 1.1 | `LilitaOne-OFL.txt` | https://github.com/google/fonts/tree/main/ofl/lilitaone |
| llvm-mingw 20261006: clang and lld 23.1.3, libc++, libunwind, compiler-rt | `toolchain/`; the libraries, also inside every `.exe` and `.dll` of ours | Apache-2.0 WITH LLVM-exception | `toolchain-llvm-mingw.txt` | https://github.com/mstorsjo/llvm-mingw/releases/tag/20261006 |
| mingw-w64 headers, runtime and winpthreads, from that same package | `toolchain/`; the runtime, also inside every `.exe` and `.dll` of ours | ZPL-2.1, MIT, public domain and those in the texts | `toolchain-mingw-w64.txt`, `toolchain-mingw-w64-COPYING.MinGW-w64.txt`, `toolchain-mingw-w64-COPYING.MinGW-w64-runtime.txt`, `toolchain-mingw-w64-COPYING.winpthreads.txt` | https://www.mingw-w64.org |
| ninja 1.13.2 | `toolchain/bin/ninja.exe` | Apache-2.0 | `toolchain-ninja.txt` | https://github.com/ninja-build/ninja/releases/tag/v1.13.2 |

The files in `toolchain/` are the official ones, unmodified; versions and hashes are in `tools/deps.json`.

What the two HD texture models were trained on, according to their authors, is in `packaging/THIRD-PARTY.md` in the repository.
