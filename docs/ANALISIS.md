# Análisis inicial

Fecha: 14/12/2026. Hecho sobre el dump propio del disco.

## Disco

| Campo | Valor |
|---|---|
| Fichero | `Gotcha Force (USA).iso`, 1.459.978.240 bytes |
| SHA-1 | `dfe963e5070b9bec02bbbefba3f038b04dac953e` |
| ID | `GG4E08`, revisión 0 |
| Nombre interno | `GotchaForceUsa` |

El FST solo tiene tres ficheros:

| Fichero | Tamaño | Contenido |
|---|---|---|
| `afs_data.afs` | 455.866.368 | Contenedor AFS de CRI, 2857 entradas (datos del juego) |
| `poq_adx_usa.afs` | 354.742.272 | Contenedor AFS, 2115 entradas (audio ADX) |
| `opening.bnr` | 6.496 | Banner del disco |

No hay módulos REL: todo el código está en `main.dol`
(3.888.928 bytes, SHA-1 `91b32873d62ae25c0a9b08d665e1e8c19ae38a5f`).

## main.dol

| Sección | Dirección | Tamaño |
|---|---|---|
| T0 | 0x80003100 | 0x24E0 |
| T1 | 0x800055E0 | 0x2AAB80 |
| D0 | 0x802B0160 | 0x20 |
| D1 | 0x802B0180 | 0x20 |
| D2 | 0x802B01A0 | 0xACC0 |
| D3 | 0x802BAE60 | 0xF42C0 |
| D4 | 0x804335A0 | 0x2B20 |
| D5 | 0x80436A20 | 0x6AE0 |
| BSS | 0x803AF140 | 0x8E3E8 |

Entry point: `0x80003154`.

## Librerías identificadas

Todas por cadenas presentes en el binario.

**Dolphin SDK de Nintendo.** Build del 17 de abril de 2003, versión `0x2301`
(OS, EXI, SI, DVD y el resto de módulos habituales).

**Middleware de CRI.** Builds del 6 de febrero de 2003:
- Audio: ADXT 8.57, ADXF 7.01, ADXGC 1.21.
- Ficheros: CVFS 2.33, GCCI 1.09.
- Vídeo Sofdec: MWSFD 2.62, SFD 1.842, MPV 1.840.

**HAL sysdolphin (HSD).** Es el motor de *Super Smash Bros. Melee*. El binario contiene
`sysdolphin_base_library`, `hsd_jobj`, `hsd_dobj`, `hsd_mobj`, `hsd_tobj`, `hsd_lobj`,
`hsd_cobj` y nombres de fuente como `jobj.c`, `dobj.c`, `mobj.c`, `fobj.c`, `robj.c`, `wobj.c`.

