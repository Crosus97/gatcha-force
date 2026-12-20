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

## Mandos (0.0.3, issue #5 parte 1)

Fecha: 14/12/2026. Submódulos: ModernGekko `edd460a` (más `patches/ModernGekko/`), SDL 3.4.4
(`vendor/dolphin/Externals/SDL`, `release-3.4.4`).

### Perfil por defecto

`gatcha-force` (`src/gatcha-force/pad.cpp`) enlaza el generador de ModernGekko
(`lib/ModernGekko/tools/frontend_config.cpp`, el "GameCube profile" de su lanzador) y el SDL3
estático que compila ModernGekko. Antes de arrancar el juego, en `{data}/user`:

1. Abre SDL solo para enumerar los mandos, con las mismas hints que el backend SDL de Dolphin
   (`InputCommon/ControllerInterface/SDL/SDL.cpp`), y lo cierra antes de lanzar el juego.
   Nombra cada mando como Dolphin: `SDL/<n>/<nombre>`, con `n` contando los dispositivos con
   el mismo nombre.
2. `Config/GCPadNew.ini`: si no existe o no tiene `Device`, lo genera para el primer gamepad.
   Si existe, lo escribió `gatcha-force` y su mando no está conectado pero hay otro, lo
   regenera. Si lo ha editado el jugador, no lo toca.
3. `Config/Hotkeys.ini`: el atajo de salida en el mismo dispositivo (ver abajo).
4. `config.ini` de ModernGekko: `controller=` y `fullscreen` según `RECOMPLAUNCHER_MODE`.
5. Lo que decide va a stderr y a `{data}/logs/gatcha-force.log`.

Qué ficheros escribió `gatcha-force` se guarda en `Config/gatcha-force-pad.txt` con el
FNV-1a de sus asignaciones (`[sección]clave=valor`). Dolphin reescribe `GCPadNew.ini` al
arrancar y quita las secciones vacías `[GCPad2]`-`[GCPad4]` (comprobado con `diff` antes y
después de una partida), y además crea `GCPadNew.ini` y `Hotkeys.ini` vacíos (0 bytes) si no
existen. Por eso el hash ignora las secciones vacías y un fichero sin `Device` cuenta como
inexistente.

Hacía falta compilar ModernGekko con `-DMODERNGEKKO_GAMECUBE_CONTROLLERS=ON`: estaba en `OFF`
(`build/CMakeCache.txt`), y con eso su generador escribe `WiimoteNew.ini` (perfil de Wiimote).
El Makefile ya lo pasa.

