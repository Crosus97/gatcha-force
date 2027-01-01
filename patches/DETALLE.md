# Parches de Dawn, DXC y aurora: qué hacen y cómo rehacerlos

La tabla de `patches/README.md` resume todos los parches. Aquí está lo necesario para rehacer estos cuando se actualice Dawn o aurora.

**Versiones a las que corresponden:** aurora `f77492f` (submódulo `lib/aurora`) y el Dawn de `encounter/dawn` que fija `tools/win/dependencias.py`
(variable `DAWN`), con el DXC que descarga ese Dawn. Los de `dawn/` solo se usan en Windows; los de `aurora/`, en los dos sistemas.

## Dawn: `dawn/0001-mingw-w64.patch`

Dawn solo se prueba en Windows con las cabeceras del SDK de Microsoft. Con las de mingw-w64 fallan ocho ficheros:

| Fichero | Qué cambia | Por qué | Cuándo sobra |
|---|---|---|---|
| `src/dawn/native/d3d/D3DError.h` | Incluye antes `windows_with_undefs.h` | En mingw-w64, `HRESULT` solo existe tras `windows.h` | Si Dawn lo incluye ya |
| `src/dawn/native/d3d/d3d_platform.h`, `d3d12/BackendD3D12.cpp` | `DXProgrammableCapture.h`, y el código que la usa, solo si la cabecera existe | mingw-w64 no la trae. Solo sirve para capturas de PIX | Si mingw-w64 la añade |
| `src/dawn/native/d3d11/QueueD3D11.cpp` | `flags \|= X` pasa a `flags = static_cast<…>(flags \| X)` | mingw-w64 no define `\|=` para ese `enum` | Si lo define |
| `src/dawn/native/d3d12/D3D12Info.cpp` | Los modelos de shader 6.8 y 6.9, por su valor (`0x68`, `0x69`) | Sus cabeceras aún no los nombran | Si los nombran |
| `src/dawn/native/d3d12/SharedBufferMemoryD3D12.cpp` | `IID_PPV_ARGS` en vez de `__uuidof(variable)` | El `__uuidof` de mingw-w64 pide un tipo, no una variable | Se puede proponer a Dawn |
| `src/tint/utils/system/env_windows.cc` | Incluye `<cstdlib>` | En MSVC llega por otra cabecera | Se puede proponer a Dawn |
| `third_party/abseil-cpp/…/time_zone_info.cc` | `O_NONBLOCK` vale 0 si no existe | Windows no lo tiene | Si abseil lo corrige |

## DXC: `dawn/0002-dxc-mingw-w64.patch`

DXC (`third_party/directx-shader-compiler`) sabe compilarse con MSVC en Windows y con clang en Linux, pero no con clang en Windows. Casi todo el parche consiste en separar esas
dos preguntas: **¿es Windows?** (`_WIN32`) y **¿es MSVC?** (`_MSC_VER`).

| Fichero | Qué cambia | Por qué |
|---|---|---|
| `include/dxc/Support/MinGWAtl.h` (nuevo) | Las clases de ATL que usa DXC (`CComPtr`, `CComHeapPtr`, `CComBSTR`, conversiones de texto…) y las trazas ETW vacías | ATL solo viene con Visual Studio. Son las de su `WinAdapter.h` (la versión para Linux, licencia de LLVM/NCSA), sobre las funciones reales de Windows: ahí no hay código de Microsoft Visual Studio |
| `include/dxc/WinAdapter.h` | En mingw: anotaciones SAL, `_countof` y `CROSS_PLATFORM_UUIDOF` sobre `__mingw_uuidof` | mingw-w64 no usa `__declspec(uuid)`: sin esto, las interfaces de DXC no tienen identificador |
| `include/dxc/Support/WinIncludes.h` | Trata mingw como Windows, carga `MinGWAtl.h` y no redefine lo de `LARGE_INTEGER` | Es la puerta de entrada a las cabeceras de Windows |
| `include/dxc/Support/Global.h` | Las macros de error, también en mingw; `vsnprintf` en vez de `vsnprintf_s` | La variante de cuatro argumentos es una plantilla de MSVC |
| `include/dxc/dxcapi.h` | Incluye `WinAdapter.h` en mingw | Dawn usa esta cabecera directamente |
| `tools/clang/lib/Basic/LangOptions.cpp` | La rama de Unix, también en mingw | Define ahí las constantes estáticas de las opciones; con MSVC no hace falta, con clang para mingw sí |
| `tools/clang/tools/dxcompiler/CMakeLists.txt` | Sin MSVC, fuera `DXCompiler.rc` y `dxcdia.cpp`, y sin las bibliotecas de DIA | Piden `mc.exe` y el DIA SDK. Se pierden las trazas ETW, los datos de versión de la DLL y la lectura de PDB: nada de eso se usa |
| `DXCompiler.cpp`, `dxcapi.cpp`, `dxcompilerobj.cpp`, `dxcpdbutils.cpp`, `dxcvalidator.cpp` | `_WIN32` o `LLVM_ON_WIN32` pasa a `_MSC_VER` | Esas partes usan ETW, DIA o PDB |