Contra la decompilación de Melee ([doldecomp/melee](https://github.com/doldecomp/melee),
`src/sysdolphin/baselib`): de 19 cadenas de aserción HSD extraídas del binario, 17 aparecen
literalmente en ese código, incluida la errata `pobj: unexected type`. Puede que la versión
de HSD no sea idéntica (Melee es de 2001), pero el código es muy cercano.

## Prueba de recompilación

DolRecomp, commit `02e27aca` (10/10/2026), gcc 11.4 en Linux x86_64:

```
dolrecomp --gamecube main.dol recomp
```

**T1:** 699.104 instrucciones decodificadas, 699.097 reconocidas, 7 marcadas como datos
embebidos, 0 desconocidas.

**T0:** 2360 instrucciones, de las que 719 se reconocen y 1641 se marcan como datos
embebidos. Es lo esperable en el código de arranque.

**Salida:** 172 ficheros C (169 MB en total). Los 172, más `generated.c`, compilan con
`gcc -O0` sin errores.

**Aviso de código automodificable:** 604 direcciones en `generated_smc.txt`. Por opcode:
- 504 `stw`, 68 `stb` y 28 `sth`: escrituras cuyo destino la herramienta no puede
  descartar que sea código.
- 4 `icbi`: invalidación de caché de instrucciones.

No indica que el juego genere código en tiempo de ejecución, pero hay que revisarlo.
Rangos destacados: 0x800C2DDC-0x800C2EDC y 0x80174DA0-0x80174E7C.

Esta prueba solo cubre la CPU. Todavía no se ha probado el pipeline completo con ModernGekko.

## Primer arranque (fase 1)

Fecha: 14/12/2026. WSL2 con Ubuntu 24.04 (kernel 6.18.58.1-microsoft-standard-WSL2),
GCC 13.3.0, CMake 3.28.3. Submódulos: DolRecomp `1bec355`, ModernGekko `edd460a`.

### Build

`tools/verify-iso.sh "iso/Gotcha Force (USA).iso"` → `OK: GG4E08 rev 0, SHA-1 coincide`.

`make check` → `Build requirements satisfied.` No hubo que instalar paquetes.

`make tools` termina sin errores (1636/1636). CMake no encuentra pugixml, LZO, SFML,
MBEDTLS, CURL ni HIDAPI en el sistema (`Could NOT find ...`), pero no se detiene.
Mensaje que suena a fallo y no lo es (sale de `ScmRevGen.cmake` de Dolphin al calcular la
versión desde git):

```
fatal: bad revision '^master'
```

`make recompile ISO="iso/Gotcha Force (USA).iso"` extrae el disco a
`extracted/Gotcha-Force-USA/` y genera `build/modules/GG4E08/<hash>/gGG4E08_recomp.so`
(181/181). DolRecomp da las mismas cifras que en la fase 0: T0 `2360 decoded, 719 known,
1641 embedded data, 0 unknown`; T1 `699104 decoded, 699097 known, 7 embedded data,
0 unknown`; `module_tables.inc: 2 code ranges, 604 smc ranges, 172 chunk ranges`.

### Error: `--headless` se cae en ImGui

```
make run GAME=Gotcha-Force-USA RUN_ARGS="--headless"
```

```
[staticrecomp] core init
[staticrecomp] module loaded: build/modules/GG4E08/<hash>/gGG4E08_recomp.so entry=0x80003154
An error occurred.

  Condition: GImGui != __null && "No current context. Did you call ImGui::CreateContext() and ImGui::SetCurrentContext() ?"
  File: .../lib/ModernGekko/vendor/dolphin/Externals/imgui/imgui/imgui.cpp
  Line: 4985
  Function: GetIO

Ignore and continue?
Illegal instruction (core dumped)
make: *** [Makefile:167: run] Error 1
```

En el código: `lib/ModernGekko/tools/moderngekko_run.cpp:249-250` rellena el backend
de vídeo con el de `config.ini` (`backend=Vulkan` en `~/.local/share/moderngekko/config.ini`)
cuando no se pasa `--graphics`. Por eso nunca se llega a la rama de
`src/runtime/dolphin_runtime.cpp:661-664`, que elige `Null` en modo headless.
`--headless` acaba arrancando Vulkan sin ventana.

Forzando el backend Null no se cae:

```
make run GAME=Gotcha-Force-USA RUN_ARGS="--headless --graphics Null"
```

Sigue ejecutando hasta que lo corta `timeout -s INT 120` (exit 124). Estadísticas al cerrar:

```
[staticrecomp] shutdown: native=495944013 fallback=0 native_exc=102833 hook_fb=35968877 smc_failed=0 verifications=112 reverify_events=5 bursts=5778224 cycles=41396884229
```

No está demostrado que ImGui falle por la combinación Vulkan + headless: falta una traza
(gdb no está instalado). Solución sin tocar `lib/`: pasar `--graphics Null`. Pendiente
decidir si se documenta como parche para upstream.

### Hasta dónde llega (headless, backend Null)

Log de Dolphin activado con un `Config/Logger.ini` en un `--user-dir` aparte
(`OSREPORT`, `OSREPORT_HLE`, `BOOT`, `DVD`, `VI`, `Verbosity = 4`):

```
make run GAME=Gotcha-Force-USA RUN_ARGS="--headless --graphics Null --user-dir <dir>"
```

1. Boot HLE del BS2 y apploader (`This Apploader built Apr 17 2003 12:46:20`); se cargan
   las 8 secciones del DOL en las direcciones de la tabla de arriba.
2. Arranca el Dolphin OS: `Console Type : Development HW3 (10000006)`, `Memory 24 MB`,
   `Arena : 0x8044d540 - 0x817fffa0`, y las cabeceras de los módulos del SDK
   (EXI, SI, OS, DVD, GX, VI, PAD, CARD, DSP, AI, AR, ARQ, AX), todos `0x2301`.
3. Lecturas de DVD (105 en 60 s): 9 de 0x800 bytes desde `0x1b6a0000`, la zona de
   `opening.bnr` (`0x003d8000`), después `0x02429000` y siguientes, y a partir de ahí lecturas
   de `0xC000` bytes, más o menos una por segundo, hasta `0x22512800` (segundo 33).
   Después no hay más lecturas hasta el corte del segundo 60.
4. El juego no imprime ningún OSReport propio aparte del SDK.

No se puede confirmar con el log si entra en el bucle principal. Los mensajes de VI son
de nivel debug y en el build Release no se imprimen ni con `Verbosity = 5`.

### Lecturas fuera del FST

Offsets de los ficheros del FST (desde `extracted/Gotcha-Force-USA/sys/fst.bin`):

| Fichero | Rango en disco |
|---|---|
| `opening.bnr` | 0x003D8000-0x003D9960 |
| `poq_adx_usa.afs` | 0x26B49800-0x3BD98800 |
| `afs_data.afs` | 0x3BD98800-0x57058000 |

Casi todas las lecturas del arranque (`0x02429000`, `0x1b6a0000`, `0x224fa800`...) caen en
el hueco 0x003D9960-0x26B49800 (unos 620 MB), al que no apunta ningún fichero del FST.
En el ISO ese hueco no está vacío: 616 de 616 muestras (una por MiB) tienen bytes no nulos,
y en los offsets leídos los datos no tienen cabecera reconocible. Las lecturas
desde `0x003d9960` hasta `0x003de000` también se salen del final de `opening.bnr`.

Queda sin resolver si el hueco son datos del juego (direccionados por offset absoluto)
o relleno del disco, y qué devuelve ModernGekko al leer ahí arrancando desde el
directorio extraído en vez de desde el ISO. Si el juego necesita esos datos y el disco
virtual que monta desde `extracted/` no los contiene, este sería el primer bloqueo real.

### Con ventana

```
make run GAME=Gotcha-Force-USA RUN_ARGS="--user-dir <dir>"
```

Backend Vulkan sobre WSLg (X11, `XRRExtension-Version 1.6`), audio `Pulse`. Llega a los
mismos OSReport del SDK y aguanta 90 s sin caerse hasta el corte (exit 124):

```
[staticrecomp] shutdown: native=127433382 fallback=0 native_exc=33415 hook_fb=14716166 smc_failed=0 verifications=82 reverify_events=2 bursts=1616937 cycles=13751682093
```

No hay herramienta de captura en el entorno. Lo que muestra la ventana lo comprobó a ojo
quien hizo la prueba:

- Llega a la pantalla de título. Los logos de Capcom y de Gotcha Force se ven bien, en 4:3
  con bandas negras a los lados.
- El título de la ventana marca 30.6 FPS al principio. Después baja a unos 10 FPS y el
  audio se entrecorta.

Llegar a la pantalla de título implica que el juego sí entra en su bucle principal.

## Rendimiento en WSL (fase 1)

Fecha: 14/12/2026. Equipo: AMD Ryzen 7 5800X3D (16 hilos), NVIDIA GeForce RTX 3060 Ti
(driver Windows 621.47, según `/usr/lib/wsl/lib/nvidia-smi`).

### Dispositivos Vulkan en WSL

`vulkan-tools` no está instalado: el entorno del agente bloqueó `sudo apt install`.
Los dispositivos se han enumerado con un script de Python (ctypes sobre
`libvulkan.so.1`: `vkCreateInstance` + `vkEnumeratePhysicalDevices` +
`vkGetPhysicalDeviceProperties`) y `VK_LOADER_DEBUG=driver`:

```
vkCreateInstance: 0
GPU0: llvmpipe (LLVM 20.1.2, 256 bits) | tipo=CPU | vendor=0x10005 | api=1.4.318
```

Es el único dispositivo. Los ICD de `/usr/share/vulkan/icd.d/` son los de Mesa 25.2.8
(`asahi`, `gfxstream_vk`, `intel`, `intel_hasvk`, `lvp`, `nouveau`, `radeon`, `virtio`).
No hay `dzn_icd.json` (Vulkan sobre D3D12) ni ICD de NVIDIA para WSL, así que la RTX
no se ve por Vulkan.

### Adaptador que elige ModernGekko

El log de Dolphin a nivel Info no imprime el nombre del adaptador (solo
`1 vulkan queue families`). Como llvmpipe es el único dispositivo, el backend Vulkan
renderiza por fuerza en CPU, en los mismos núcleos que ejecutan el juego.

### Velocidad de la CPU emulada

Con `--graphics Null` el contador del título se queda en `0.0 FPS` todo el rato: cuenta
fotogramas presentados y Null no presenta ninguno. Con Null y ventana la imagen sale
en negro y el audio suena, según quien hizo la prueba.

Como medida se usa el `cycles=` de `[staticrecomp] shutdown`. Es `m_charged_cycles`, los
ciclos de Gekko que carga el código nativo
(`vendor/dolphin/Source/Core/Core/PowerPC/StaticRecomp/StaticRecompCore_Run.cpp:179`).
El reloj de GameCube es 486 MHz (`HW/SystemTimers.cpp:233`). Segundos emulados =
cycles / 486e6:

| Prueba | Corte | cycles | Emulado | Emulado/real |
|---|---|---|---|---|
| `--graphics Null`, con ventana | 75 s | 31.778.207.291 | 65,4 s | 0,87 |
| `--headless --graphics Null` | 120 s | 41.396.884.229 | 85,2 s | 0,71 |
| Vulkan (llvmpipe), con ventana | 90 s | 13.751.682.093 | 28,3 s | 0,31 |

El tiempo real incluye unos 4 s de arranque antes de que empiece la CPU emulada. Es una cota
inferior: no está comprobado si el contador incluye el tiempo que el juego pasa esperando
(idle skipping), y la prueba headless de 120 s da menos que la de 75 s con ventana sin una
explicación clara.

### Conclusión

El problema es gráfico, de WSL. Con Vulkan sobre llvmpipe la CPU emulada avanza unas
3 veces más despacio que con Null. Eso cuadra con lo observado: de 30 FPS
(probablemente el ritmo normal del juego en la pantalla de título) a unos 10 FPS, un
tercio, con el audio entrecortado. El código recompilado está cerca del tiempo real, pero
con esta medida no se puede afirmar que llegue al 100 %.

Para medir el rendimiento de verdad hace falta una GPU accesible por Vulkan. Opciones:
el build de Windows (fase 4), Linux nativo o la Steam Deck, o probar en WSL con `--graphics OGL`
(WSLg expone OpenGL a través de D3D12). Esta última no se ha probado.

### Prueba con `--graphics OGL`

```
moderngekko-run --game extracted/Gotcha-Force-USA --module <módulo> --graphics OGL --user-dir <dir>
```

La ventana se abre y se cierra al momento, sin llegar a ejecutar el juego:

```
Failed to initialize video backend!
[staticrecomp] shutdown: native=0 fallback=0 native_exc=0 hook_fb=0 smc_failed=0 verifications=0 reverify_events=0 bursts=0 cycles=0
```

Lo mismo con `GALLIUM_DRIVER=d3d12`. Lo que se sabe:

- Un contexto EGL de prueba (script ctypes sobre `libEGL.so.1`) da por defecto
  `llvmpipe (LLVM 20.1.2, 256 bits)` y el aviso `DRI3 error: Could not get DRI3 device`.
  Con `GALLIUM_DRIVER=d3d12` da `D3D12 (NVIDIA GeForce RTX 3060 Ti)`, OpenGL 4.6 Core.
- ModernGekko compila el backend OGL pero fuerza `ENABLE_EGL OFF`
  (`lib/ModernGekko/CMakeLists.txt:116`), así que en Linux usa GLX.

Hipótesis sin confirmar (no hay traza): GLX sobre la XWayland de WSLg no consigue un
contexto válido para Dolphin. Probarlo exigiría cambiar `lib/`. Se descarta: el rendimiento
real se medirá en la Steam Deck.

## Distribución con RecompLauncher (fase 2b)

Fecha: 14/12/2026. Referencias: [RecompLauncher DEVELOPERS.md](https://raw.githubusercontent.com/elripalda/RecompLauncher/main/docs/DEVELOPERS.md),
[schema](https://recomplauncher.com/schema/recomplauncher.json) y, de
[UltraTears](https://github.com/kuraeow/ultratears), `BUILDING.md` y `tools/deps.json`.

### Qué necesita la compilación del módulo

`moderngekko-port build` (`lib/ModernGekko/tools/moderngekko_port.cpp`):

- Elige el compilador por nombre (`clang`, `gcc` o `cl`, líneas ~588-620) y lo busca en el
  `PATH`. Con clang en Linux añade `-flto=thin -fuse-ld=lld`.
- Llama a `cmake` y a `ninja` del `PATH` (~800) sobre `vendor/dolphin/module-template`.
- Lee la plantilla, GXRuntime y las cabeceras ABI de `MODERNGEKKO_SOURCE_DIR`, una ruta
  absoluta fijada al compilar (`lib/ModernGekko/CMakeLists.txt:610`). Así no sirve en una
  release que se instala en cualquier carpeta.
- No hay parches de Dolphin para este juego: no existe `Data/Sys/GameSettings/GG4E08.ini`.

La plantilla (`vendor/dolphin/module-template/CMakeLists.txt`, 174 líneas) hace poco:

1. Ejecuta `gen_module_tables.py` (142 líneas, solo `re`, `sys` y `pathlib`), que genera
   `module_tables.inc` a partir de `generated.h`, `generated_smc.txt` y `main.dol`.
2. Compila los chunks, 6 ficheros de GXRuntime y `module_export.c`, y enlaza un `.so` con
   `-lm` y `--version-script=module.exports`.

Flags efectivos de la build con gcc (`build.ninja` del módulo): `-O3 -DNDEBUG -std=gnu11
-fPIC -fvisibility=hidden -O2 -ffp-contract=off -fno-fast-math`. El último `-O2` es el que cuenta.

Ficheros que abre la compilación (`ninja -C <module-build> -t deps`):

- De ModernGekko, 10 ficheros: `GXRuntime/include/core/{cpu.h,types.h}`, 6 `.c` y
  `cpu_interpreter_private.h` de `GXRuntime/src/core`,
  `Source/Core/Core/PowerPC/StaticRecomp/StaticRecompABI.h` y `module-template/module_export.c`.
  Además, al enlazar, `module.exports`.
- Del sistema, 176 cabeceras: 11 de glibc de primer nivel (`alloca.h`, `endian.h`,
  `features.h`, `features-time64.h`, `math.h`, `stdc-predef.h`, `stdint.h`, `stdio.h`,
  `stdlib.h`, `string.h`, `strings.h`), los `bits/`, `gnu/` y `sys/` que arrastran, y los
  intrínsecos del compilador (`immintrin.h` y familia, `stdatomic.h`, `stddef.h`...).

### Cómo lo resuelve UltraTears

`tools/deps.json` fija cada herramienta por URL, tamaño y sha256. En Linux (`linux_host`):

- LLVM 23.1.3, release oficial `LLVM-23.1.3-Linux-X64.tar.xz` (2.016.524.848 bytes),
  extrayendo solo `members`: `bin/clang-23`, `clang`, `clang++`, `lld`, `ld.lld`, `llvm-ar`,
  `llvm-ranlib`, `llvm-objcopy`, `llvm-strip` y `lib/clang/23/include`.
- ninja 1.13.2, `ninja-linux.zip` oficial (134.040 bytes).
- Python 3.14 de python-build-standalone (76 MB).
- Como sysroot, el SDK de Steam Runtime 3 "sniper" (1,2 GB). Sin cmake.

Según su `BUILDING.md`, la release lleva el compilador y el kit de Linux recortados a los
ficheros que abren las builds, medidos con los registros de ninja, `clang -M` y la traza del
enlazador.

### Propuesta para Linux x86_64

- **Sin cmake.** `gatcha-force --prepare` escribe un `build.ninja` equivalente a la plantilla.
  El módulo construido así carga y ejecuta el juego (prueba más abajo).
- **clang + lld** del release oficial de LLVM, fijado en `tools/deps.json` por URL, tamaño
  y sha256, extrayendo solo `clang`, `ld.lld` y `lib/clang/<N>/include`.
- **ninja** oficial (`ninja-linux.zip`), fijado igual.
- **Cabeceras de glibc**: las medidas arriba, sacadas del sysroot de sniper (fijado igual).
  Al enlazar, el `.so` necesita además los crt y los stubs de libc/libm del sysroot. Queda
  por probar si basta con `-nostdlib`, dejando sin resolver los símbolos de libc y libm, que
  ya tiene cargados `moderngekko-run`.
- **Sin Python**: portar `gen_module_tables.py` a C++ dentro de `gatcha-force`.
- La release se compila en el SDK de sniper. El `moderngekko-run` actual pide `GLIBC_2.38`
  y `GLIBCXX_3.4.32` (`objdump -T`) y enlaza 45 bibliotecas del sistema (`ldd`).

Sin probar todavía: que los binarios del release de LLVM funcionen en SteamOS, el tamaño
del toolchain ya recortado, y las licencias de lo que se redistribuye.

### Prototipo `gatcha-force`

`src/gatcha-force/main.cpp`, compilado con `make launcher`. `make dist` monta la release en
`dist/gatcha-force` (42 MB, sin toolchain): `gatcha-force`, `bin/{moderngekko-run,dolrecomp,Sys}`,
`module/` con los ficheros medidos arriba, y `recomplauncher.json`.
De momento usa el `cc`, `ninja` y `python3` del sistema.

```
gatcha-force --prepare --game=<iso> --data <dir>
```

1. Comprueba la extensión y el ID `GG4E08`. Si no cuadra, responde con `wrong-input game <motivo>`.
2. Si `<dir>/build/prepared.txt` coincide (identidad de la copia: tamaño y FNV-1a de los
   primeros 0x440 bytes; identidad de las herramientas: versión del build, hash de
   `dolrecomp` y de `gen_module_tables.py`, y `cc --version`), imprime
   `progress 1 Already built` y termina.
3. `dolrecomp extract` → `<dir>/game`; `dolrecomp --cpu gekko --gamecube` →
   `gen_module_tables.py` → `build.ninja` → `ninja`, que da el `progress` de cada objeto.
4. Borra el C generado y los objetos, y escribe `prepared.txt` al final.

Sin `--prepare`, `gatcha-force --data <dir> [args]` ejecuta `moderngekko-run --game <dir>/game
--module <dir>/build/gGG4E08_recomp.so --user-dir <dir>/user [args]`.

### Tiempo de prepare

Ryzen 7 5800X3D (16 hilos), WSL2, gcc 13.3.0, `-j16`, con `{data}` vacío:

```
/usr/bin/time -v dist/gatcha-force/gatcha-force --prepare "--game=iso/Gotcha Force (USA).iso" --data <dir>
```

`Elapsed (wall clock) time: 6:21.44`, `Maximum resident set size (kbytes): 671820`, exit 0.

Segunda pasada desde cero, con marca de tiempo por línea (segundos):

| Fase | Termina en |
|---|---|
| Extraer el disco | 0,6 |
| DolRecomp | 0,8 |
| Tablas y `build.ninja` | 1,0 |
| Compilar 180 objetos y enlazar | 385,8 |

Las fases de extracción y DolRecomp van con caché de disco caliente. El objeto más lento
tarda 50 s (`chunk_0161_text1_802855E0`, `.ninja_log`). Prácticamente todo `prepare` es
compilar.

Ejecutar `prepare` otra vez devuelve `progress 1.000 Already built` en 0,00 s.

Ocupa en `{data}`: `game/` 777 MB (los ficheros del FST, sin el hueco de 620 MB) y
`build/` 75 MB (el `.so` son 77.858.184 bytes).

Arranque desde la release con ese módulo:

```
timeout -s INT 40 dist/gatcha-force/gatcha-force --data <dir> --headless --graphics Null
```

```
[staticrecomp] module loaded: <dir>/build/gGG4E08_recomp.so entry=0x80003154
[staticrecomp] shutdown: native=144531415 fallback=0 native_exc=37209 hook_fb=16006635 smc_failed=0 verifications=85 reverify_events=5 bursts=1822477 cycles=15415358945
```

No medido: clang con ThinLTO (no está instalado) ni la Steam Deck.

### recomplauncher.json

Borrador en la raíz del repo; `make dist` lo copia a la release. Valores:

- **Input `game`:** solo la extensión `iso` y `check.ids: ["GG4E08"]` (RVZ y GCZ, más adelante).
- **`prepare`:** `--prepare --game={input:game} --data {data}` y
  `done: ["{data}/build/prepared.txt"]`.
- **`start`:** `--data {data}`.
- **`saves`:** `{data}/user/GC`.
- **`system.linux`:** `glibc 2.38`, la del build actual; bajará con el build en sniper.

`gatcha-force` rechaza con `wrong-input` todo lo que no sea `.iso`. `dolrecomp extract` solo
acepta `.iso` y `.wbfs` (`lib/DolRecomp/src/frontend/container/disc_extract.c:74`).
No se declara versión mínima de Vulkan hasta medirla.

### Toolchain empaquetado

**`gen_module_tables.py` portado a C++** (`GenerateModuleTables` en `src/gatcha-force/main.cpp`).
Con los mismos `generated.h`, `generated_smc.txt` y `main.dol`, la salida es idéntica a la del
script:

```
python3 gen_module_tables.py ... tables-py.inc
gatcha-force --gen-module-tables ... tables-cpp.inc
cmp tables-py.inc tables-cpp.inc   # sin diferencias
fced1870c201f540b7a75ce2341d49c1e4774c405690852d87245e2648c79a90  (los dos)
```

**`tools/deps.json`**. `tools/fetch-toolchain.py` lo descarga en `build/deps` y comprueba
tamaño y sha256:

| Pieza | Versión | Fuente | Comprobación |
|---|---|---|---|
| clang + lld | LLVM 23.1.3 | release oficial `LLVM-23.1.3-Linux-X64.tar.xz` | sha256 `ca9fe385…`, el mismo que fija UltraTears |
| Licencia de LLVM | llvmorg-23.1.3 | `llvm/LICENSE.TXT` | sha256 `8d85c105…` (UltraTears) |
| ninja | 1.13.2 | `ninja-linux.zip` oficial | sha256 `5749cbc4…` (UltraTears) |
| Cabeceras de glibc | 2.31-13+deb11u14 | `libc6-dev` de Debian 11 en snapshot.debian.org | sha1 `52942951…` según snapshot; sha256 propio `7d400219…` |

Debian 11 es la base de Steam Runtime sniper. El `.deb` ocupa 2,3 MB, frente a los 1,2 GB
del sysroot de sniper que usa UltraTears.

**Enlace con `-nostdlib`: funciona.** El `.so` no tiene ninguna entrada `NEEDED`
(`readelf -d`) y deja sin resolver solo símbolos de libc y libm (`nm -D --undefined-only`):

```
calloc ceil floor fma fmod fprintf free ldexp ldexpf memset stderr trunc
```

`moderngekko-run` los resuelve al cargarlo, porque ya tiene libc y libm. Arranque con ese
módulo: `fallback=0`, `smc_failed=0`. No hacen falta crt, stubs de libc ni compiler-rt.

**Recorte.** Con `ninja -t deps`, la build con clang abre 198 ficheros del toolchain:
130 de `lib/clang/23/include` y 68 cabeceras de glibc. Ninguno de `/usr`. La lista está en
`tools/toolchain-used.txt` y `make dist` copia solo eso. Los binarios van con
`strip --strip-all`:

| Fichero | Original | Sin símbolos |
|---|---|---|
| `clang-23` | 282.498.544 | 246.001.184 |
| `lld` | 213.104.816 | 145.012.528 |

Peso en la release: toolchain 377 MB (binarios 374 MB, cabeceras 3,3 MB); release completa
418 MB; `GatchaForce-0.0.1-Linux-x64.tar.xz` 104.852.436 bytes (`xz -6`).

Requisitos (`objdump -T`, `ldd`): `clang-23` y `lld` piden GLIBC_2.34, `libz`, `libstdc++`,
`libm` y `libgcc_s`; `ninja` pide GLIBC_2.15.

**Tiempos de prepare** (Ryzen 7 5800X3D, 16 hilos, `-j16`, `{data}` vacío):

| Compilador | Total | CPU sumada (`.ninja_log`) | Objeto más lento |
|---|---|---|---|
| gcc 13.3.0 `-O2` | 381 s / 386 s | 5877 s | 50 s |
| clang 23 `-O2` | 568 s | 5745 s | 256 s |
| clang 23 `-O2 -flto=thin` | 633 s | 3642 s | 232 s, más 218 s de enlace |

El objeto más lento es siempre `chunk_0161_text1_802855E0`. Con clang marca el final: entra
de los últimos y tarda más que el resto de la build. Con ThinLTO, además, el enlace (que
genera el código) va después.
Ese chunk compilado aparte con `-O1` pasó de 400 s sin terminar (lo corté): bajar la
optimización no sirve. El tamaño del `.c` no predice el tiempo: ese chunk es el 39.º por
tamaño.

Desde la tarball recortada (`dist/GatchaForce-0.0.1-Linux-x64.tar.xz` descomprimida en una
carpeta limpia): `prepare` en 506,8 s, exit 0, y el juego arranca con ese módulo
(`fallback=0`, `smc_failed=0`). El recorte no rompe la build. La diferencia con los 568 s
anteriores depende de cuándo entra el chunk lento.

Decisión: clang sin LTO por defecto (`GATCHA_LTO=1` lo activa para pruebas). Pendiente:
evitar que el chunk lento quede para el final.

### Escrituras fuera de `{data}` y autoactualización

Juego arrancado desde la release con `HOME`, `XDG_DATA_HOME`, `XDG_CONFIG_HOME` y
`XDG_CACHE_HOME` apuntando a una carpeta vacía, `RECOMPLAUNCHER_DATA=<dir>` y sin `--data`,
45 s con ventana y Vulkan:

- En `{data}/user`: `config.ini`, `GC/SRAM.raw`, `Wii/fst.bin` y `Wii/shared2/sys/SYSCONF`.
- Fuera: `$XDG_CACHE_HOME/mesa_shader_cache/`, la caché de shaders del driver Mesa (en
  la Deck, RADV también es Mesa), y `$XDG_CONFIG_HOME/pulse/cookie`, que crea libpulse si
  no existe.
- En el `HOME` real, nada nuevo.

Cambio: `gatcha-force` pone `MESA_SHADER_CACHE_DIR={data}/cache` antes de arrancar, salvo
que el jugador ya la tenga, y Mesa crea dentro `mesa_shader_cache/`. Comprobado desde la
tarball con un `HOME` falso: fuera de `{data}` solo queda `pulse/cookie`, y la caché de Mesa
(164 ficheros) está en `{data}/cache`. La cookie de PulseAudio es del sistema de audio
y se deja.

Código: `moderngekko-run` usa `XDG_DATA_HOME` o `~/.local/share` solo sin `--user-dir`
(`tools/moderngekko_run.cpp:87-98,165`), y `gatcha-force` siempre lo pasa. La caché
`~/.cache/moderngekko/modules` es de `moderngekko-port`, que la release no lleva.

Autoactualización: `ENABLE_AUTOUPDATE:BOOL=OFF` en `build/CMakeCache.txt`, y ni `tools/`
ni `src/` de ModernGekko usan el `AutoUpdateChecker` de Dolphin. En el binario siguen la
clave de configuración `MAIN_AUTOUPDATE_UPDATE_TRACK` y la URL de NUS de la actualización
de sistema de la Wii emulada, que solo se usa desde su menú. `gatcha-force` no tiene
código de red.

## Fallo en la Deck: ruta de instalación con espacios (0.0.1 → 0.0.2)

Al instalar 0.0.1 desde RecompLauncher en la Deck, en
`/home/deck/Games/Recomp Library/gh-crosus97-gatcha-force/`, `prepare` falla (salida que
aportó quien hizo la prueba):

```
FAILED: [code=127] obj/6_cpu_interpreter_integer.o
/home/deck/Games/Recomp Library/gh-crosus97-gatcha-force/toolchain/bin/clang -O2 ... --sysroot=/home/deck/Games/Recomp Library/.../toolchain/sysroot ...
/bin/sh: line 1: /home/deck/Games/Recomp: No such file or directory
```

Causa: `gatcha-force` escribía las variables `cc`, `cflags` y `ldflags` de `build.ninja`
con el escape de rutas de ninja (`$ `). En el valor de una variable, `$ ` es un espacio
literal, y ninja ejecuta `command` con `/bin/sh -c`, que parte la ruta en dos.

Arreglo (`src/gatcha-force/main.cpp`), con tres escapes según el contexto:

- `ShellQuote`: cada argumento con ruta va entre comillas simples para `sh`, y cada `'`
  interior como `'\''`.
- `NinjaVar`: en el valor de una variable solo se escapa `$` como `$$`.
- `NinjaPath`: en las líneas `build`, `$` como `$$`, espacio como `$ ` y `:` como `$:`.
- `$in` y `$out` los cita ninja por su cuenta.

Resultado en una instalación en `/tmp/Prueba Recomp Library/Gatcha's Fórce/`:

```
cc = '/tmp/Prueba Recomp Library/Gatcha'\''s Fórce/toolchain/bin/clang'
build obj/1_cpu.o: cc /tmp/Prueba$ Recomp$ Library/Gatcha's$ Fórce/module/GXRuntime/src/core/cpu.c | module_tables.inc
```

Otros sitios que lanzan procesos:

- `gatcha-force` lanza DolRecomp, ninja y `moderngekko-run` con `execvp` y un vector de
  argumentos, sin pasar por el shell.
- DolRecomp extrae los discos de GameCube de forma nativa
  (`extract_gamecube_iso_native`, `lib/DolRecomp/src/frontend/container/disc_extract.c:769`).
  Solo usa `system()` con el puente `wit` para Wii, y ahí cita los argumentos (`quote_arg`).
- `lib/ModernGekko/src` y `tools/moderngekko_run.cpp` no usan `system` ni `popen`.
- `check-system.sh` cita `"$0"` y `"$b"`.

Prueba de regresión con la tarball 0.0.2, descomprimida con su contenido directamente en
`/tmp/Prueba Recomp Library/Gatcha's Fórce/` (como hace RecompLauncher) y con el ISO
enlazado como `Mi copia's (USA).iso`:

- `check-system.sh`: `Todo carga`.
- `gatcha-force --prepare "--game=<instalación>/Mi copia's (USA).iso" --data <instalación>/recompdata`:
  `progress 1.000 Listo en 481 s`, exit 0. Una segunda ejecución da `progress 1.000 Already built`.
- Arranque solo con `RECOMPLAUNCHER_DATA=<instalación>/recompdata`, con `HOME` y `XDG_*` falsos:
  `module loaded: /tmp/Prueba Recomp Library/Gatcha's Fórce/recompdata/build/gGG4E08_recomp.so`,
  `fallback=0`, `smc_failed=0`. Fuera de `{data}` solo `pulse/cookie`.

### Licencias en la release (0.0.2)

- Repo: `LICENSE` con el texto GPL-3.0 (el mismo fichero que `lib/ModernGekko/LICENSE`, sha256
  `3972dc97…`); el README y `main.cpp` declaran GPL-3.0-or-later.
- Tarball: `THIRD-PARTY.md` (componente, ficheros, licencia, texto y fuente) y `licenses/`:
  `GPL-3.0.txt`, `ModernGekko-LICENSE.txt`, `DolRecomp-LICENSE.txt`, `Dolphin-COPYING.txt`,
  `Dolphin-LICENSES/` (GPL-2.0-or-later, BSD-3-Clause, MIT, CC0-1.0),
  `Dolphin-Externals-licenses.md`, `LLVM-LICENSE.txt`, `ninja-COPYING.txt` (fijado en
  `tools/deps.json`, sha256 `eb7e9ab9…`) y `glibc-COPYRIGHT.txt`.
- Se quita `module/gen_module_tables.py`: no se usa desde el port a C++.

Revisión de `GatchaForce-0.0.2-Linux-x64.tar.xz` (sha256 `1b49136e…`, 104.850.656 bytes,
2972 entradas):

- Ningún nombre de dato del juego ni de código generado.
- 0 coincidencias de sha1 con los 8 ficheros de `extracted/Gotcha-Force-USA`.
- 0 de 21 fragmentos de 64 bytes del código de `main.dol`.

Regla de la ISO (CLAUDE.md, commit `9a81d79`): la release no lleva BIOS ni IPL. En `bin/Sys/GC`
van las fuentes libres de Dolphin (basadas en Droid Sans, Apache-2.0, según
`Data/Sys/GC/font-licenses.txt`) y la "free DSP ROM made by the Dolphin Team"
(`Source/Core/Core/DSP/DSPCore.cpp:77-92`). El arranque es HLE (`Faking GC BS2...` en el log).
Las dos cosas están en `THIRD-PARTY.md`.