Asignación (la del generador, que coincide con la decidida en el #5):

| Mando (SDL / Dolphin) | GameCube |
|---|---|
| botón de abajo, `Button A` | A |
| botón de la derecha, `Button B` | B |
| botón de la izquierda, `Button X` | X |
| botón de arriba, `Button Y` | Y |
| Start | START |
| RB, `Shoulder R` | Z |
| stick izquierdo | stick principal |
| stick derecho | stick C |
| cruceta | cruceta |
| LT / RT, `Trigger L` / `Trigger R` | L / R analógicos, y L / R digitales a partir del 90 % |
| Back + LB (mantener 1 s) | salir del juego |
| LB, Back, clic de los sticks, Guide, palas | sin asignar |

- `Button A`..`Y` son posicionales: Dolphin los hace coincidir con sur, este, oeste y norte
  (`Gamepad::Button::IsMatchingName`, `SDLGamepad.cpp`). En Xbox y en la Deck coinciden letra
  y posición. En Switch van por posición: el botón de abajo (rotulado B) es la A de GameCube.
  En PlayStation, Cruz es A y Círculo es B.
- Clic digital de L/R: `MixedTriggers` de Dolphin activa el botón cuando la entrada pasa del
  umbral `Threshold`, 90 por defecto (`ControllerEmu/ControlGroup/MixedTriggers.cpp`). El
  generador asigna `Trigger L` tanto a `Triggers/L` como a `Triggers/L-Analog`.

Prueba con un mando virtual de SDL (`SDL_AttachVirtualJoystick`) contra `pad.cpp`: cada botón
y eje sale con el control de GameCube de la tabla (salida de `--input-test` abajo), y los
casos del perfil (sin mando, primer arranque, mismo mando, mando cambiado, perfil editado a
mano, ficheros vacíos de Dolphin) dan lo descrito arriba.

### Mando conectado después de arrancar

- El mismo mando (mismo `SDL/<n>/<nombre>`) funciona sin reiniciar. Dolphin vuelve a resolver
  los dispositivos en cada alta o baja (`InputConfig::RegisterHotplugCallback`, registrado
  por `GCPad.cpp` y por `HotkeyManager.cpp`; el hilo de hotplug de SDL llama a
  `OpenAndAddDevice` en `SDL_EVENT_JOYSTICK_ADDED`). Comprobado en el código, no con un mando
  real.
- Un mando con otro nombre no se asigna hasta el siguiente arranque, que regenera el perfil si
  es de `gatcha-force`. Sin mando al arrancar y sin perfil, igual. El log lo dice.
- Sin ningún mando, el juego arranca igual: comprobado, con el aviso en el log y sin cerrarse.
- En la Deck puede cambiar el nombre según el modo (mando físico en el escritorio, mando virtual
  de Steam Input desde el modo juego). Pendiente de ver con `--input-test`.

### Salir con el mando

Los `Platform` de NoGUI que usa ModernGekko solo atienden atajos de teclado (Ctrl+Esc en X11,
`DolphinNoGUI/PlatformX11.cpp`), y nadie lee los atajos de Dolphin: solo los usa el
`HotkeyScheduler` de DolphinQt. Parche `patches/ModernGekko/0001-exit-hotkey.patch`: un hilo en
`Runtime::Run` lee el atajo `General/Exit` de `Hotkeys.ini` cada 16 ms, detrás de la misma
compuerta de foco que la entrada del juego (`Core::UpdateInputGate`), y llama a `RequestStop`
cuando lleva 1 s pulsado.

Combinación: **Back + LB mantenidos 1 s** (View + LB en la Deck y en Xbox, Share/Create + L1 en
PlayStation, − + L en Switch). Ninguno de los dos está en el perfil de GameCube, así que el
juego no los ve nunca. Guide y el botón ··· de la Deck se los queda Steam.

Prueba: con `General/Exit = 1` (una expresión de Dolphin siempre activa), el juego se cierra
solo:

```
exit hotkey held: stopping
exit=0
```

### Pantalla completa y entrada en segundo plano

- `RECOMPLAUNCHER_MODE=bigpicture` → `fullscreen=true` en `config.ini`; `desktop` → `false`.
  Sin la variable no se toca. Comprobado: `ventana: pantalla completa
  (RECOMPLAUNCHER_MODE=bigpicture)`, y `Fullscreen = True` en el `Dolphin.ini` del juego.
- Entrada en segundo plano: `MAIN_INPUT_BACKGROUND_INPUT` vale `false` por defecto
  (`Core/Config/MainSettings.cpp:518`) y ModernGekko lo pasa así
  (`background_input = false`, `include/moderngekko/runtime.hpp:45`). Con eso
  `UpdateInputGate` exige el foco de la ventana. `gatcha-force` cierra SDL antes de lanzar el
  juego, y `--input-test` no tiene ventana (SDL no filtra eventos si no hay ventanas,
  `SDL_PrivateJoystickShouldIgnoreEvent`).

### `--input-test`

```
gatcha-force --input-test [--data <dir>]
```

Lista los mandos (dispositivo de Dolphin, tipo de SDL, USB vendor:product y cómo se rotula el
botón de abajo) y, al pulsar, a qué control de GameCube va cada botón y eje según el perfil de
`{data}` o, sin `--data`, el que generaría ModernGekko (en una carpeta temporal que se borra).
Termina con Back + LB mantenidos 1 s o con Ctrl+C. Salida con el mando virtual:

```
[Virtual Test Pad] botón `Button S` (rotulado A) -> GameCube A
[Virtual Test Pad] botón `Shoulder R` -> GameCube Z
[Virtual Test Pad] botón `Back` -> sin asignar en GameCube  [combinación de salida]
[Virtual Test Pad] eje `Left Y+` -> GameCube stick principal arriba
[Virtual Test Pad] eje `Right Y-` -> GameCube stick C abajo
[Virtual Test Pad] eje `Trigger L` pulsado -> GameCube L analógico
[Virtual Test Pad] eje `Trigger L` a fondo -> GameCube L digital (clic al 90 %)
Combinación de salida reconocida: en el juego, aquí se cerraría.
```

## Controles del juego

Fuentes: **A**, prueba con la automatización de ModernGekko (`--automation-dir`, órdenes
`pad_frames` y `screenshot`), mirando las capturas; **B**, textos y texturas del propio juego
(volcado de texturas, abajo); **C**, lo que vio en pantalla quien hizo la prueba; **D**, el
comentario del #5 con capturas de un vídeo del juego. Lo demás queda pendiente de jugar.

| Botón | Qué hace | Fuente |
|---|---|---|
| START | En la pantalla de título pasa a la pantalla LOAD (tarjeta de memoria). | A |
| START | Salta el vídeo de introducción. | C |
| START | "NEXT" en la barra inferior de LOAD BOX DATA. | A (captura), B |
| Cruceta | Mueve la selección en el menú principal (de STORY a VERSUS) y en LOAD (START GAME / REPLACE MEMORY CARD). | A |
| A | Confirma: VERSUS → LOAD BOX DATA; START GAME → empieza la partida. "CONFIRM" en la barra inferior. | A, B |
| A | "press the A Button" para leer la tarjeta (LOAD BOX DATA). | A (captura), B |
| B | "BACK" en la barra inferior de LOAD BOX DATA. | A (captura), B |
| B | En combate, icono rojo junto a "NO AMMO!" y "CHARGE B". Qué hace: pendiente. | D |
| X | En menús de selección, icono con forma de riñón junto a "CPU". En combate, icono gris. Qué hace: pendiente. | D, B (atlas) |
| Stick principal | "CHOOSE" en menús de selección. En combate, pendiente. | D |
| Y, Z, L, R, stick C | Tienen icono en el atlas de botones (abajo). Qué hacen: pendiente. | B |

Etiquetas de la barra inferior que trae el juego (textura `tex1_320x160_…_8`): JOIN, CHOOSE,
CONFIRM, BACK, SELECT, CPU, RULES, NEXT, EDIT, VIEW DATA, CHANGE, HIT, NAME LIST, ERASE. Con qué
botón va cada una, salvo las vistas, está pendiente.

Observación de la Deck (0.0.2, quien hizo la prueba): en la ventana LOAD con una tarjeta nueva
solo se movía la selección arriba y abajo; A ni ningún otro botón aceptaba. En WSL, con la
automatización, A en START GAME sí acepta.

Hipótesis, sin comprobar en la Deck: la 0.0.2 no creaba `GCPadNew.ini`, así que Dolphin usaba
su perfil por defecto, que es de teclado (`GCPad::LoadDefaults`, `Core/HW/GCPadEmu.cpp`: A =
tecla `X`, B = `Z`, START = `Return`, cruceta = `T`/`G`/`F`/`H`, stick principal = flechas). Si
en el modo escritorio Steam traduce el mando a teclado (cruceta → flechas, A → Enter), la
cruceta movería el stick principal y A llegaría como START. Pendiente de repetir con la 0.0.3,
que sí crea el perfil del mando (`docs/PRUEBA-STEAMDECK.md`).

## Iconos de botones (investigación, #5 parte 2)

Fecha: 14/12/2026. Solo investigación: no hay nada implementado. Las texturas se ven con el
volcado de Dolphin y se buscan en la RAM y en el disco por su hash; nada de esto va al repo
ni a la release.

### Volcado y sustitución de texturas en ModernGekko

- El código de Dolphin está compilado (`VideoCommon/HiresTextures.cpp`, `TextureCacheBase.cpp`).
- **Volcado:** `UICommon::Init()` fuerza `Config::SetBaseOrCurrent(GFX_DUMP_TEXTURES, false)`
  y guarda (`UICommon/UICommon.cpp`). Es comportamiento de Dolphin: `DumpTextures = True` en
  `GFX.ini` se pierde al arrancar (comprobado: el fichero vuelve a `False`). Para esta
  investigación se activó con un cambio local y temporal en `dolphin_runtime.cpp`
  (`Config::SetBase(GFX_DUMP_TEXTURES, true)` tras `UICommon::Init`), que no está en el repo.
  Volcado en `{data}/user/Dump/Textures/GG4E08/`.
- **Sustitución:** `HiresTextures` no se fuerza; `HiresTextures = True` en `GFX.ini` se
  conserva, y se leen de `{data}/user/Load/Textures/GG4E08/`. No se ha visto en pantalla: la
  prueba con un atlas recoloreado no llegó a una pantalla con iconos (la partida entró en el
  prólogo de la historia). Pendiente.

Nombre de los volcados: `tex1_<ancho>x<alto>_<hash>[_<hash TLUT>]_<formato>.png`, con el
XXH64 (semilla 0) de los bytes de la textura tal como están en memoria
(`VideoCommon/TextureInfo.cpp`, `CalculateTextureName`). Con eso se localiza una textura
volcada en la RAM y en el disco sin decodificar nada.

### Dónde están

Pantalla LOAD BOX DATA (menú principal → VERSUS), con los iconos START/NEXT, B/BACK, A/CONFIRM:

| Textura | Formato | Contenido |
|---|---|---|
| `tex1_128x128_9c132320dd6c0595_eab372d2d08dd3d3_9` | C8 (paleta de 256) | Atlas de botones (abajo) |
| `tex1_320x160_81de56ed210481b0_a50fc5ff80119c90_8` | C4 | Palabras de la barra inferior (JOIN, CHOOSE, CONFIRM, BACK, CPU, NEXT…) |
| `tex1_448x264_7b3c1d5919a3af3c_fab04b1117249903_9` | C8 | Títulos y frases ya dibujados ("LOAD BOX DATA", "Insert Memory Card #…"), con el icono de la A **dibujado dentro** de "press the A Button" |
| `tex1_240x168_39f04d34e155cd8c_2504da4de17146d9_8` | C4 | Fuente (glifos sueltos) |

El atlas de botones contiene: START, A verde, B roja, X e Y (forma de riñón), L/R, cada uno
**dos veces** (alto, sin pulsar, y bajo, pulsado); el stick en dos vistas; Z (barra morada); y
las letras A, B, L/R, X, Y, Z y la palabra START en sprites aparte, que se dibujan encima del
botón.

Origen en el disco:

1. RAM volcada con la orden `read_memory` (24 MiB desde `0x80000000`) con esa pantalla
   delante. Buscando ventanas de 16384 bytes (128×128 C8) alineadas a 32 con XXH64
   `9c132320dd6c0595`: una sola, en `0x8076F120`.
2. Esos bytes, tal cual, están en las entradas **2498** (offset `0x89760`) y **2499**
   (offset `0x47140`) de `afs_data.afs`: 16384 de 16384 bytes iguales. La paleta (512 bytes,
   XXH64 `eab372d2d08dd3d3`) también, en `0xED4C0` y `0x91E80`.
3. Las dos entradas son archivos HSD sin comprimir: cabecera `file_size, data_size,
   n_reloc, n_root` = `994019, 978968, 3750, 1` y `616187, 603152, 3246, 1`, con una sola raíz
   llamada `scene_data`. Qué pantalla carga cada una: pendiente.

Sobre el resto del AFS: no tiene tabla de nombres (puntero `0`), y 1126 de las 2857 entradas
empiezan por `00 00 01 00`. Su formato, pendiente (referencia: NeoGF de Virtual World RE).

### Animación

Seis capturas seguidas de la barra inferior: los botones START, B y A se ven altos en las
capturas 1, 2, 5 y 6 y bajos en la 3 y la 4. Las dos formas son los dos sprites del atlas, así
que el pulsado es un **cambio de fotograma** entre sprites de la misma textura, no un
movimiento. No se ha confirmado en el código si el cambio lo hace la animación de la escena
HSD (cambio de UV o de TObj) o el código del menú.

Consecuencia para la parte 2: sustituir una sola textura (el atlas, y por separado las tiras
de texto que llevan iconos dentro) cubre los dos fotogramas, porque la animación solo elige
qué zona del atlas se dibuja. Como las letras son sprites aparte, para PlayStation bastaría
con redibujar las letras y los colores de las bases.

Pendiente: el HUD de combate ("NO AMMO!" con la B roja, la X gris, "CHARGE B"). No se llegó
a un combate en esta prueba.

## Release 0.0.3

`GatchaForce-0.0.3-Linux-x64.tar.xz`: 105.862.640 bytes, sha256 `a1ce109d…`, 2974 entradas
(las de la 0.0.2 más `licenses/SDL-LICENSE.txt` y `licenses/libusb-COPYING.txt`).

- Ningún nombre de dato del juego, de código generado ni de textura volcada (fuera de los
  recursos de Dolphin de `bin/Sys/Resources`).
- 0 coincidencias de sha1 con los 8 ficheros de `extracted/Gotcha-Force-USA`.
- 0 de 25 fragmentos de 64 bytes: 21 de la sección T1 de `main.dol` y 4 del atlas de botones.
- `gatcha-force` pide GLIBC 2.38 (`objdump -T`), como `moderngekko-run`; dinámicas: libc,
  libm, libstdc++, libgcc_s, libudev y libcap (`ldd`).
- Desde la tarball descomprimida: `check-system.sh` da `Todo carga`, `--input-test` arranca
  sin mandos, y el juego carga el módulo y se cierra con el atajo de salida (exit 0).

## Rendimiento en la Steam Deck (fase A, #6)

Fecha: 14/12/2026. Steam Deck LCD (`AMD Custom APU 0405`, 8 hilos), SteamOS 3.9.5, kernel
`7.2.7-valve2-2-neptune`, conectada a la corriente, TDP por defecto (`power1_cap` 15 W,
`power_dpm_force_performance_level=auto`), modo escritorio (X11, 1280x800).
Build 0.0.3 (`7a30881`): módulo compilado en el PC con el clang 23 de la release, `-O2` sin
LTO (`make deck-module`, 9:10), sha256 del `.so` `f6b4d13365e29010…`.

### Herramientas

- `make deck-sync`: `make dist`, `prepare` en `build/deck/data-$(VARIANT)` y rsync a
  `~/gatcha-force-dev` en la Deck (release sin toolchain, `game/` y `build/` del `{data}`,
  `tools/bench`). La instalación de RecompLauncher no se toca. `DECK=usuario@host` va en
  `local.mk` (sin versionar). Primera vez: 39 s (893 MB); después, solo lo que cambia.
- `make deck-run [DECK_ARGS=...] [SECONDS_LIMIT=n]`: arranca en la sesión gráfica de la Deck
  (DISPLAY y XAUTHORITY se leen de `plasmashell`, o de gamescope/steam en modo juego) y trae
  los logs a `build/deck/logs`.
- `make deck-bench BENCH_ARGS=...` → `tools/bench/bench.py` en la Deck; los resultados
  (`report.json` por ejecución) vuelven a `build/deck/bench-results/<variante>/`.
  `tools/bench/compare.py A B` compara dos ejecuciones y se niega si la carga es distinta.

La carga es el arranque sin entrada (logos, intro y pantalla de título) durante 3600
fotogramas de vídeo emulados (60 s a 59,94 Hz). El corte es por tiempo emulado (integral de
`speed`), así que todas las ejecuciones hacen el mismo trabajo. Datos:

| Dato | Fuente |
|---|---|
| Velocidad emulada (`speed`) | `--automation-dir` de ModernGekko: `status.txt` cada 200 ms; es el `PerformanceMetrics::GetSpeed()` de Dolphin (ticks de CoreTiming / tiempo real) |
| Fotogramas del juego | `frame_count` de `status.txt` (copias a XFB; funciona también con Null) |
| Tiempo por fotograma | `LogRenderTimeToFile` de Dolphin (`Logs/render_times.txt` y `vblank_times.txt`). Solo con OSD, es decir, no con Null (`PerformanceTracker::UpdateStats`) |
| CPU por núcleo y por hilo | `/proc/stat`, `/proc/<pid>/task/*/stat` |
| GPU | `gpu_busy_percent`, `pp_dpm_sclk` y hwmon de amdgpu (`power1_average`, slowPPT) |
| Perfil | `perf record -e cpu-clock:u` sobre el proceso (`--perf 30`), por hilo, biblioteca y símbolo |

Modelo: `tools/bench` de [gd-melee-workspace](https://github.com/GurekamDhillon/gd-melee-workspace)
(carpeta por ejecución, `report.json` con huella de la carga, `compare.py` que rechaza cargas
distintas). Su licencia es GPL-2.0: no se ha copiado código, solo la idea.

MangoHud (preinstalado) se descartó: con `autostart_log` solo escribe el CSV al parar el
registro (tecla o `log_duration`), no al cerrar el proceso.

### Resultados (0.0.3, sin cambios)

`speed` = tiempo emulado / tiempo real (1,0 = 60 FPS). "Límite" es `EmulationSpeed` de
Dolphin (1 = normal, 0 = sin límite, mide el margen). "Hilo CPU" es el % de un núcleo del hilo
que ejecuta el juego (`CPU-GPU thread` en un núcleo, `CPU thread` en doble núcleo).

| Ejecución | speed | p5 | t <95 % | FPS | frametime p95/p99 ms | hilo CPU | hilo vídeo | GPU ocupada media / p95 | sclk MHz | APU W |
|---|---|---|---|---|---|---|---|---|---|---|
| Vulkan 3x, límite 1 (como el jugador) | 0,748 | 0,582 | 88 % | 44,7 | 30,1 / 33,8 | 96 % | — | 25 % / 100 % | 526 | 10,4 |
| Vulkan 3x, límite 1 (repetición) | 0,748 | 0,586 | 88 % | 44,7 | 30,1 / 33,9 | 96 % | — | 24 % / 100 % | 478 | 10,5 |
| Vulkan 3x, sin límite | 0,771 | 0,575 | 90 % | 46,0 | 30,1 / 33,2 | 97 % | — | 21 % / 100 % | 461 | 10,8 |
| Vulkan 1x, sin límite | 0,830 | 0,646 | 88 % | 49,6 | 27,1 / 29,7 | 98 % | — | 11 % / 69 % | 358 | 8,0 |
| Null, sin límite | 0,860 | 0,692 | 88 % | 51,4 | — | 98 % | — | 1 % | 207 | 7,8 |
| Vulkan 3x, sin límite, doble núcleo | 0,871 | 0,686 | 85 % | 52,1 | 26,2 / 29,6 | 97 % | 43 % | 29 % / 100 % | 475 | 12,2 |

Repetibilidad: tres ejecuciones de "Vulkan 3x, límite 1" (una con `perf`) dan 0,748, 0,748 y
0,749. El juego genera 59,6-59,8 fotogramas por segundo emulado en esta carga: a velocidad
real serían 60 FPS. Los 44,7 FPS cuadran con los ~40 que se vieron en el título de la ventana
(comentario del 14/12 en #6).

Perfil (`perf`, 30 s, % de todas las muestras del proceso):

| | Vulkan 3x límite 1 | Null sin límite | Vulkan 3x doble núcleo |
|---|---|---|---|
| Módulo recompilado (`gGG4E08_recomp.so`) | 65,3 % | 67,2 % | 48,2 % (hilo CPU) |
| … de ello, `loop_80206350` | 27,4 % | 30,1 % | 22,0 % |
| `moderngekko-run` en el hilo del juego | 23,5 % | 23,9 % | 15,7 % (hilo CPU) + 28,7 % (hilo vídeo) |
| Driver Vulkan (`libvulkan_radeon.so`) | 2,1 % | — | 1,2 % |

En `moderngekko-run` destacan `StaticRecompCore::Run()` (5,5 %), `Mixer::MixerFifo::Mix`
(2,5-3,4 %) y `ModManager::Dispatch` (2 %, sin ningún mod cargado). En doble núcleo, el hilo
de vídeo pasa casi todo el tiempo en `Fifo::FifoManager::RunGpuLoop` y
`CommandProcessor::SetCPStatusFromGPU` (9 % cada uno), es decir, esperando trabajo.

Cuadre con el contador del runtime: `cycles=29218525532` / 486 MHz = 60,1 s, lo mismo que el
tiempo emulado medido. Todo el tiempo emulado lo carga el código nativo: no hay idle skipping
(la duda que quedaba abierta en "Velocidad de la CPU emulada").

### `loop_80206350`: el bucle ocioso del Dolphin OS

C generado por DolRecomp (regenerado aparte, no se guarda):

```
// 80206350: lwz     r0, -20760(r13)
// 80206354: cmplwi  r0, 0x0000
// 80206358: bc    12, 2, 0x80206350
```

Espera activa a que una variable global deje de ser 0. Está dentro de la función que en
`0x80206344`-`0x80206370` hace `bl 0x80200C7C` con `r3 = r31+1840`, `bl 0x802037C8`, el bucle,
`bl 0x802037B4`, otra comprobación de la variable y `bl 0x80200E74`. Antes guarda en
`720(r6)`, `732(r6)`, `736(r6)` y `740(r6)` y pone en la variable el bit `1 << (31 - 720(r6))`.
Es `SelectThread` del Dolphin OS: en la decompilación de Melee
(`libs/dolphin/src/dolphin/os/OSThread.c` de doldecomp/melee, líneas 392-399) el código es
`OSSetCurrentContext(&IdleContext); do { OSEnableInterrupts(); while (RunQueueBits == 0); OSDisableInterrupts(); } while (RunQueueBits == 0); OSClearContext(&IdleContext);`,
y en `OSThread.h` `priority` está en `0x2D0` (720), `queue` en `0x2DC` (732) y `link` en
`0x2E0` (736). La variable es `RunQueueBits`, y la de `-20756(r13)` es `RunQueueHint`.

Es decir: cuando ningún hilo del juego está listo, la CPU emulada espera a una interrupción
dando vueltas. Dolphin con JIT detecta este patrón y salta al siguiente evento. Aquí se ejecuta
de verdad: 3 ciclos por vuelta, con un `mem_read32` y la salida al dispatcher cada
`DOLRECOMP_C_LOOP_CYCLE_BUDGET` ciclos.

ModernGekko ya trae el mecanismo para saltarlo: el ajuste por juego `[Core] StaticRecompIdlePC`
(`StaticRecompCore_Run.cpp:184-187` llama a `CoreTiming::Idle()` si el dispatcher vuelve a esa
dirección; lo usa `Data/Sys/GameSettings/0000000100000002.ini`, el menú de Wii). Prueba de
diagnóstico, con `GameSettings/GG4E08.ini` = `[Core] StaticRecompIdlePC = 0x80206350` solo en
la carpeta de usuario del benchmark (después se borró):

| Ejecución | speed | p5 | t <95 % | FPS | frametime p95/p99 ms | hilo CPU | GPU ocupada media |
|---|---|---|---|---|---|---|---|
| Vulkan 3x, límite 1 | 0,748 → **0,968** | 0,582 → 0,778 | 88 % → 17 % | 44,7 → **57,7** | 30,1/33,8 → 23,2/27,3 | 96 % → 85 % | 25 % → 38 % |
| Null, sin límite | 0,860 → **1,431** | 0,692 → 1,003 | 88 % → 4 % | 51,4 → 84,0 | — | 98 % → 97 % | — |

Con el salto, `loop_80206350` desaparece del perfil.

### Conclusión

1. **El cuello de botella es la CPU, no la GPU.** En todas las configuraciones el hilo del juego
   va al 96-98 % de un núcleo, y el proceso usa ~1,06 núcleos de 8. La GPU está ocupada de
   media un 21-25 % a 3x, con el reloj en 460-530 MHz de 1600. Bajar a 1x solo sube la
   velocidad de 0,771 a 0,830, y quitar el render del todo (Null) a 0,860.
2. **Dentro de la CPU, la mayor parte no es trabajo del juego**: el 27-30 % de todo el tiempo es
   el bucle ocioso del Dolphin OS, que la recompilación estática ejecuta en vez de saltarlo. Del
   resto, ~37 % es código del juego (incluido el SDK) y ~24 % es el núcleo de Dolphin
   (dispatcher de StaticRecomp, mezclador de audio, emulación de GX en el mismo hilo).
3. **Saltar el bucle ocioso lleva la emulación a velocidad real en CPU** (Null: 1,43, p5 1,00).
   Con Vulkan 3x queda en 0,968 (p5 0,778): lo que falta es el render emulado en el mismo hilo
   (Dolphin en un solo núcleo; el doble núcleo dio +13 % en la base) y algo de GPU (picos al
   100 %). Es la primera candidata de la fase B, junto con el doble núcleo y la resolución.
4. En esta carga, el salto del bucle ocioso y los ajustes de la fase B apuntan a 60 FPS sin
   cambiar de runtime: la CPU ya tiene margen (Null 1,43). Antes de decidir la fase C hay
   que medir el combate, que no se alcanza sin entrada.

## Rendimiento en la Steam Deck (fase B, #6)

Misma Deck y mismas condiciones que en la fase A (LCD, conectada a la corriente, TDP por
defecto, modo escritorio, 1280x800). Benchmark `tools/bench/bench.py` (versión 2), resultados en
`build/deck/bench-results/<variante>/` (fuera del repo). Velocidad 1,0 = 60 FPS.

### 1. Salto del bucle ocioso (`StaticRecompIdlePC`)

En la release desde esta rama: `packaging/GameSettings/GG4E08.ini` →
`bin/Sys/GameSettings/GG4E08.ini` con `[Core] StaticRecompIdlePC = 0x80206350`.

**Comprobación estática:**
- Nada salta a `0x80206350` desde fuera de `SelectThread`.
- No hay punteros a esa dirección en el DOL.
- No está en la lista de código automodificable.
- Con el JIT, Dolphin trata ese bucle igual: `PPCAnalyzer::IsBusyWaitLoop`
  (`PPCAnalyst.cpp:572`).

**Comprobación dinámica:** cuatro ejecuciones de 120 s a 1x con capturas y audio
(`comp-base-1/2`, `comp-idle-1/2`), comparadas con `tools/bench/behavior.py`.

| Medida | Sin salto | Con salto |
|---|---|---|
| Interrupciones nativas por fotograma (`native_exc`) | 21,2 | 21,2 |
| Ganchos de framebuffer por fotograma | 1,000 | 1,000 |
| Ciclos cobrados / ciclos emulados | 1,00 | 0,21 (el 79 % era espera) |
| Audio: desfase por ventanas de 5 s | 0 ms | 0 ms en todas; r ≥ 0,982 contra sin salto (1,000 entre ejecuciones iguales) |
| Pantallas (firma 64x48, mediana de diferencia) | 2,7-3,6 entre ejecuciones iguales | 2,7-3,6 contra sin salto |

Mismas pantallas, misma duración y mismo número de fotogramas. Con el fichero de la release,
sin forzar nada: velocidad 0,969 y 0,986 (Vulkan 3x, arranque de 60 s).

### 2. Doble núcleo de Dolphin

Con el salto, Vulkan 3x, arranque: 0,992-0,993 (p5 0,95-0,98), 59,4 FPS.

**Efectos secundarios:**
- Audio idéntico al de un núcleo (r = 1,000).
- Contadores iguales, salvo las ráfagas de la FIFO de GX (×0,52, esperado: las consume el
  hilo de vídeo).
- Nueve ejecuciones sin cuelgues.

No se ha cambiado la release: `CPUThread` sigue por defecto en un núcleo.

### 3. Resolución interna

| Resolución | Un núcleo | Doble núcleo |
|---|---|---|
| 1x (640x528) | ~0,97 | 0,995-0,996 |
| 2x (1280x1056) | ~0,97 | 0,994-0,995 |
| 3x (1920x1080, el valor por defecto) | ~0,97 | 0,992-0,993 |

La resolución apenas importa: la GPU no es el límite. Las capturas de las tres están tomadas
(`shots-*`), pero sin comparar.

**Tirón fijo** en los fotogramas 592, 594 y 774 de la intro (hacia los 10 y 13 s), en todas
las configuraciones y también en la 0.0.3 sin tocar: VBlank máximo de ~52 ms. Probablemente es
una carga del propio juego. Sin investigar.

### 4. Combate

**Escenarios:**
- **Combate** (`combate1.sav`): estado guardado en el menú de pausa de un combate de Story
  jugado en la Deck, con el guion `tools/bench/scenarios/combate.txt` (START para reanudar,
  stick en círculo, A, B y stick C). 60 s.
- **Demo:** la "simulación de batalla" que el juego pone tras dejar el menú quieto, desde
  `demo1.sav` (fotograma 5400), sin entrada. 30 s.

Los estados se quedan en la Deck (`~/gatcha-force-dev/states`) y `.gitignore` los excluye.

Velocidad media, Vulkan 3x:

| Escenario | 0.0.3 base | Un núcleo + salto | Doble núcleo + salto |
|---|---|---|---|
| Combate | 0,629 (37,8 FPS) | 0,954 y 0,938 | 0,999 (60 FPS) y 0,978 |
| Demo | 0,488 (29 FPS) | 0,624 y 0,666 | 0,679 y 0,678 (~41 FPS) |
| Demo larga desde el arranque (130 s) | 0,601 | 0,811 | 0,823 y 0,877 |

**Los dos escenarios difieren mucho:** la demo es bastante más pesada que el combate jugado. En
la demo con doble núcleo, el hilo del juego va al 96 % y la GPU sigue lejos del límite.

En los dos, el juego hace unas 60 copias de XFB por segundo emulado
(`game_fps_per_emulated_s` 60,2-60,8).

**El combate se dibuja a 60, no a 30.** Prueba: volcado de cada fotograma
(`--dump-frames --frames 300`, 640x528, doble núcleo) y firma 64x48 en gris de cada imagen
(`frames-combate-2`, `frames-demo-2`).

| Escenario | Fotogramas | Idénticos al anterior | Rachas de repetición |
|---|---|---|---|
| Combate | 306 | 1 | 304 de 1, 1 de 2 |
| Demo | 311 | 0 | 311 de 1 |

Un juego a 30 internos daría la mitad de los fotogramas idénticos al anterior, alternando. Aquí
cada fotograma es distinto. Por eso, a 40 FPS en el contador de la ventana el combate va a
40/60 = 0,67 de velocidad: todo a cámara lenta, con 40 imágenes distintas por segundo y un
ritmo irregular (p5 por debajo de la media). Eso explica que se sienta peor que unos 40 FPS
normales. No son 20 imágenes por segundo.

### 5. Opciones de compilación del módulo

Compiladas con el clang 23 de la release (`GATCHA_EXTRA_CFLAGS`, `GATCHA_LTO`). Medidas con el
salto, Vulkan 3x:

| Variante | Compilar | Demo doble núcleo | Combate doble núcleo | Demo un núcleo |
|---|---|---|---|---|
| Base (`-O2`) | — | 0,679 y 0,678 | 0,999 y 0,978 | 0,624 y 0,666 |
| `-O3` | 543 s | 0,687 y 0,686 | 0,977 | 0,605 |
| `-O3 -march=znver2` + ThinLTO | — | 0,680 y 0,679 | 0,944 | 0,614 |

`-march=znver2` solo y ThinLTO solo (555 s y 663 s de compilación) no se midieron: la tanda se
recortó tras el cambio de dirección hacia el runtime nativo.

**Sin ganancia por encima del ruido entre ejecuciones.** El código traducido no mejora con
opciones del compilador; lo que pesa es su forma (sección 10 de `docs/RUNTIME-NATIVO.md`).

### 6. Perfil

`perf record -e cpu-clock:u`, Vulkan 3x, con el salto, base:

| Escenario | Doble núcleo | Hilo del juego: módulo | Hilo del juego: Dolphin | Hilo de vídeo |
|---|---|---|---|---|
| Combate | sí | 39,15 % | 17,98 % | 33,18 % |
| Demo | sí | 41,02 % | 17,27 % | 33,92 % |
| Combate | no | 58,68 % | 27,96 % | — |
| Demo | no | 60,66 % | 27,40 % | — |

Dolphin dentro del hilo del juego (demo, doble núcleo):

| Función | % |
|---|---|
| `StaticRecompCore::Run` | 7,5 |
| `ModManager::Dispatch` | 1,06 |
| `GatherPipeBursted` | 0,99 |
| `HookExternalWrite` | 0,89 |
| `GPFifo::Write32` | 0,58 |
| `HandlesAddress` | 0,54 |
| `IsHostCallAddress` | 0,48 |
| `RunGpu` | 0,4 |

El hilo de vídeo pasa la mayor parte del tiempo esperando: `SetCPStatusFromGPU` 11 % y
`RunGpuLoop` 11 %.

**Perfil por líneas del módulo** (variante `o2g`: `-O2 -gline-tables-only`, mismo código que la
base). Medida de la variante: combate 0,997, demo 0,666.

Método:
1. En la Deck, `perf script -F ip,dso --comm "CPU thread"`: solo muestras del módulo en el hilo
   del juego.
2. En el PC, IP → dirección virtual del `.so` (base del `MMAP2` del propio `perf.data`).
3. `addr2line -e gGG4E08_recomp.so` → línea del C generado.
4. Línea → dirección PowerPC con el comentario `// 80xxxxxx:` anterior. El C se regeneró con
   DolRecomp a partir del mismo DOL; `prepare` borra el suyo al terminar.

Las muestras del módulo, por tipo de código:

| | Combate (15 060 muestras) | Demo (13 718) |
|---|---|---|
| Instrucciones traducidas + `switch` de despacho dentro del chunk | 51,7 % | 48,8 % |
| Acceso a memoria (`get_ram_ptr`, reservas, diario de escrituras; `cpu.h:170-300`) | 21,6 % | 20,9 % |
| Inversión de bytes big-endian (`types.h`) | 9,9 % | 10,6 % |
| Semántica de coma flotante (`cpu_interpreter_float.c`) | 6,4 % | 8,6 % |
| Despacho entre chunks (`generated.h`, `module_export.c`) | 5,7 % | 6,2 % |
| Comprobación de FP perezosa (`cpu.h:400`) | 1,9 % | 1,8 % |
| Resto de `cpu.h` y `cpu.c` | 2,8 % | 3,1 % |

Dentro de la primera fila, el `switch` (saltar a la etiqueta de la dirección en cada entrada al
chunk) es el 10,8 % y el 10,5 %. La línea más caliente de todo el módulo es `cpu.h:188`, la
comprobación de que la dirección cae en la RAM, con el 9 % en el combate. Antes comprueba la
memoria del Wii (`exram`), que en GameCube es nula.

Las instrucciones traducidas, por zona del DOL (en % de las muestras del módulo):

| Zona | Combate | Demo |
|---|---|---|
| HSD (8023D000-8025B000) | 12,8 % | 12,2 % |
| Juego (< 801FF000) | 7,4 % | 9,1 % |
| SDK sin GX | 7,0 % | 5,3 % |
| Biblioteca GX (80223D00-8022C2A0) | 5,2 % | 4,7 % |
| CRI y resto (≥ 8025B000) | 2,7 % | 1,9 % |

Ninguna función se lleva más del 1,8 %. Las primeras:
- `SelectThread` (1,74 % en el combate);
- `HSD_MObjSetup`, `HSD_SetupTevStage`, `HSD_SetupChannel`, `HSD_SetupPEMode` y
  `HSD_TObjAssignResources` (0,3-0,6 % cada una);
- 8024B7CC, la función de HSD que escribe la FIFO de GX directamente (0,72 % en la demo).

Matrices (`PSMTX*`/`PSVEC*`, 8020AEFC-8020BAB8): 1,2 % en el combate y 1,6 % en la demo.

**Conclusión del perfil:**
- Sustituir funciones del SDK por versiones nativas, al estilo de Melee Unlocked, ganaría poco
  en tiempo: todo el SDK sin GX es el 5-7 % y las matrices el 1-2 %. Melee Unlocked tampoco
  sustituye matemáticas, `memcpy` ni GX (`port/recomp/hle_list.txt`: solo E/S y sistema).
- Lo que pesa es la forma del código traducido. Acceso a memoria, inversión de bytes,
  coma flotante y despacho suman el 46-50 % del tiempo del módulo, más el 10-11 % del `switch`.
- Esa parte es del módulo (DolRecomp y las cabeceras de `GXRuntime`), no del runtime, así que
  se mejora igual con ModernGekko que con el runtime nativo (`docs/RUNTIME-NATIVO.md`,
  sección 10).

### Conclusión de la fase B

- **El salto del bucle ocioso va en la release.**
- **El doble núcleo da el resto en la intro y en el combate jugado,** sin efectos secundarios
  medidos.
- **La demo de batalla se queda en ~0,68:** el límite es el hilo del juego, con un 30 % de
  Dolphin y un 70 % de código traducido.
- Ni la resolución ni las opciones de compilación lo mueven.
- No se optimiza más ModernGekko: el proyecto pasa al runtime nativo (`docs/RUNTIME-NATIVO.md`).

## Rendimiento en la Steam Deck: hito 0 (#6)

Mejoras en el código que genera DolRecomp, con ModernGekko. Diseño, opciones descartadas y
estimaciones: `docs/RUNTIME-NATIVO.md`, sección 16. Medido el 15-12-2026, en las mismas
condiciones que la fase B (LCD, conectada a la corriente, TDP por defecto, modo escritorio).
Resultados en `build/deck/bench-results/{base,mem,h0}/*-h0-*`; guiones en
`build/deck/hito0-*.sh` (fuera del repo).

### Variantes

| Variante | Qué lleva | `prepare` en el PC (16 hilos) |
|---|---|---|
| `base` | El módulo de la fase B (sin parches del hito 0) | — (ya estaba) |
| `mem` | Cabecera `cpu.h` sin la comprobación de MEM2 y sin el diario de escrituras (`GATCHA_DIRECT_CALLS=0`) | 128 s |
| `h0` | `mem` + llamadas directas entre chunks: lo que hace ahora `prepare` por defecto | 146 s |

Las tres con el clang 23 de la release, `-O2`, y el mismo `cflags` salvo
`-DDOLRECOMP_NO_MEM_WRITE_JOURNAL` (`build.ninja` de cada `{data}`).

### La referencia de la fase B no se reproduce

Mismo módulo (`data-base`), mismo estado y mismos argumentos que la referencia (demo 0,679 y
0,678):

| Sesión | Velocidad | CPU del proceso por núcleo | Hilo del juego |
|---|---|---|---|
| Fase B (`20261215T003328Z-demo-dualon-1`) | 0,679 | 33-61 % en los 8 | 96,6 % |
| Hito 0 (`20261215T023634Z-h0-demo-1`) | 0,798 | 10-49 % | 97,2 % |

En la fase B, los núcleos que no usa el juego iban muy cargados: había otra carga en la Deck
(sin identificar). Todas las comparaciones del hito 0 son contra la base medida en la misma
sesión.

### Velocidad

Doble núcleo, Vulkan 3x, con el salto del bucle ocioso. Demo: `demo1.sav`, 1800 fotogramas.
Combate: `combate1.sav` + `tools/bench/scenarios/combate.txt`, 3600 fotogramas.

| Escenario | `base` | `mem` | `h0` |
|---|---|---|---|
| Demo, sin límite (`--speed-limit 0`) | 0,798 y 0,802 | 0,951 y 0,957 | **1,219 y 1,227** (p5 0,89 y 1,07) |
| Demo, con límite | 0,798 y 0,801 (p5 0,66 y 0,67) | 0,950 y 0,942 (p5 0,78 y 0,80) | **0,998 y 0,997** (p5 0,96 y 0,92) |
| Combate, con límite | 1,000 y 0,999 (p5 0,96 y 0,95) | 1,000 y 1,001 (p5 0,99) | **1,000 y 1,000** (p5 0,998) |
| Hilo del juego en el combate | 97 % | 68 % | 57-60 % |
| Demo, un núcleo (`--dual-core off`, como la release), con límite | 0,683 | — | **0,983** (p5 0,88) |
| Arranque 120 s, 640x528, con capturas y audio | 0,887 | — | 1,000 y 1,000 |

Respecto a la base, `mem` multiplica la velocidad de la demo sin límite por 1,19 y `h0` por
1,53. Con límite, la demo de batalla pasa de ~48 a ~60 FPS, y con un solo núcleo de ~41 a ~59.

### Por qué la opción de memoria da tanto

`size -A` y `objdump -d` de los dos módulos:
- `.text`: 66 985 459 bytes (`base`) frente a 49 005 619 (`mem`), un 27 % menos.
- En `func_8025D5E0`: 57 241 instrucciones y 1258 llamadas indirectas en `base`, frente a
  53 359 y 884 en `mem`.

Cada store llamaba por puntero al diario (`g_mem_write_journal`), aunque estuviera vacío. Para
el compilador era una llamada a una función desconocida que podía leer y escribir `CPUState`.

### Comportamiento

`tools/bench/behavior.py`, capturas cada 0,5 s (`--trace 0.5`) y volcado de audio, 640x528,
doble núcleo:

| Comparación | Pantallas (media / p50) | Audio | Contadores por fotograma |
|---|---|---|---|
| Arranque, base contra base (`comp-dual-1/2` de la fase B) | 8,78 / 3,11 | 0 ms, r = 1,000 | iguales |
| Arranque, `h0` contra `h0` | 11,21 / 4,35 | 0 ms, r = 1,000 | iguales |
| Arranque, base contra `h0` | 9,29 / 2,87; 9,32 / 3,03 | 0 ms, r ≥ 0,998 | iguales; `native` ×0,29 |
| Demo, base contra base | 9,10 / 5,76 | 0 ms, r = 1,000 | iguales |
| Demo, `h0` contra `h0` | 12,56 / 6,73 | 0 ms, r = 1,000 | ±1 % |
| Demo, base contra `h0` | 14,06 / 8,88; 15,36 / 9,58 | 0 ms, r = 1,000 | iguales; `native` ×0,26 |

`smc_failed=0` y `fallback=0` en todas las ejecuciones. Así, la llamada directa nunca se ha
saltado un chunk que el chasis habría mandado al intérprete. Ciclos emulados (`cycles`),
interrupciones (`native_exc`) y ganchos (`hook_fb`) por fotograma son iguales. En la demo, los
cortes de escena siguen la misma secuencia, con desfases que caben en la separación entre
capturas (la base va a 0,8 y captura cada ~24 fotogramas; `h0`, cada ~30).

### Conclusión del hito 0

- Los dos parches van en `prepare` por defecto: `patches/DolRecomp/0001-c-direct-calls.patch` y
  `patches/DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch`.
- Con ModernGekko, la demo de batalla, el caso más pesado medido, llega a 60 FPS con límite,
  con doble núcleo y casi con uno solo, y tiene margen sin límite (1,22).
- Sin cambios de comportamiento medibles.
- Van en la release 0.0.4, con el doble núcleo por defecto.

### Prueba jugada de la candidata a 0.0.4

Build: los dos parches, el salto del bucle ocioso y el doble núcleo, que ahora va por defecto
(`CPUThread = True` en `packaging/GameSettings/GG4E08.ini`). El módulo es idéntico byte a byte
al `h0` medido. Partidas en la Deck lanzadas con `tools/deck/deck.sh run`.

**Build normal** (`data-prueba`): dos combates sin tirones, y guardar y volver al menú funcionan.
Al cerrar: `smc_failed=0` y `fallback=0`.

**Build de depuración** (`data-smc`): `GATCHA_SMC_WATCH=1 gatcha-force --prepare` compila en el
módulo `src/module/smc_watch.c` con el diario de escrituras. El vigilante avisa de cualquier
store de la CPU del juego que caiga dentro de las secciones de código de `main.dol`
(0x80003100-0x802B0160, según la cabecera DOL). Sirve para comprobar que las llamadas directas
entre chunks, que se saltan la verificación por hash del despachador, son seguras.
- En una partida con combate, guardado y vuelta al menú, todos los avisos caen en **una sola
  dirección, 0x801FF4BC, 31 escrituras en total** (`build/deck/logs/run-smc-20261215-210248.log`).
  Al cerrar: `smc_failed=0` y `fallback=0`.
- Las hace la rutina de arranque del OS que instala los vectores de excepción, en 0x801FF17C.
  Por cómo está hecha parece `__OSInitExceptions`, aunque no aparece en el mapa del SDK
  (`tools/sdkmap/align.py`). Leído en el DOL:
  - lee la instrucción original con `lwz r25,0(r30)` en 0x801FF1A0, con r30 = 0x801FF4BC;
  - para cada excepción escribe `r25 | n` con `or r0,r25,r20` y `stw r0,0(r30)`
    (0x801FF288-0x801FF28C) y copia la plantilla a memoria baja;
  - al terminar deja la instrucción original con `stw r25,0(r30)` en 0x801FF3D8.
  El código queda como en el disco, y la verificación por hash del despachador tampoco ve
  cambios.
- El vigilante no ve las escrituras que no hace la CPU del juego (DMA del DVD, de ARAM y de la
  GPU). Esas las sigue cubriendo el hash del despachador en los chunks que despacha.

**Tirón pequeño en el menú inicial de la intro.** Es el mismo tirón fijo de la fase B
(sección 3, "Resolución interna"), pero ahora más corto:

| Arranque, doble núcleo, 640x528 con traza | Fotogramas del VBlank máximo | VBlank máximo |
|---|---|---|
| Base (`comp-dual-1`, fase B) | 611 (10,2 s) y 792-793 (13,2 s) | 51,5-53,5 ms |
| `h0` (`h0-comp-arranque`, dos ejecuciones) | 601 (10,0 s) y 793 (13,2 s) | 27,4-31,4 ms |

La partida jugada no llevaba traza, así que el tirón que se ve allí no está medido. Se atribuye
a este por el sitio en que aparece. Sigue sin investigar; probablemente es una carga del propio
juego.

**Aparte:**
- Los vídeos van a tirones ([#7](https://github.com/Crosus97/gatcha-force/issues/7)).
- El atajo View + LB no cierra el juego ([#5](https://github.com/Crosus97/gatcha-force/issues/5)).
  Las dos partidas se cerraron por SSH con SIGINT.

## Vídeos Sofdec ([#7](https://github.com/Crosus97/gatcha-force/issues/7))

Fecha: 15/12/2026 y 20/12/2026. Rama `fix/videos-sofdec`. Herramientas en `tools/sofdec/`,
`tools/sdkmap/cri.py` y `make sofdec-tools`. Lo que extraen (vídeo elemental `.m1v`,
fotogramas) va a `build/sofdec/`, fuera del repo.

### Inventario

`python3 -I tools/sofdec/sfd_info.py "iso/Gotcha Force (USA).iso"`. Recorre las entradas de
los dos AFS y se queda con las que empiezan por un pack MPEG-PS (`00 00 01 BA`).

- En `afs_data.afs` no hay ninguna.
- En `poq_adx_usa.afs` hay dos, sus dos últimas entradas.
- Tampoco hay vídeos en el hueco del disco fuera del FST (0x003D9960-0x26B49800): no hay
  ningún pack alineado a 0x800 en ese rango. En toda la ISO, la cadena `SofdecStream` solo
  aparece tres veces: una en el DOL y una en cada vídeo.

El DOL nombra los dos ficheros: `sfd/op.sfd` y `sfd/ed.sfd` (`strings main.dol`). No hay más
vídeos prerenderizados en el juego.

| | Opening | Ending |
|---|---|---|
| Entrada de `poq_adx_usa.afs` | 2114 (offset 0xE5BE800, 113.735.680 bytes) | 2113 (offset 0xAB1A000, 61.491.200 bytes) |
| Nombre en la cabecera `SofdecStream` (stream 0xBF) | `op_usa.sfd`, `200309292223` | `ed.sfd`, `200310062041` |
| Contenedor | MPEG-1 PS: 55.534 packs, ninguno de MPEG-2 | MPEG-1 PS: 30.024 packs, ninguno de MPEG-2 |
| Vídeo | MPEG-1 (ninguna extensión `00 00 01 B5`), 640x448, aspecto 12, 29,97 fps | Igual |
| Bitrate | 10.469.200 bps en la cabecera; 107.982.123 bytes de vídeo en 82,5 s | Variable (`0x3FFFF`); 58.085.875 bytes en 46,7 s |
| Imágenes | 2473: 234 I, 649 P y 1590 B; 4 secuencias y 234 GOP; una sola slice por imagen | 1400: 121 I, 356 P y 923 B; 1 secuencia y 121 GOP |
| PTS del vídeo | 0-82,483 s | 0-46,681 s |
| Audio (stream 0xC0) | ADX tipo 3, bloques de 18 bytes, 4 bits, estéreo, 44.100 Hz, 3.618.349 muestras (82,05 s), `(c)CRI` | ADX igual, 2.214.476 muestras (50,21 s) |

El juego va a 59,94 Hz y los vídeos a 29,97 fps: cada imagen del vídeo dura dos retrazos.

La cabecera de sistema (`00 00 01 BB`) de los dos declara `video_bound = 0` (byte `0x20`) y
`audio_bound = 1`, aunque hay un stream de vídeo. Un demultiplexor que se fíe de ella cree
que no hay vídeo (le pasa a pl_mpeg, que tiene `plm_probe` para estos casos).

### El MPEG-1 de CRI: `IDCPREC = 3`

Cada secuencia lleva datos de usuario (`00 00 01 B2`) con bloques de etiqueta de 8 bytes y
valores de 8 dígitos ASCII:
`TMPGEXS 00000028 | IDCPREC 00000008 00000003 | TMPGEXE 00000000`. Además, cada imagen lleva
otros datos de usuario: `<SUDPS_><000004>00AN`. Las dos cadenas están en el DOL: `IDCPREC` la
carga la función `802822B0` (con `STCCODE`), en la zona de MPV, y `<SUDPS_>` la carga
`8027B098`, en la de SUD (más abajo).

**`IDCPREC = 3` es la precisión del coeficiente DC de los bloques intra: 8 + 3 = 11 bits,** como
`intra_dc_precision` de MPEG-2. MPEG-1 estándar solo tiene 8 bits.

Prueba, con pl_mpeg (`third_party/pl_mpeg`, MIT, commit `c871f2b`):
- **Sin parche:** todas las imágenes salen como basura, incluida la primera, que es intra.
  Se decodifican 2462 de las 2473 imágenes del opening y 1396 de las 1400 del ending.
- **Con `patches/pl_mpeg/0001-intra-dc-precision.patch`:**
  - el predictor del DC empieza en `128 << 3`;
  - el multiplicador del DC pasa a ser `8 >> 3`;
  - las tablas de tamaño del DC llegan hasta 11, como en MPEG-2.

  Salen las 2473 y las 1400 imágenes, con imagen correcta (vistas a mano: los fotogramas 0,
  450 y 2000 del opening y el 700 del ending).

```
make sofdec-tools
python3 -I tools/sofdec/sfd_info.py "iso/Gotcha Force (USA).iso" --es build/sofdec/es
build/sofdec/sfddec build/sofdec/es/poq_adx_usa-2114.m1v --out build/sofdec/frames 0 450 2000
python3 -I tools/sofdec/ppm2png.py build/sofdec/frames/*.ppm
```

`sfddec` lee el `IDCPREC` del propio flujo; con `--idcprec 0` reproduce el fallo.

**Segundo fallo de pl_mpeg: las cabeceras de secuencia repetidas.** El opening tiene cuatro
secuencias (empiezan en las imágenes 0, 1302, 1545 y 2262) y cada una trae sus matrices de
cuantificación. Las secuencias 1, 3 y 4 llevan matrices diminutas (intra de 1 a 8, no intra
todo a 1), que van con el DC de 11 bits. La 2 lleva la intra plana a 32 y la no intra por
defecto. pl_mpeg solo lee la primera cabecera (`plm_video_has_header`); luego busca códigos de
imagen y se salta las demás. Por eso, en la secuencia 2 usaba las matrices de la 1 y los AC
salían unas 32 veces más pequeños: imágenes pixeladas de la 1302 a la 1544.
`patches/pl_mpeg/0002-sequence-header-matrices.patch` recarga las matrices en cada cabecera
de secuencia.

**Comparación con lo que dibuja el juego** (`op-frames`, más abajo): 4842 fotogramas
volcados por ModernGekko, firmas de 32x24 en gris con el ffmpeg de la Deck, emparejadas con
las de `sfddec --sig` (`tools/sofdec/match_dump.py`). Correlación del fotograma del juego con
la imagen del vídeo que le corresponde:

| Secuencia (imágenes) | Fotogramas | Solo 0001: r media / mínima | 0001 + 0002: r media / mínima |
|---|---|---|---|
| 1 (0-1301) | 2443 | 0,9998 / 0,950 | 0,9998 / 0,950 |
| 2 (1302-1544) | 482 / 486 | 0,9943 / 0,953 | **0,9998 / 0,997** |
| 3 (1545-2261) | 1337 | 0,9997 / 0,995 | 0,9997 / 0,995 |
| 4 (2262-2472) | 409 | 1,0000 / 0,994 | 1,0000 / 0,994 |

Comprobado también a ojo: la imagen 1500 que dibuja el juego (`framedump_2995.png`) sale
limpia, igual que la de pl_mpeg con los dos parches. Con el parche 0001 solo, salía pixelada.
Es una comparación a resolución de firma, no bit a bit: la IDCT de pl_mpeg no es la de CRI.

**Coste nativo** (PC de desarrollo, Ryzen 7 5800X3D en WSL2, `cc -O2`): 3,0-3,2 ms por
fotograma sin la conversión a RGB, y 1,2-1,5 ms más con `plm_frame_to_rgb`. A 29,97 fps son
unos 90-100 ms por segundo, es decir, el 9-10 % de un núcleo. En la Deck, sin medir.

### Librerías de CRI en el DOL

`python3 -I tools/sdkmap/cri.py extracted/Gotcha-Force-USA/sys/main.dol`: cadenas de versión y
qué función o puntero las referencia. Las librerías de CRI se enlazan seguidas, y la función
que carga la cadena de versión (la que registra la versión) cae dentro de su librería:

| Librería | Versión | La referencia |
|---|---|---|
| ADXT | 8.57 | Puntero en 802B52C8 |
| SKG | 0.61 | 802685B0 |
| ADXGC / ADXGCSDK | 1.21 / 05Sep2002 | Puntero en 802B63CC / 80271264 |
| ADXF | 7.01 | Puntero en 802B64C8 |
| CVFS | 2.33 | 80273FD4, 8027476C |
| GCCI | 1.09 | 80274C34 … 802756FC |
| LSC, SJ | 2.10, 6.10 | Puntero en 802B7970; SJ sin referencia directa |
| SVM | 1.51 | 8027811C |
| MFCI | 1.04 | 80278BD8, 8027904C |
| AXRNA | 1.02 | 8027A064, 8027A334 |
| **SUD** (datos de usuario de Sofdec) | 0.02 | 8027B200 |
| **SFX** | 1.22 | 8027B5B4, 8027B83C |
| **DCT** | 1.803 | Sin referencia directa (cadena en 802B8610) |
| **MPS** (demultiplexor del program stream) | 1.669 | 8027E06C |
| **MPV** (decodificador MPEG-1) | 1.840 | 80284048 |
| **SFH** | 1.12 | 802A9244 |
| **MWSFD** (reproductor) | 2.62 | 802ADCAC, 802ADE34 |
| CFT (conversión de color) | 1.24 | 802B0038 |

Las de vídeo ocupan, por tanto, desde SUD (hacia 0x8027B000) hasta 0x802B0160, el final de la
sección de texto T1. `mwPlyFxCnvFrmYUV422` y `MWSFD_CnvFrmLowHalfARGB8888` cargan sus mensajes
de error en las funciones 802AB110 y 802AB1AC (`cri.py funcs`). Por los nombres, la conversión
del fotograma (YUV a YUV422 o ARGB8888) se hace en la CPU, en código traducido.
Los rangos exactos de cada librería y las funciones calientes, pendientes (perfil por líneas
en la Deck, durante el vídeo).

### Cuándo se reproduce el opening

- **No sale en el bucle sin entrada.** En los primeros 120 s del arranque sin tocar nada no
  hay vídeo: logo de Capcom, intro en 3D en tiempo real, título, menú y demo de batalla.
  Capturas cada 0,5 s de `build/deck/bench-results/h0/20261215T025844Z-h0-comp-arranque/screens`,
  vistas a mano. Lo que sale con el título quieto es la demo de batalla, que también se
  dibuja en tiempo real.
- **Sale al empezar partida nueva en STORY.** Estado `opening1.sav`, en la Deck
  (`~/gatcha-force-dev/states`, nunca en git), guardado en la ventana CONTINUE/REPLAY con
  REPLAY seleccionado ("Begin a new game with the Gotcha Borgs you've collected").
- **Escenario:** `tools/bench/scenarios/opening.txt` pulsa A y el vídeo empieza a los ~2,3 s
  emulados. Termina hacia los 85 s, con el logo, y siguen viñetas de la historia en tiempo
  real. Medida: 5100 fotogramas (85 s emulados).

### Velocidad durante el vídeo (Deck, 0.0.4)

Build `data-prueba` (la 0.0.4: hito 0, salto del bucle ocioso), Vulkan 3x, 20-12-2026, LCD
conectada a la corriente, modo escritorio. Resultados en `build/deck/bench-results/prueba/*-op-*`.

```
VARIANT=prueba make deck-bench BENCH_ARGS="--label op-dual-1 --dual-core on --graphics Vulkan \
  --load-state /home/deck/gatcha-force-dev/states/opening1.sav \
  --script /home/deck/gatcha-force-dev/bench/scenarios/opening.txt --frames 5100"
```

| Ejecución | Velocidad | p5 | FPS | Hilo del juego | Hilo de vídeo |
|---|---|---|---|---|---|
| Doble núcleo, con límite (como la release) | 0,671 y 0,643 | 0,52 y 0,50 | 39,6 y 37,9 | 96 % | 10 % |
| Un núcleo, con límite | 0,644 y 0,646 | 0,50 y 0,49 | 38,1 y 38,0 | 96 % | — |
| Doble núcleo, sin límite | **0,733** | 0,56 | 42,9 | 97 % | 9 % |
| Calibración (640x528, con capturas y audio) | 0,690 | 0,51 | 40,9 | 90 % | 11 % |

- Se reproducen los ~40 FPS del #7.
- El doble núcleo no ayuda: el límite es el hilo del juego, al 96-97 % de un núcleo, mientras
  que el hilo de vídeo de Dolphin va al 10 %.
- Sin límite solo llega a 0,733: para ir a tiempo real, el hilo del juego tiene que hacer el
  mismo trabajo en un 27 % menos de tiempo.
- Velocidad por tramos de 5 s emulados (calibración): 0,59-0,72 durante todo el vídeo, salvo
  un tramo a 0,90 hacia los 50 s, y 1,00 en cuanto termina.

### Imagen y audio

**Audio:** `tools/sofdec/av_sync.py` decodifica el ADX del SFD (algoritmo público de ADX) y
busca cada ventana de 5 s en el volcado `dsp.wav` de la calibración, que está en tiempo
emulado. El audio aparece en 14 de 16 ventanas, con r de 0,81 a 0,97, y empieza a sonar a los
2,05-2,11 s del volcado. En 70 s solo se corre 0,06 s, así que en tiempo emulado suena a su
ritmo y limpio.

Los trompicones que se oyen jugando son de tiempo real. A 0,65 de velocidad el juego genera
0,65 s de audio por segundo real, y la salida se queda sin datos.

**Imagen:** `tools/sofdec/match.py` empareja las capturas de la calibración (una por segundo,
con su tiempo emulado) con las imágenes del vídeo. 127 de 146 capturas tienen r ≥ 0,99.
- La imagen 7 sale a los 2,60 s emulados, es decir, el vídeo empezó hacia los 2,36 s.
- La 2348 sale a los 81,62 s, cuando a 29,97 fps tocaría la 2376.
- La imagen se va retrasando: unas 29,6 imágenes por segundo emulado y ~0,9 s de retraso al
  final.

El audio no se retrasa, así que al final del vídeo la imagen va ~0,9 s por detrás del sonido
también en tiempo emulado.

En el volcado de fotogramas (`op-frames`):
- De las 1025 imágenes que se distinguen de sus vecinas, solo 22 no se muestran nunca, y hay un
  único salto (de la 2260 a la 2267). El vídeo se ve casi entero, con esperas.
- El juego hace 56,8-59,2 copias a XFB por segundo emulado durante la medida, por debajo de
  59,94, con uno y con dos núcleos.

**Sin determinar:** por qué la imagen se retrasa en tiempo emulado. Las copias a XFB por
segundo emulado no siguen a la velocidad real (59,03 a 0,67, 58,53 a 0,73, 59,12 y 58,75 con
un núcleo), así que no está demostrado que sea un efecto de la lentitud.

Hipótesis por comprobar:
- que en tiempo emulado el decodificador de CRI no quepa en el tiempo de un fotograma (cómo
  cobra ciclos el código traducido);
- la sincronización CPU-GPU de Dolphin.

Se resuelve midiendo otra vez cuando el vídeo vaya a 1,0.

**Pendiente de revisar:** en la captura de los 2,6 s de la calibración, la imagen del vídeo
sale con líneas horizontales alternas. El nombre `MWSFD_CnvFrmLowHalfARGB8888` apunta a una
conversión a media altura. Sin investigar.

### Perfil del vídeo

Variante `opg` (la 0.0.4 con `-gline-tables-only`; va igual: 0,689), `--perf 60
--perf-start 20`, doble núcleo y límite, `build/deck/bench-results/opg/20261220T195649Z-op-perf`.
Método de la fase B (`perf_lines.py` y `perf_cat.py`), más `tools/bench/perf_inline.py`, que
lleva los helpers en línea a la función PowerPC que los llama (`addr2line -i`). El C se
regeneró con el `dolrecomp` de la release y las opciones de `prepare`, sobre el mismo DOL (SHA-1
`91b32873…`).

**Por hilo y biblioteca** (% de las muestras del proceso):

| | % |
|---|---|
| Hilo del juego: módulo | 69,63 |
| Hilo del juego: `moderngekko-run` (Dolphin) | 9,90 |
| Hilo del juego: `libm` (`scalbnf32` 4,22 + `scalbnf32x` 0,42 + `lroundf32` 0,34…) | 5,59 |
| Hilo de vídeo | 7,01 + 0,52 del driver Vulkan |
| Hilo de audio | 3,53 |

Dentro del hilo del juego: el módulo es el 82 %, libm el 7 % y Dolphin el 12 %.

**Dolphin pesa poco, y la caché de texturas casi nada:**
- `GetHash64_SSE42_CRC32`, el hash de texturas, 0,38 %;
- `TexDecoder_DecodeImpl_I8_SSSE3` 0,23 %: el fotograma llega como texturas I8, es decir,
  planos de 8 bits;
- `StaticRecompCore::Run` 2,83 %;
- la invalidación de la caché de instrucciones (`OnICacheInvalidate` y `JitBaseBlockCache`)
  1,6 %;
- `ModManager::Dispatch` 1,00 %.

**Dentro del módulo** (47 341 muestras, `perf_inline.py`):

| | % del módulo |
|---|---|
| Helpers *paired single* fuera de línea: `ppc_ps_add_op` 12,3, `ppc_ps_sub_op` 11,9, `ppc_psq_load_inline` 7,4, `psq_load_value` 5,6, `ppc_psq_store_inline` 4,1, `psq_store_value` 4,1, `ppc_ps_mul_op` 3,7, `ppc_psq_load` 3,4, `ppc_psq_store` 2,6 | **55,1** |
| Código de los chunks con sus helpers en línea (memoria, inversión de bytes) | 36,9 |
| … de ello, funciones de la zona de vídeo de CRI (≥ 0x8027B000) | 31,1 |
| `ppc_fsubs` y `ppc_fmuls` | 1,9 |
| Despacho (`selected_dispatch`, `chassis_dispatch`, `switch`) | 2,8 |

Con la clasificación de la fase B (`perf_cat.py`): semántica de coma flotante 29,4 %, `cpu.c`
13,9 %, inversión de bytes 11,3 %, acceso a memoria 8,5 %. En el combate, la coma flotante era
el 6-8 %.

**Por qué pesan tanto los paired single** (`dist/gatcha-force/module/GXRuntime`):
- `ppc_psq_load_inline` y `ppc_psq_store_inline` solo tienen camino rápido para el tipo 0 de la
  GQR (float sin cuantizar).
- CRI carga y guarda enteros cuantizados, de 8 y 16 bits. Así, cada `psq_l` y cada `psq_st` van
  a `ppc_psq_load` o `ppc_psq_store` fuera de línea, y de ahí a `psq_dequant`, que usa
  `ldexp`, o a `psq_quantize_int`, que usa `ldexpf`. Esas son las llamadas a `scalbnf` de libm.
- `ppc_ps_add_op`, `ppc_ps_sub_op` y `ppc_ps_mul_op` siempre son llamadas a funciones con la
  semántica completa de NaN, FPSCR y FPRF (`cpu_interpreter_float.c:738`).

**Funciones PowerPC calientes**, con sus helpers en línea (% del módulo), y el recuento estático
de instrucciones paired single de cada una (lectura del DOL):

| Función | % | Librería (por posición, sección de librerías) | Paired single |
|---|---|---|---|
| 8027C0DC (904 bytes) | 7,55 | DCT (entre SFX y MPS) | 132: 36 `ps_sub`, 30 `ps_add`, 23 `psq_l`, 17 `psq_st`, 10 `ps_mul`: la forma de una IDCT |
| 8028955C | 7,17 | MPV | 0 |
| 80291C24 | 4,65 | MPV o SFH | 0 |
| 80288B64 (636 bytes) | 1,61 | MPV | 64: 32 `psq_l`, 16 `ps_add`, 16 `psq_st` |
| 802AFD0C | 1,32 | MWSFD/CFT | 0 |
| 8027E48C | 1,19 | MPS | 0 |
| 802964C8 | 1,05 | MPV o SFH | 0 |
| 8028876C (1016 bytes) | 0,63 | MPV | 194: 81 `psq_l`, 80 `ps_add`, 32 `psq_st` |
| 802891D4 (380 bytes) | 0,56 | MPV | 64: 32 `psq_l`, 32 `psq_st` |

En todo el DOL hay 2883 instrucciones paired single, 464 de ellas en la zona de CRI (≥
0x8027B000). El resto es sobre todo `PSMTX`/`PSVEC` (8020AEFC-8020BAB8) y el juego. Sin pila
de llamadas no se puede repartir el 55 % de los helpers entre CRI y el resto. Durante el vídeo
el juego hace poco más, y las funciones de CRI con paired single son las que más muestras
propias tienen. Las funciones de 0 paired single con mucho peso (8028955C, 80291C24) serán
probablemente la lectura de bits y los VLC. Su papel exacto está sin comprobar.

**Resumen del hilo del juego durante el vídeo:**
- ~52 % en paired single: helpers del módulo más libm (estimación: 55,1 % de 82 % + 7 %);
- ~25 % en las funciones de vídeo de CRI;
- ~5 % en el resto del código traducido;
- ~12 % en Dolphin, del que la caché de texturas es menos del 1 %.

Opciones de arreglo: `docs/RUNTIME-NATIVO.md`, sección 17.