**Al actualizar:** se compila sin el parche y se mira cada `#ifdef _WIN32` que falle. Si protege ETW, DIA o PDB, pasa a `_MSC_VER`; si es una llamada normal a Windows, se queda. Si
`WinAdapter.h` gana clases de ATL, hay que llevarlas a `MinGWAtl.h`.

## Dawn: `dawn/0003-dxc-sin-dxil-dll.patch`

| Fichero | Qué cambia | Por qué |
|---|---|---|
| `src/dawn/native/d3d12/PlatformFunctionsD3D12.cpp` | `dxil.dll` se carga si está, pero no es obligatoria | Es de Microsoft y no es libre. Desde la 1.8.2502, DXC firma los shaders sin ella |
| `src/dawn/native/CMakeLists.txt` | Solo copia `dxil.dll` si hay de dónde | Lo mismo, al compilar |
| `third_party/CMakeLists.txt` | En mingw: `DXC_DISABLE_ALLOCATOR_OVERRIDES`, y las opciones de MSVC solo con MSVC | El `operator new` propio de DXC serviría también a libc++, enlazada dentro, antes de que DXC se inicie |

## aurora

| Parche | Lo que hay que conservar al rehacerlo |
|---|---|
| `0001-shaders-en-paralelo` | aurora compila los shaders en un hilo y, al dibujar, espera o se salta el dibujo. Con el parche: 1) de 1 a 4 hilos; solo uno hace el trabajo de fondo; 2) con `AuroraSetDrawsBlocking(true)` se espera al **codificar** el dibujo (`get_pipeline`), no al grabarlo, para que todos los del fotograma se compilen a la vez; 3) si la espera pasa de 50 ms, se vuelve a presentar el último fotograma con un aviso. El aviso se construye en el hilo principal, porque ImGui no es seguro entre hilos. Sin él vuelven las paradas largas de #12 |
| `0002-escalador-de-textos` | Función nueva (`lib/gfx/texture_upscale.*`) y un gancho en `lib/gx/texture.cpp`, donde se decodifica una textura estática. El factor tiene que entrar en la **clave de la caché** de texturas: si no, al cambiar el ajuste salen las antiguas. Solo C4 e IA4 sin mipmaps ni repetición, y las C8 de la lista. Con factor 1, nada cambia |
| `0003-texturas-hd` | El límite de memoria de `lib/gfx/texture_replacement.cpp` pasa de constante a variable atómica (`set_replacement_cache_budget`), y `replacement_cache_stats` da las cuentas que enseña el menú. Las de carga van con `s_jobMutex`; las demás, con `s_registryMutex` |
| `0004-mingw-w64` | `comsuppw.lib` solo con MSVC. En mingw-w64, `_bstr_t` está entero en `comutil.h` |
| `0005-d3d12-bordes` | En `map_logical_viewport`, solo con D3D12: el rectángulo de dibujo se amplía a píxeles enteros, como ya hace `map_logical_scissor`. Sin él, la última fila sale negra cuando la escala no da un número entero de filas (`docs/WINDOWS.md`, apartado 16) |

`0001`, `0002` y `0003` son funciones nuestras, no arreglos: aurora no las trae. `0004` y `0005` se pueden proponer a aurora.

## Cómo rehacerlos

**aurora:** en una copia limpia del commit nuevo se aplican en orden con `git apply --3way`, se corrige lo que no encaje y se guarda cada uno con `git diff`. Al configurar, CMake rehace su copia sola.

**Dawn:**
1. Cambiar en `tools/win/dependencias.py` la versión y su SHA-256. Tiene que ser la que pide la aurora nueva (`lib/aurora/cmake/AuroraDependencyVersions.cmake`).
2. Extraer las fuentes en una carpeta con `git init` y un commit, ejecutar `tools/fetch_dawn_dependencies.py` y aplicar los tres parches.
3. Corregir y guardar cada parche con `git diff`, con las rutas desde la raíz de Dawn.
4. `tools\win\build.ps1 -Compiler llvm-mingw -Deps <carpeta nueva>`. Al final comprueba solo que ninguna DLL pide el runtime de Visual C++ ni `dxil.dll`.
5. Comparar la imagen con la versión anterior, con D3D12 y con Vulkan (`tools/win/captura.ps1`, `docs/WINDOWS.md`, apartado 11).
