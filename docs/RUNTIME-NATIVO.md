# Runtime nativo de Gatcha Force (diseño)

Estado: **diseño aprobado** (sección 15). Hito 0 hecho (sección 16). No hay código del
runtime todavía.
Fecha: 15-12-2026. Rama `perf/runtime-nativo`.

**Cambio de enfoque del 21-12-2026 (sección 17).** El runtime sustituye **funciones del SDK**
por implementaciones nativas, como los ports de Melee. No emula registros de hardware (DI, VI,
EXI, SI, ARAM, DSP/AI, PI) ni lleva una cola de eventos sobre tiempo virtual. Lo que dicen de
eso las secciones 0, 4, 5, 7 y 12 queda sustituido por la sección 17. Se mantienen los hilos
del SDK traducidos y el puente GX a nivel de FIFO. ModernGekko ya solo sirve de referencia para
comparar resultados. El M0 pasa a ser "arranca sin ModernGekko y llega al título dibujado con
aurora".

Todo lo que se afirma del binario lleva su prueba (comando o script y salida) o una fuente
citada. Lo que es estimación se marca como tal.

## 0. Resumen

1. **Traductor: DolRecomp, sin cambios de fondo.** El runtime nativo carga el mismo módulo que
   hoy carga ModernGekko (`staticrecomp_get_module`), así que los dos runtimes ejecutan
   exactamente el mismo código del juego. Eso permite validar uno contra otro durante toda la
   transición. Hace falta un parche pequeño a DolRecomp: puntos de entrada sustituibles que
   también capturen las llamadas dentro del mismo chunk (sección 3.3).
2. **Gotcha Force no es Melee en una cosa clave: tiene varios hilos.** El gestor de ADX de CRI
   crea 4 hilos (sección 2.4). El modelo de Melee Unlocked ("un solo hilo, `OSSleepThread` =
   esperar al siguiente evento") no sirve. El planificador de hilos del SDK se queda traducido;
   el runtime solo pone las interrupciones y el reloj.
3. **Vídeo: aurora como backend, con un puente a nivel de flujo GX.** El juego escribe la FIFO
   de GX directamente (14 funciones del juego y 1 de HSD, además de las 80 de la biblioteca
   GX), así que no basta con sustituir la API de GX: hay que leer el flujo de órdenes. aurora
   ya decodifica ese mismo flujo (big-endian, como el hardware). El puente solo traduce las
   órdenes que llevan direcciones de la GameCube (sección 6).
4. **Audio: AX nativo sin emular el DSP.** Se adapta el mezclador de Melee Unlocked (port del
   AX HLE de Dolphin) a la versión de microcódigo de Gotcha Force, que es otra (sección 7).
5. **CRI (ADX y Sofdec) no necesita nada propio, pero no basta con AX y DVD.** También usa
   hilos y alarmas del OS, `VIWaitForRetrace`, ARAM, la caché de datos y la biblioteca GX
   (sección 8).
6. **Rendimiento esperado (estimación).** Quitar el núcleo de Dolphin del hilo del juego deja
   la demo de batalla, el caso más pesado medido, en torno a 0,96 de velocidad como mucho.
   Para 60 estables ahí también hay que mejorar el código traducido. El perfil por líneas
   dice dónde: el 46-50 % del tiempo del módulo es acceso a memoria, inversión de bytes,
   coma flotante y despacho, y no el código del juego. Ninguna función del SDK pasa del 1,8 %,
   así que sustituirlas no da velocidad (sección 10). **Hito 0 (sección 16):** dos parches
   del módulo (acceso a memoria solo de GameCube y llamadas directas entre chunks) llevan la
   demo de 0,80 a 1,22 sin límite de velocidad, ya con ModernGekko.
7. **Plan:** 6 hitos, de "arranca y lee el disco" a "combate jugable en la Deck", cada uno
   validado contra ModernGekko con las herramientas de `tools/bench` (sección 12).

## 1. Qué emula hoy ModernGekko y cuánto cuesta

ModernGekko es el núcleo de Dolphin con la CPU sustituida por el módulo de DolRecomp
(`StaticRecompCore`). Todo lo demás es emulación de hardware:

| Parte | En ModernGekko (Dolphin) | En el runtime nativo |
|---|---|---|
| CPU | Módulo de DolRecomp; el código copiado a RAM en tiempo de ejecución (vectores de excepción) va al JIT de Dolphin | El mismo módulo; los vectores, a su copia en el DOL (sección 3.4) |
| Reloj | CoreTiming: planificador de eventos por ciclos | Cola de unos pocos eventos (retrace, decrementador, DMA de audio, fin de lectura de disco) sobre tiempo virtual (sección 4) |
| Interrupciones | Registros PI emulados, excepciones del PowerPC | Entrega directa al manejador del OS en puntos seguros del despachador |
| GPU | Procesador de órdenes, XF, rasterizado TEV en un backend de vídeo de Dolphin; hilo propio con doble núcleo | Puente de flujo GX → aurora (WebGPU/Dawn: Vulkan en la Deck, D3D12 en Windows) |
| DSP | DSP HLE con el microcódigo AX | Mezclador AX nativo |
| Disco | Unidad DI emulada sobre la ISO | Funciones DVD sustituidas que leen la ISO (nod o lector propio) |
| Mandos | SI emulado + perfiles de Dolphin | `PADRead` sustituido + entrada de SDL3 |
| Tarjeta | EXI + tarjeta emulada | `CARD*` sustituidas, ficheros `.gci`/`.raw` |

**Coste medido en la Deck** (`perf record -e cpu-clock:u`, 3x, con el salto del bucle ocioso;
`build/deck/bench-results/base/*-perf/perf-comm-dso.txt`):

| Escenario | Doble núcleo | Hilo del juego: módulo | Hilo del juego: Dolphin | Hilo de vídeo (Dolphin) |
|---|---|---|---|---|
| Demo de batalla (`demo1.sav`) | sí | 41,02 % | 17,27 % | 33,92 % |
| Combate (`combate1.sav` + guion) | sí | 39,15 % | 17,98 % | 33,18 % |
| Demo de batalla | no (un hilo) | 60,66 % | 27,40 % | — |

Los porcentajes son del total de muestras del proceso. En el hilo del juego de la demo con doble
núcleo, Dolphin es 17,27 / (41,02 + 17,27) = **30 %**. Lo más pesado dentro de ese 30 % es el
propio despachador (`StaticRecompCore::Run`, 7,5 %) y la entrada de la FIFO de GX
(`GatherPipeBursted`, `GPFifo::Write32`, `RunGpu`); el resto está repartido (fase B,
`docs/ANALISIS.md`).

## 2. El SDK y HSD de Gotcha Force en el DOL

### 2.1 Método

El DOL no tiene símbolos. `GALE01_symbols.txt` (el `symbols.txt` de la decompilación de Melee,
copiado en `port/recomp/` de Melee Unlocked) da el nombre, la dirección y el tamaño de cada
función de Melee, **sin sus bytes**. No se usa ningún byte de Melee (regla de la ISO): solo
tamaños y orden.

1. Inicios de función en el DOL de Gotcha Force: destinos de `bl`, punteros a código con
   prólogo `stwu r1` en las secciones de datos, y prólogos justo después de un `blr`.
   Salen 11 661 funciones.
2. Anclas: rachas de al menos 3 funciones consecutivas con tamaños idénticos en Melee (desde
   0x80322000: runtime, SDK, HSD, MSL) y en Gotcha Force, que suman al menos 400 bytes y son
   únicas en el DOL. Las bibliotecas se enlazan en otro orden en cada juego, pero dentro de
   cada biblioteca el orden de las funciones es el del fuente.
3. Entre dos anclas que conservan el orden, alineamiento de secuencias (Needleman-Wunsch) por
   parecido de tamaño, aceptando diferencias de hasta el 25 %. Esas van marcadas con ¹ en el
   apéndice: el SDK de Gotcha Force es de abril de 2003 y el de Melee de 2001, y algunas
   funciones cambiaron de tamaño.

Scripts: `tools/sdkmap/funcs.py` (paso 1), `align.py` (pasos 2 y 3) y `refs.py` (cadenas y
llamadas de una función). El uso va en la cabecera de cada uno. `GALE01_symbols.txt` se pasa
como argumento: solo se usa en desarrollo para generar la tabla de direcciones, y no entra en
el repo ni se distribuye (sección 15, decisión 4).

### 2.2 Resultado

438 funciones emparejadas en total. 387 caen en el rango del SDK de Gotcha Force
(0x801FF000-0x80233000) o, las de HSD, en el suyo (0x8023D000-0x8025B000):

| Biblioteca | Localizadas | Rango en Gotcha Force |
|---|---|---|
| OS | 64 | 801FFD38-80206DC8 |
| EXI | 13 | 802074F8-80208154 |
| SI / PAD | 12 | 80209B44-8020A270 |
| MTX/PSMTX/PSVEC | 20 | 8020AEFC-8020BAB8 |
| DVD | 41 | 8020C490-80210028 |
| VI | 1 | 802110D0 |
| AI | 15 | 802145F0-80214CD8 |
| AR / ARQ | 4 | 80214EBC-80215058 |
| AX | 36 | 80216E94-80219D28 |
| DSP | 3 | 8021CCF0-8021D01C |
| CARD | 26 | 8021DAAC-802220E8 |
| HSD | 123 | 8023DAE4-8025A098 |

Lista completa en el apéndice A.

**Comprobaciones independientes:**
- `SelectThread` sale en 0x80206204 (552 bytes) y contiene `0x80206350`, el bucle ocioso que
  ya se había identificado por otro camino en la fase B (comparando con `OSThread.c`).
- Accesos a registros de hardware (`lis rX,0xCC00/0xCC01` + desplazamiento) por función,
  calculados sin usar nada de Melee:
  - SI (0xCC006400): 12 funciones en 80209504-8020A344, el rango SI;
  - DI (0xCC006000): 23 funciones entre 801FF59C y 8020FC7C, el rango DVD más funciones de
    arranque del OS;
  - AI (0xCC006C00): 14 funciones entre 802038A4 (`SetInterruptMask`) y 80214CD8, el rango AI;
  - FIFO de GX (0xCC008000): las 80 funciones del SDK que la escriben están en
    80223D00-8022C2A0, la biblioteca GX.

**Falsos positivos descartados:** emparejamientos con funciones de juego de Melee (`ft*`,
`it*`, `gr*`, `Player_*`), y "GX" y "HSD" en 0x80086xxx-0x80097xxx. Ese rango no toca
registros de GX, y HSD está en 0x8023D000-0x8025B000. Solo se usan los emparejamientos dentro
de los rangos de arriba.

**Lo que falta:** de las 196 funciones de la lista de sustitución de Melee Unlocked
(`hle_list.txt`), se localizan 60 en esos rangos. Las demás pueden no estar en el DOL (el
enlazador de CodeWarrior quita las funciones que no se usan) o haber cambiado de tamaño entre
el SDK de 2001 y el de 2003. Todavía no se sabe cuál de las dos cosas pasa con cada una: por
ejemplo con `PADRead` y con las de `CARD*` de alto nivel. Para completarlo (hito M0) hay tres
pistas, todas solo con el DOL de Gotcha Force:
- los registros de hardware que toca cada función;
- las cadenas del SDK que referencia;
- la posición entre funciones ya localizadas, como en la sección 2.4.

### 2.3 Quién escribe la FIFO de GX

Funciones con un `stb/sth/stw/stfs` a `0xCC008000` (script en el scratchpad, salida):

| Zona | Funciones |
|---|---|
| Juego (< 801FF000): 80027C34, 80028154, 8002A888, 8002ACD0, 8002B034, 8002B7AC, 80050A50, 80050BF4, 80050F80, 8005116C, 800514CC, 80051658, 80080678, 80097560 | 14 |
| SDK sin GX (801FF000-80222000) | 0 |
| Biblioteca GX (80223D00-8022C2A0) | 80 |
| HSD | 1 (8024B7CC) |
| CRI y resto | 0 |

El juego usa las funciones en línea de GX (`GXPosition3f32` y similares escriben directamente
en la FIFO). Por eso el renderizador tiene que trabajar sobre el flujo de órdenes, no sobre
llamadas a la API.

### 2.4 Hilos: Gotcha Force no es Melee

- La función 0x80270BD4 (536 bytes, zona de CRI) llama 4 veces a 0x8020645C y 3 veces a
  `OSResumeThread` (0x802068E4). Está junto a 0x80271010, que referencia la cadena
  `"1060102: Internal Error: adxm_goto_mwidle_border"` del gestor de ADX (ADXM).
- 0x8020645C está entre `__OSReschedule` y `OSCancelThread`. En `OSThread.c` ese hueco lo
  ocupan `OSCreateThread` y `OSExitThread` (en Melee: 0x8034B25C y 0x8034B37C, justo antes de
  `OSCancelThread`). Es `OSCreateThread` con bastante seguridad; se confirmará en M1 leyendo la
  cola de hilos activos (`0x800000DC`) en ejecución.
- El código de CRI también llama a `OSSuspendThread` (2), `OSResumeThread` (6),
  `OSDisableScheduler`/`OSEnableScheduler` y `VIWaitForRetrace` (3).

Melee Unlocked sustituye `OSCreateThread` por "ignorado" y `OSSleepThread` por "esperar al
siguiente evento" (`port/runtime/hle/hle_os.cpp`: "Melee runs one thread"). En Gotcha Force eso
dejaría a CRI sin sus hilos. **Decisión: el planificador de hilos del SDK se queda traducido.**
Es software puro (colas, prioridades, `OSSaveContext`/`OSLoadContext`). Lo que necesita del
runtime es lo mismo que necesita de la consola: interrupciones, decrementador y reloj.

## 3. Conexión entre el código de DolRecomp y el runtime

### 3.1 La ABI que ya existe

El módulo exporta `staticrecomp_get_module()`, que devuelve `StaticRecompModuleDesc`
(`dist/gatcha-force/module/module_export.c`) con:
- la versión de ABI;
- `sizeof(CPUState)`;
- el ID de juego y el punto de entrada;
- `chassis_dispatch(ctx, address)`;
- `chassis_on_state_loaded`;
- los rangos de código, de código automodificable y de chunks, y sus hashes.

El módulo no depende de nada del host: todo el acceso al entorno pasa por los punteros que el
runtime pone en `CPUState` (`lib/DolRecomp/src/cpu/cpu.h`):
- `ram` y `ram_size`: la RAM de la GameCube tal cual, big-endian, 24 MB;
- `external_read/write` (8/16/32 bits): todo lo que no es RAM (registros de hardware
  `0xCC00xxxx`, la FIFO de GX `0xCC008000`, EFB `0xC8000000`);
- `spr_read/write`: registros especiales (decrementador, `HID`, `WPAR`…).

**Decisión:** el runtime nativo implementa esa misma ABI. Un mismo
`gGG4E08_recomp.so`/`.dll` sirve para los dos runtimes, sin recompilar.

### 3.2 Despacho por continuaciones

DolRecomp traduce por chunks de 16 KB con un `switch` sobre la dirección. Un `bl` a otro chunk
guarda `lr`, pone `pc` y **vuelve al despachador**. Ejemplo:
`chunk_0155_text1_8026D5E0.c`, `80270C0C: bl 0x80277BEC` →
`ctx->lr = 0x80270C10u; ctx->pc = 0x80277BECu; return;`.

Consecuencia importante: un cambio de hilo (`OSLoadContext` → `rfi`) no deja nada pendiente en
la pila del host. El despachador sigue en el `pc` del hilo nuevo. Por eso los hilos del SDK
funcionan sin fibras ni corrutinas en el host.

El bucle del runtime nativo es pequeño:

```
mientras el juego corre:
    si hay un evento vencido y MSR.EE está activo: entregar la interrupción (sección 4)
    chassis_dispatch(ctx, ctx->pc)        // ejecuta hasta el siguiente salto fuera del chunk
```

### 3.3 Sustituir funciones del SDK

DolRecomp ofrece `DOLRECOMP_ENABLE_REPLACEMENTS`: `dolrecomp_dispatch_replacement(ctx, addr)`
se consulta en cada despacho (`lib/DolRecomp/README.md`, `src/backend/dispatch.c`). Pero una
llamada dentro del mismo chunk se traduce como `goto`, sin pasar por el despachador. Ejemplo:
`8026E380: bl 0x802713B4` → `ctx->lr = 0x8026E384u; goto label_802713B4;`. Una función
sustituida no se vería desde ese tipo de llamadas.

**Parche necesario a DolRecomp** (en `patches/DolRecomp/` y propuesto a upstream): una lista de
direcciones de entrada (`--entry-hooks fichero`). En la etiqueta de cada una, el backend emite:

```c
label_8020D438:
    if (dolrecomp_dispatch_replacement(ctx, 0x8020D438u)) { ctx->pc = ctx->lr; return; }
```

Así se capturan todas las llamadas, directas o no, con un coste nulo en el resto del código.
Las funciones nativas siguen la ABI del PowerPC del SDK:
- argumentos en `r3`-`r10` y `f1`-`f8`;
- retorno en `r3`/`f1`;
- vuelven a `lr`.

Leen y escriben la RAM de la GameCube con ayudas big-endian. Es el mismo patrón que
`HLE(...)`, `ARG0` y `RET()` de Melee Unlocked (`port/runtime/hle/hle.h`).

### 3.4 Excepciones y código en RAM

El OS copia los vectores de excepción desde el DOL a `0x80000100`-`0x80001xxx` al arrancar.
Hoy ese código lo ejecuta el JIT de Dolphin: son las entradas `[JIT] tid` del perfil, 0,5-0,8 %.
En el runtime nativo, el vector de una interrupción externa (`0x500`) y el del decrementador
(`0x900`) se despachan a su copia original en el DOL. Se localiza en M1 comparando los bytes
copiados con el DOL (prueba reproducible). Para el resto de código en RAM, el módulo ya trae
la lista de rangos automodificables (`generated_smc.txt`). Si en M1 aparece código en RAM que
no esté en el DOL, hará falta un intérprete pequeño, como el de Melee Unlocked
(`port/runtime/ppc/interp.cpp`, 674 líneas, GPL-2.0-or-later).

### 3.5 ¿Cambiar de traductor?

El recompilador de Melee Unlocked (`port/recomp/*.py`) traduce por función. Necesita un mapa de
símbolos completo y fiable (el de la decompilación de Melee) y está atado a Melee: Gecko,
códigos de Slippi y direcciones fijas. Para Gotcha Force no hay mapa de símbolos.
**Decisión: seguir con DolRecomp.** Razones:
- funciona hoy con este DOL;
- no necesita símbolos;
- mantiene la validación contra ModernGekko con el mismo módulo.

La calidad del código traducido es la otra mitad del rendimiento (sección 10). Se trabajará
dentro de DolRecomp: opciones que ya tiene (`--profile-generate`/`--profile-use`) y parches.

## 4. Tiempo y eventos sin CoreTiming

> **Sustituido por la sección 17 (21-12-2026).** No hay cola de eventos sobre tiempo virtual ni
> interrupciones emuladas. El tiempo (`OSGetTime`, `OSGetTick`), las alarmas y los callbacks
> son funciones nativas sobre el reloj del host, y el ritmo de 60 Hz lo da la ventana.

El SDK espera de la consola un reloj (TB a 40,5 MHz y decrementador) y unas pocas
interrupciones. No hace falta un planificador por ciclos de todo el hardware, solo una cola con
estos eventos:

| Evento | Fuente | Qué hace el runtime |
|---|---|---|
| Retrace de VI | 60 Hz | Interrupción VI. Es el punto de ritmo: el runtime espera aquí al tiempo real (presentación) |
| Decrementador | `mtdec` del juego | Excepción 0x900 → alarmas del OS (`OSSetAlarm`), que usan CRI y el SDK |
| Fin de DMA de AI | Cada 5 ms de audio | Interrupción AI → callback de AX, que prepara el siguiente bloque |
| Fin de lectura de disco | Al completar la lectura | Interrupción DI (si la sustitución es a nivel de `DVDLow*`) o callback directo |
| Fin de dibujo / token de GX | `GXSetDrawDone`, `GXSetDrawSync` | Interrupción PE: el puente GX la da al procesar la orden |
| SI | Sondeo de mandos | Solo si `PADRead` no se sustituye entero |

**Tiempo virtual:**
- El TB avanza con los ciclos que ya cuenta el código traducido (`ctx->downcount`).
- Cuando el juego está ocioso (`SelectThread`, `0x80206350`, el mismo bucle que ya salta la
  release), el tiempo salta al siguiente evento.
- En cada retrace el runtime espera al reloj real.

Así el resultado no depende de la velocidad del PC y no hay un hilo que dispare interrupciones
a destiempo. Es el mismo modelo que Melee Unlocked (`pump_completions`, `retrace`,
`wait_event` en `port/runtime/host/host.cpp`), pero con hilos de verdad.

Las interrupciones se entregan solo en puntos seguros:
- al volver al despachador;
- en el sondeo de bucles largos: hoy existe `DOLRECOMP_C_LOOP_CYCLE_BUDGET`; Melee Unlocked
  usa un contador de saltos hacia atrás;
- al reactivar `MSR.EE`.

## 5. Subsistemas: qué se sustituye y a qué nivel

> **Sustituido por la sección 17 (21-12-2026).** Todo se sustituye a nivel de función del SDK:
> DVD (`DVDOpen`, `DVDRead`, `DVDReadAsync`…), VI, OS (tiempo, alarmas, interrupciones),
> AX/AI/DSP en versión muda, EXI/SRAM, SI y ARAM. No se emula ningún registro de hardware.
> Las filas "traducido" de esta tabla (hilos del OS, MTX, HSD) siguen valiendo.

Criterio: sustituir por la función de **más bajo nivel** que no dependa del hardware. Así la
lógica de colas y callbacks del SDK, que CRI usa por dentro, se queda traducida y sigue igual
que en la consola.

| Subsistema | Nivel propuesto | Por qué | Base |
|---|---|---|---|
| OS: hilos, alarmas, montículos, contexto | **Traducido**, sin sustituir | Software puro; CRI depende de él (2.4) | — |
| OS: interrupciones, reloj, caché (`DC*`, `IC*`), `OSReport`/`OSPanic`, reinicio | Sustitución de las funciones de caché, consola y reinicio; las interrupciones las da el runtime | Las de caché tocan instrucciones de caché; `OSPanic`, a log | Melee Unlocked `hle_os.cpp` (adaptar) |
| DVD | `DVDLow*` (lectura, búsqueda, ID, estado) o sus registros DI | Las colas, `DVDReadAsyncPrio` y los callbacks se quedan como en la consola; CRI usa `DVDCancel`, `DVDGetDriveStatus` y `DVDClose` | Lector propio sobre la ISO; nod (aurora) si se quiere RVZ |
| PAD / SI | `PADRead`, `PADInit`, `PADControlMotor`; SI sin dispositivos | Los mandos salen de SDL3 | aurora PAD (entrada, mapeo); Melee Unlocked `hle_pad.cpp` (escritura de `PADStatus`) |
| CARD / EXI | `CARD*` de alto nivel; EXI sin dispositivos salvo SRAM/RTC | Tarjeta en ficheros `.gci`/`.raw`; base para #4 (guardado moderno) | aurora CARD (kabufuda); Melee Unlocked `hle_card.cpp` y SRAM de `hle_stubs.cpp` |
| VI | Registros VI (XFB activo, modo) + retrace del runtime | `VIWaitForRetrace` y los callbacks de retrace se quedan traducidos | — |
| GX | Puente de flujo GX → aurora | Sección 6 | aurora (backend); Melee Unlocked `gx_core.cpp` (referencia para resolver direcciones) |
| AI / DSP / AX | Correo DSP → mezclador AX nativo; DMA de AI → salida de audio | Sección 7 | Melee Unlocked `ax_ucode.cpp` + `audio_core.cpp` (adaptar) |
| AR / ARQ | Sustituidas: ARAM como búfer del host (16 MB), DMA como `memcpy` | CRI usa `ARAlloc`/`ARFree`; AX lee muestras de ARAM | Melee Unlocked `hle_stubs.cpp` (adaptar) |
| MTX, memcpy, HSD | **Traducido** | No es hardware; Melee Unlocked tampoco los sustituye | — |

## 6. Vídeo: puente GX → aurora

### 6.1 Por qué aurora

aurora (https://github.com/encounter/aurora, MIT, Luke Street; también en
`melee-pc/extern/aurora`) es la capa de compatibilidad de Metaforce y de otros ports terminados.
- **GX:** sobre WebGPU con Dawn (Vulkan, D3D12, Metal), caché de pipelines, escalado de
  resolución y panorámico, y texturas compatibles con los packs de Dolphin (no se usan packs de
  terceros, pero el formato sirve para la regla de la ISO si se generan en `prepare`).
- **PAD:** SDL3, con remapeo y guardado de asignaciones.
- **DVD:** nod, que lee ISO, RVZ y otros formatos.
- **CARD:** `.gci` y `.raw` de Dolphin.
- **VI, OS, mtx y THP.**

**Clave para nosotros: su API de GX genera un flujo de órdenes GX big-endian, como el del
hardware, y lo decodifica `lib/gx/command_processor.cpp`.** Por ejemplo, `fifo::write_u32`
hace `bswap` al escribir (`lib/gx/fifo.hpp`), y las cargas de registros BP/CP/XF y los vértices
van en el mismo formato que en la consola. Puede procesar la FIFO en un hilo propio
(`ProcessingMode::Thread`), que hace el papel del "doble núcleo" actual.

Frente al GX propio de Melee Unlocked (`gx_core.cpp` y backends D3D11/D3D12/Vulkan/GL):
- `gx_core` está atado a Melee: lee el HUD y los menús en direcciones de Melee
  (`gx_core.cpp`, líneas 112-190 y 968-994);
- sus backends traen RTX, DLSS y FSR, que no necesitamos.

aurora es independiente del juego y está más probada en ports completos.
**Decisión: aurora como backend; `gx_core` solo como referencia** para resolver direcciones de
la FIFO (líneas 336-366 y 927).

### 6.2 La diferencia: punteros nativos frente a memoria de la GameCube

aurora está pensada para decompilaciones: el juego es C nativo y pasa punteros del host. Por
eso las órdenes que en el hardware llevan una dirección física de 32 bits, en aurora son
extensiones propias con un puntero de 64 bits (`include/dolphin/gx/GXAurora.h`):

| Orden en el hardware (lo que escribe nuestro código) | En aurora | Qué hace el puente |
|---|---|---|
| CP `ARRAY_BASE` 0xA0-0xAF (dirección física de un array de vértices) | `GX_AURORA_LOAD_ARRAYBASE` + puntero de 64 bits + tamaño + `le` | Puntero = `ram + (dir & 0x01FFFFFF)`, tamaño hasta el final de la RAM, `le = 0` (big-endian, que aurora ya admite) |
| `CALL_DL` 0x40 (dirección + tamaño de una display list) | `GXCallDisplayList` copia la lista en la FIFO; un `CALL_DL` anidado lo ignora (`command_processor.cpp:278`) | Leer la lista de la RAM y pasarla por el puente, en línea |
| BP `TX_SETIMAGE0-3` (dimensiones, formato y dirección >> 5 de una textura) | `GX_AURORA_LOAD_TEXOBJ` con un `GXTexObj` que lleva puntero, ID y versión | Montar el objeto a partir de los registros BP y la dirección |
| BP `LOADTLUT0/1` (paleta desde RAM) | `GX_AURORA_LOAD_TLUT` | Igual que las texturas |
| BP copia de EFB a textura o a XFB | `GX_AURORA_LOAD_COPY_*`; las copias se identifican por dirección destino | Tabla dirección → copia; la copia a XFB es la presentación del fotograma |
| Lectura de EFB (`0xC8000000`) | API de readback de aurora | Por `external_read` del módulo |
| Invalidar caché de texturas (BP 0x66) | Versión del objeto (`texDataVersion`) | Ver abajo |

**Invalidación de texturas.**
- En la consola, el juego escribe la RAM y llama a `GXInvalidateTexAll`.
- aurora espera una versión por objeto.

Opciones, de menos a más coste:
- hash del rango de la textura en cada invalidación;
- generaciones por bloques de 64 KB marcadas en cada escritura (lo que hace Melee Unlocked,
  `ppc.h`, `mark_ram_write`);
- el diario de escrituras que el módulo ya exporta (`ppc_set_mem_write_journal`).

Se mide en M3.

**Por comprobar en M2:**
- que el procesador de aurora acepta las órdenes de hardware que el puente deja pasar sin
  tocar, sobre todo las cargas de registros CP que aurora no genera;
- que se puede alimentar con un flujo que no viene de su propia API GX. El punto de entrada
  sería `aurora::gx::fifo::write_data`.

### 6.3 Resto de aurora

- **Sí:**
  - ventana y bucle de eventos (`aurora_initialize`, `aurora_update`, `aurora_begin_frame`,
    `aurora_end_frame`);
  - PAD (entrada de SDL3 con remapeo; base para #5 y #2);
  - CARD (kabufuda, `.gci`/`.raw`);
  - ImGui, para los ajustes (#2).
- **Con un adaptador:** sus funciones DVD/CARD/PAD usan estructuras nativas. Nuestras
  sustituciones leen la estructura del juego en RAM (big-endian, punteros de 32 bits), llaman a
  aurora con una copia nativa y escriben el resultado de vuelta con `bswap`.
- **No:** OS (sin hilos ni alarmas; el nuestro se queda traducido), mtx (se queda traducido),
  THP (Gotcha Force usa Sofdec).

aurora no trae audio (no hay AI ni AX en `lib/`; solo la cabecera `include/dolphin/ai.h`). La
salida de audio se hace con SDL3, que ya entra con aurora.

**Dependencias:**

| Dependencia | Licencia | Uso |
|---|---|---|
| Dawn | BSD-3-Clause | WebGPU: Vulkan en la Deck, D3D12 en Windows |
| SDL3 | zlib | Ventana, mandos, audio |
| nod | MIT OR Apache-2.0; escrito en Rust, aurora lo descarga precompilado | Lectura del disco desde el principio (ISO, RVZ, GCZ; resuelve también una tarea de la fase 2b) |
| CARD de aurora (derivado de kabufuda, dentro de aurora) | MIT | Tarjeta de memoria (`.gci`/`.raw`) |
| imgui | MIT | Interfaz de ajustes |

Todas son herramientas de terceros con licencia libre (regla de la ISO).

## 7. Audio: AX nativo

> **Corregido el 26-12-2026 (M1).** El mezclador va a nivel de AX: sustituye una sola función,
> `__AXOutNewFrame`, y lee las voces del juego. No se interceptan correos del DSP ni se construye o
> interpreta su lista de órdenes. Lo hecho y su prueba, en 17.19.

- **Microcódigo de Gotcha Force:** 0x1EC0 bytes en 0x803A76C0 del DOL (lo carga
  `__AXOutInitDSP`, 0x802180DC). Con el hash de Dolphin (`HashEctor`) da **`0xE2136399`**, el
  mismo que Billy Hatcher o Mario Party 5 en la tabla de Dolphin (`UCodes.cpp`). Melee usa
  `0x4E8A8B21`.
- **Diferencias según Dolphin (`AX.cpp`):**
  - `0xE2136399` tiene filtro paso bajo en el bloque de parámetros de cada voz (`HasLpf`);
  - tiene la orden de compresor (`CMD_COMPRESSOR`);
  - el mapeo de `mixer_control` es otro (`ConvertMixerControl` solo trata aparte `0x4E8A8B21`).
- **Referencia de cálculo:** Dolphin (`AX.cpp`, `AXVoice.h`, `AXStructs.h` y `DSPAccelerator.cpp`,
  GPL-2.0-or-later, en `lib/ModernGekko/vendor/dolphin`), que es lo que ejecuta ModernGekko. Melee
  Unlocked (`port/runtime/hle/ax_ucode.cpp`, GPL-2.0-or-later) hace el mismo papel solo para
  `0x4E8A8B21` y sirvió para plantear el mezclador; no se ha copiado código suyo.
- **Funcionamiento:**
  - la biblioteca AX del juego se queda traducida, salvo su ciclo de 5 ms (`__AXOutNewFrame`,
    80217DD8), que es nativo;
  - en ese ciclo, el mezclador (`runtime/src/ax/mixer.cpp`) lee los bloques de voz de la RAM y las
    muestras de ARAM, mezcla 160 muestras en estéreo a 32 kHz, actualiza cada voz y escribe el
    bloque donde lo espera el DMA de AI; después se llama al callback del juego;
  - el DSP no existe: sus funciones son mudas (17.15);
  - el fin de DMA de AI (cada 5 ms de audio) se entrega como interrupción;
  - la salida irá a SDL3.

## 8. CRI: ADX y Sofdec

CRI está dentro del DOL (ADXT 8.57, ADXF 7.01, ADXGC 1.21, MWSFD 2.62, SFD 1.842, MPV 1.840:
`docs/ANALISIS.md`), así que se traduce como el resto del juego. ¿Basta con AX y DVD nativos?
**No del todo.** Llamadas desde la zona de CRI (0x8025B000-0x802AD000) a funciones del SDK
localizadas (script en el scratchpad, salida resumida):

| Uso | Llamadas |
|---|---|
| Hilos | `OSCreateThread` probable (4), `OSResumeThread` (6), `OSSuspendThread` (2), `OSGetCurrentThread` (3), `OSDisableScheduler`/`OSEnableScheduler` |
| Interrupciones | `OSDisableInterrupts`/`OSRestoreInterrupts` |
| Disco | `DVDInit`, `DVDClose`, `DVDCancel` (2), `DVDGetDriveStatus` (4) y otras sin nombrar en el rango DVD |
| Audio | `AXAcquireVoice`, `AXFreeVoice` (5), `AXSetVoiceAddr`, `AXSetVoiceSrc` (2), `AXSetVoiceState` (2), más funciones sin nombrar en el rango AX |
| ARAM | `ARAlloc`, `ARFree` |
| Vídeo | `VIWaitForRetrace` (3); funciones sin nombrar en el rango de la biblioteca GX (0x80227240, 0x80229D90, 0x80229E88): Sofdec dibuja con GX |
| Caché | Funciones del rango de `DC*` (entre `DCEnable` y `__OSCacheInit`) |

No llama a ninguna función de DSP ni de AI directamente. El vídeo de Sofdec se decodifica en la
CPU (MPEG-1 en el código traducido; cadenas `MWSFD_CnvFrmLowHalfARGB8888`, `MWSFD_MakeTblZ32`)
y se dibuja como texturas GX. El sonido va por voces AX.

**Conclusión:** CRI funciona sin código propio si el runtime da:
- AX nativo;
- DVD;
- ARAM;
- hilos y alarmas del OS, con su reloj e interrupciones;
- retrace de VI;
- el puente GX.

Se valida en M3 con la intro (vídeo `sfd/op.sfd`) y la música ADX.

## 9. Compilación: Windows y Deck desde el principio

- **Proyecto CMake** (`runtime/`, fuera de `lib/`), que compila en:
  - Windows con MSVC o clang-cl;
  - Linux con clang, en el SDK de Steam Runtime sniper para la Deck (tarea ya abierta en la
    fase 2b).

  CI con las dos plataformas desde el primer commit del runtime.
- **El módulo:**
  - en Linux se sigue compilando en la máquina del jugador con el clang de la release;
  - en Windows hace falta lo mismo para `.dll`: clang con el destino `x86_64-pc-windows-msvc`,
    sin la CRT; es la fase 4 del roadmap.

  La ABI de la sección 3.1 no cambia.
- **Código sin `#ifdef` de plataforma** salvo en una capa fina: rutas, carga dinámica del
  módulo (`dlopen`/`LoadLibrary`) y el ritmo con el reloj real. Ventana, entrada, audio y GPU
  van por SDL3 y Dawn en las dos.
- **Desarrollo en Windows** (RTX, depurador de Visual Studio, RenderDoc/PIX). La validación de
  rendimiento siempre es en la Deck con `make deck-bench`, que habrá que extender a la nueva
  ejecutable.

## 10. Rendimiento esperado

**Estimación a partir del perfil de la sección 1, no una medida:**
- Si el runtime nativo costara cero, el hilo del juego de la demo de batalla perdería el 30 %
  de Dolphin. La velocidad pasaría de 0,679 a como mucho 0,679 / 0,70 ≈ **0,96**.
- El coste real del puente GX y de las sustituciones lo bajará algo, aunque la decodificación
  pesada de la FIFO pasa al hilo de aurora.
- El combate jugado ya va a ~1,0 con doble núcleo (fase B) y ganaría margen.

**El resto es el código traducido:** el 41 % del total en la demo. Las opciones de compilación
del módulo no lo mueven (fase B: `-O3` 0,686-0,687, `-O3 -march=znver2` + ThinLTO 0,679-0,680,
frente a 0,678-0,679 de base).

**Perfil por líneas** (`docs/ANALISIS.md`, fase B, sección 6). Del tiempo del módulo:

| | Combate | Demo |
|---|---|---|
| Acceso a memoria: comprobaciones de rango (antes, la de la memoria del Wii), reservas y diario de escrituras | 21,6 % | 20,9 % |
| Inversión de bytes big-endian | 9,9 % | 10,6 % |
| Semántica de coma flotante en funciones fuera de línea | 6,4 % | 8,6 % |
| Despacho entre chunks | 5,7 % | 6,2 % |
| `switch` de entrada al chunk | 10,8 % | 10,5 % |
| Las instrucciones del juego propiamente dichas | ~41 % | ~38 % |

Ninguna función del juego, de HSD o del SDK pasa del 1,8 %, y todo el SDK sin GX es el 5-7 %.
**Sustituir funciones del SDK no da rendimiento.** Se sustituyen por corrección (hardware), no
por velocidad.

**Palancas en el módulo** (DolRecomp y las cabeceras de `GXRuntime` que compila el módulo).
Valen igual con ModernGekko que con el runtime nativo, así que se pueden medir con el
benchmark actual antes de M1:

1. **Acceso a memoria rápido:**
   - en GameCube, quitar la comprobación de la memoria del Wii;
   - reservar 4 GB de espacio virtual para que una carga sea `*(base + dir)` sin comprobar el
     rango, con las direcciones de hardware en páginas que fallan y se atienden en el
     manejador de fallos (lo que Dolphin llama *fastmem*);
   - quitar la comprobación de reserva y del diario cuando no están activos.

   Hasta el 21 % del módulo.
2. **Menos `switch`:** entrar por el principio de la función conocida en vez de por la
   dirección exacta, cuando el despacho viene de un `bl`. Hasta el 10 %.
3. **Coma flotante en línea** para los casos comunes (redondeo a simple, `fmadds`), con la
   ruta lenta solo para los casos raros.
4. **Llamadas directas entre chunks** y PGO (`--profile-generate`/`--profile-use`, que
   DolRecomp ya tiene).

**Estimación, no medida:** si 1 y 2 recortan la mitad de lo que pesan, el módulo baja un 15 %.
Junto con quitar Dolphin, la demo pasaría de 0,68 a ≈ 0,68 / (0,70 × 0,85) ≈ 1,1, con margen
para 60 estables.

**Medido en el hito 0 (sección 16):** el acceso a memoria solo de GameCube y las llamadas
directas entre chunks (la palanca 4) llevan la demo de 0,80 a 1,22 sin límite, todavía con
ModernGekko. Ojo: la base de esa sesión es 0,80, no el 0,68 de la fase B (sección 16.3).

## 11. Qué se reutiliza

### Melee Unlocked (GPL-3.0-or-later; ficheros con cabecera GPL-2.0-or-later)

| Fichero | Uso |
|---|---|
| `port/runtime/hle/ax_ucode.{h,cpp}` | **Adaptar** a `0xE2136399` (sección 7) |
| `port/runtime/hle/audio_core.{h,cpp}` | **Adaptar**: reloj de DMA de AI y buzón del DSP |
| `port/runtime/hle/hle.h` | **Adaptar**: macros `HLE`, `ARG*`, `RET` sobre `CPUState` de DolRecomp en vez de `ppc::Context` |
| `port/runtime/hle/hle_dvd.cpp` | **Referencia**: aquí se sustituye a más bajo nivel (sección 5) |
| `port/runtime/hle/hle_pad.cpp` | **Adaptar**: escritura de `PADStatus` en RAM |
| `port/runtime/hle/hle_card.cpp` | **Adaptar** o sustituir por CARD de aurora |
| `port/runtime/hle/hle_stubs.cpp` | **Adaptar** las partes de SRAM, EXI vacío y ARAM/ARQ |
| `port/runtime/host/host.cpp` (eventos, retrace, entrega de interrupciones) | **Referencia**; se escribe de cero para varios hilos |
| `port/runtime/gx/gx_core.cpp` | **Referencia** para resolver direcciones en la FIFO |
| `port/runtime/ppc/interp.cpp` | **Solo si** aparece código en RAM fuera del DOL (3.4) |
| `port/recomp/*` | **No**: otro traductor |
| `GALE01_symbols.txt` | Solo en desarrollo, para el mapa de la sección 2 |

**Fuera:** todo lo de Slippi, YouGame, Gecko y mods, el lobby y el chat, las IAs, RTX, DLSS,
FSR y XeSS, el lanzador, las repeticiones y el `port/runtime/abi/` de Melee.

### aurora (MIT)

GX y su backend, PAD, CARD, ventana e ImGui (sección 6). DVD/nod, opcional.

### Se escribe de cero

- el bucle del runtime y la carga del módulo con su ABI;
- el reloj y la cola de eventos para varios hilos;
- el puente GX → aurora;
- las sustituciones a nivel `DVDLow*`, ARAM y VI;
- el parche de puntos de entrada de DolRecomp;
- las herramientas de validación (sección 12).

Todo lo copiado conserva su cabecera y se apunta en `THIRD-PARTY.md`.

## 12. Plan por hitos

> **Hitos rehechos el 21-12-2026: sección 17.6.** La tabla de abajo es la del diseño original.

Cada hito se valida contra ModernGekko con el **mismo módulo**. Herramientas que ya existen o
que se añaden:
- `tools/bench/behavior.py`: capturas emparejadas por fotograma, envolvente y desfase de audio,
  contadores por fotograma;
- `bench.py --trace`: capturas cada N fotogramas y volcado de audio en tiempo emulado.

Nuevo:
- **diario de escrituras en RAM:** el módulo ya exporta `ppc_set_mem_write_journal` y
  ModernGekko lo usa en su verificador lockstep (`StaticRecompLockstep.h`);
- **hash de la RAM por retrace en los dos runtimes,** para encontrar el primer fotograma en que
  divergen.

| Hito | Qué funciona | Cómo se valida | Esfuerzo (estimación) |
|---|---|---|---|
| **M0. Mapa y herramientas** | `tools/sdkmap` completo para las funciones de la sección 5; parche de puntos de entrada en DolRecomp; esqueleto CMake que compila en Windows y Linux | Cada dirección con su prueba (registros que toca, posición, cadenas); CI en las dos plataformas | 1-2 semanas |
| **M1. Arranca y lee el disco** | Carga del módulo, despachador, reloj, interrupciones, vectores de excepción, `DVDLow*`, ARAM, SRAM, VI sin imagen (presentación nula) | Las mismas líneas de `OSReport` que ModernGekko; los mismos ficheros leídos y en el mismo orden; la cola de hilos con los 4 hilos de CRI; hashes de RAM iguales hasta el primer evento que dependa del tiempo | 2-4 semanas |
| **M2. Imagen** | Puente GX → aurora; presentación en la copia a XFB | Capturas de los logos y el título contra ModernGekko (`behavior.py`: diferencia de firma similar al ruido entre dos ejecuciones iguales, como en la fase B) | 4-6 semanas |
| **M3. Intro con imagen y sonido** | AX nativo (`0xE2136399`), DMA de AI, salida SDL3; Sofdec y ADX | Vídeo `op.sfd` completo; envolvente de audio y desfase contra ModernGekko (fase B: desfase 0 ms, r ≥ 0,98); misma duración de la intro | 2-4 semanas |
| **M4. Combate jugable** | PAD (SDL3 + aurora), CARD, texturas copiadas de EFB, lecturas de EFB si el juego las usa | `combate1.sav` no vale entre runtimes (es un estado de Dolphin): se llega al combate con un guion de mando desde el arranque y se compara con las capturas de ModernGekko; demo de batalla sin entrada | 3-5 semanas |
| **M5. Deck y release** | Ritmo a 60, rendimiento, empaquetado en RecompLauncher, ajustes (#2) | `make deck-bench` en los mismos escenarios que la fase B; objetivo: velocidad ≥ 0,99 y p5 ≥ 0,95 en demo y combate | 2-4 semanas, más lo que pida la sección 10 |

**Total estimado: 3,5 a 6 meses de trabajo a tiempo parcial.** Es una estimación gruesa: el
puente GX y los detalles del AX son lo menos predecible. ModernGekko sigue siendo la release
hasta que M4 esté validado.

## 13. Riesgos

| Riesgo | Efecto | Mitigación |
|---|---|---|
| Hilos y tiempo: el orden de las interrupciones cambia el orden entre hilos de CRI | Cortes de audio o vídeo, bloqueos | Tiempo virtual determinista; comparar trazas de cambios de hilo con ModernGekko (M1) |
| El puente GX no cubre algo del flujo (copias de EFB usadas como textura, lecturas de EFB, cargas de TMEM precargada) | Gráficos rotos en efectos concretos | Inventario de órdenes por escena con un contador en el puente; `gx_core` como referencia |
| El procesador de aurora asume flujos generados por su API | Hay que parchear aurora | Parches pequeños y propuestos a upstream; aurora es MIT |
| Microcódigo AX distinto (`0xE2136399`) | Audio con filtros o volumen mal | Diferencias acotadas por Dolphin (sección 7); comparar envolventes |
| Código en RAM fuera del DOL | Hace falta intérprete | Inventario en M1 con el diario de escrituras; intérprete de Melee Unlocked si hace falta |
| Mapa del SDK incompleto o con errores | Sustituir la función equivocada | Solo se sustituye lo que tiene al menos dos pruebas independientes (sección 2) |
| Rendimiento: el código traducido no llega a 60 en la demo | Objetivo de la Deck sin cumplir | Sección 10; medir pronto (M1 ya da el coste del despachador sin Dolphin) |
| Windows: compilar el módulo como `.dll` en la máquina del jugador | Retrasa la release de Windows | Fase 4; no bloquea la Deck |
| Dawn es grande (tamaño y tiempo de compilación) | Releases más pesadas | Precompilado de `encounter/dawn` (lo que usa aurora) |

## 14. Licencias

- Gatcha Force: GPL-3.0-or-later.
- Melee Unlocked: GPL-3.0-or-later; sus ficheros de runtime llevan cabecera GPL-2.0-or-later
  (o derivan de Dolphin, GPL-2.0-or-later), compatibles.
- aurora (con su CARD) e imgui: MIT. nod: MIT OR Apache-2.0. Dawn: BSD-3-Clause. SDL3: zlib.
- Nada del código decompilado de Melee (sin licencia) se copia.
- `THIRD-PARTY.md` se actualiza con cada fichero que entre.

## 15. Decisiones (aprobadas el 15-12-2026)

1. **Enfoque aprobado:** DolRecomp como traductor, aurora con un puente a nivel de flujo GX,
   mezclador AX adaptado de Melee Unlocked e hilos del SDK traducidos.
2. **Disco:** nod desde el principio (ISO, RVZ, GCZ). Licencia MIT OR Apache-2.0, apuntada en
   `packaging/THIRD-PARTY.md`.
3. **Tarjeta:** se guarda en `.gci`, un fichero por partida y compatible con la carpeta de
   Dolphin. Se pueden importar imágenes `.raw`.
4. **`GALE01_symbols.txt`:** solo como herramienta de desarrollo, fuera del repo. Lo que se
   guarda en el repo es el mapa de Gotcha Force (direcciones del DOL de Gotcha Force).
5. **Ubicación:** `runtime/` en este repositorio.
6. **Orden de trabajo:** antes del hito M1 va un hito previo de mejoras en la traducción de
   DolRecomp (sección 10: acceso a memoria, orden de bytes y despacho), medidas con
   ModernGekko en la demo. Primero se documentan las opciones con su ganancia estimada y se
   para antes de implementar. Estado y siguiente paso: `docs/ROADMAP.md`.

## 16. Hito 0: mejoras en la traducción

Estado: **hecho el 15-12-2026** para las opciones 1 y 3. Las demás quedan documentadas y sin
implementar. Detalle de las medidas en `docs/ANALISIS.md`, "Hito 0".

### 16.1 De dónde sale el código que compila el módulo

- `prepare` usa el `dolrecomp` de la release. Antes de este hito era el que compila ModernGekko
  desde `lib/ModernGekko/vendor/dolphin/DolRecomp` (otro submódulo, anidado). Sus fuentes
  (`src/`) son idénticos a los de `lib/DolRecomp` (`diff -rq`, sin diferencias).
- Las cabeceras que incluye el C generado (`cpu.h`, `types.h`) y el resto del runtime de CPU
  del módulo (`cpu.c`, `cpu_interpreter_float.c`…) son las de
  `lib/ModernGekko/vendor/dolphin/GXRuntime`. `make dist` las copia a
  `dist/gatcha-force/module/GXRuntime`. La cabecera `src/cpu/cpu.h` de DolRecomp no se usa.
- **Parches sin tocar `lib/`** (`patches/README.md`):
  - `patches/DolRecomp/*.patch`: `make dolrecomp-patched` copia los fuentes de
    `vendor/dolphin/DolRecomp` a `build/dolrecomp-src`, aplica los parches y compila ahí.
    Ese es el `dolrecomp` que lleva ahora la release.
  - `patches/DolRecomp/GXRuntime/*.patch`: `make dist` los aplica sobre la copia de
    `GXRuntime` en `dist/`.
- Las opciones `--semantics fast`, `--profile-generate`/`--profile-use` y `--state-in-memory`
  de DolRecomp **solo funcionan con el backend LLVM**. El backend C, que es el que usa la
  release, no las lee (`src/app/pipeline.c`: solo las copia a los trabajos de LLVM).

### 16.2 Opciones, con la estimación previa a implementar

La estimación sale del perfil por líneas de la demo (`docs/ANALISIS.md`, fase B, sección 6,
variante `o2g`). El módulo es el 70 % del hilo del juego con doble núcleo:
41,02 / (41,02 + 17,27). Si una parte del módulo pesa `p` y se elimina una fracción `f`,
la velocidad se multiplica, como mucho, por `1 / (1 − 0,70 · p · f)`.

| # | Opción | Peso en el perfil | Estimación previa | Qué cambia | Riesgo | Sirve para |
|---|---|---|---|---|---|---|
| 1 | **Acceso a memoria solo de GameCube**: sin la comprobación de MEM2 (`exram`) y sin el diario de escrituras en cada store | `cpu.h:170-300`, 20,9 %. Las líneas 175-190 (`get_ram_ptr`), 13,8 %. La 247 (diario de `mem_write32`), 3,4 % | ×1,05-1,08 (la mitad del 21 %) | Parche de `GXRuntime/include/core/cpu.h` y `-DDOLRECOMP_NO_MEM_WRITE_JOURNAL` en `prepare` | Bajo. En GameCube `exram` es nulo: Dolphin no reserva la región `WII_ONLY` (`Source/Core/Core/HW/Memmap.cpp:118` y `:129`) y ModernGekko copia ese puntero (`StaticRecompCore_Run.cpp:63`). El diario solo lo usa el verificador lockstep de ModernGekko (`StaticRecompLockstep.cpp:60`) | Los dos runtimes: es código del módulo |
| 2 | **RAM en una dirección fija** (o *fastmem*: 4 GB reservados y fallos de página para el hardware) | La comprobación de rango que queda tras la opción 1 | ×1,02-1,04 (después de la 1) | En ModernGekko, la memoria de Dolphin y un manejador de fallos que sepa reanudar código C compilado. En el runtime nativo, `mmap` fijo y la carga de `cpu->ram` como constante | Alto en ModernGekko: el código C no se puede reanudar a mitad de instrucción tras un fallo, como hace el JIT de Dolphin. Bajo en el runtime nativo con dirección fija y comprobación de rango | Solo el runtime nativo |
| 3 | **Llamadas directas entre chunks**: un `bl` a otro chunk llama a `func_<chunk>()` en vez de volver al despachador del runtime | Despacho entre chunks, 6,2 % del módulo. Y en el hilo del juego, Dolphin: `StaticRecompCore::Run` 7,5 %, `ModManager::Dispatch` 1,06 %, `HandlesAddress` 0,54 % e `IsHostCallAddress` 0,48 % del proceso | ×1,10-1,20 | DolRecomp ya lo trae (`emit_cross_chunk_call`, commit `98f77b6`), pero nadie llama a `emit_set_chunk_table` desde que se reescribió el backend LLVM (`f0a86be`; antes iba tras `DOLRECOMP_UNSAFE_DIRECT_CALLS`). Parche: opción `--c-direct-calls`, que `prepare` pasa | Medio. La llamada directa se salta las comprobaciones del despachador: hash del chunk (código automodificable), ganchos de host y mods. En Gotcha Force no hay mods, y ningún chunk falla la verificación en ninguna ejecución medida (`smc_failed=0`). Recursión del host acotada a 24 niveles (`DOLRECOMP_C_MAX_CALL_DEPTH`) | Los dos runtimes. En el nativo, además, ahorra trabajo a su despachador |
| 4 | **Inversión de bytes**: guardar la RAM en little-endian | `types.h`, 10,6 %. El 6,2 % está en `types.h:45` (`__builtin_bswap32`) | ≈ 0 | — | Muy alto: DMA, GPU, DSP y disco leen la RAM en big-endian, en Dolphin y en aurora | — |
| 5 | **`switch` de entrada al chunk** (4096 casos): entrar por el principio de la función | 10,5 % | ×1,03-1,05 | DolRecomp: un punto de entrada por función en vez de un `switch` por chunk. Las llamadas directas aún pasan por el `switch` del chunk destino | Medio-alto: cambia la estructura de todo el C generado | Los dos runtimes |
| 6 | **Coma flotante en línea**: ruta rápida en línea para `fadds`, `fmuls`, `fmadds`…, y el intérprete exacto solo para NaN, infinitos y excepciones activas | `cpu_interpreter_float.c`, 8,6 %, más la comprobación de FP perezosa (`cpu.h:401`), 1,8 % | ×1,03-1,05 | `GXRuntime`: versiones `static inline` de `ni_add`/`ni_mul`/`ni_madd_msub` y de la actualización de FPRF. El redondeo de `fmadds` a simple (`force_25bit_c`) y `fma()` de libm, que sin `-mfma` es una llamada | Medio: la semántica debe seguir siendo exacta (NaN, FPRF, redondeo de 25 bits), o la demo de batalla puede desviarse | Los dos runtimes |
| 7 | **PGO** | — | Desconocida. `-O3`, `-march=znver2` y ThinLTO no ganaron nada (fase B, sección 5) | El PGO de DolRecomp es solo del backend LLVM. El de clang necesita el runtime de perfiles (no está en la toolchain de la release) y un perfil sacado de ejecutar el juego | **Regla de la ISO:** un perfil generado aquí es un dato derivado del juego y no puede ir en la release. Habría que hacerlo en la máquina del jugador, con una ejecución de entrenamiento durante `prepare` | Los dos runtimes |

Sobre la opción 4: en las direcciones más calientes de `types.h:45`, la instrucción anterior es
la carga de la RAM del juego. Ejemplo: en `0x441706a`, `mov (%rcx,%rax,1),%eax` y después
`bswap %eax` (`objdump -d` de la variante `o2g`). El temporizador de `perf` cuenta la muestra
en la instrucción siguiente a la que estaba esperando. Ese 6 % es casi todo espera de memoria,
y `bswap` cuesta un ciclo.

### 16.3 Implementadas y medidas

Orden elegido por relación ganancia/riesgo: la 1 (riesgo bajo y parche pequeño) y la 3 (ya
escrita en DolRecomp, solo había que conectarla).

| Parche | Fichero |
|---|---|
| Opción 1 | `patches/DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch`: con `DOLRECOMP_CPU_GEKKO` (lo define el `generated.h` de GameCube) se quita la rama de MEM2. Con `DOLRECOMP_NO_MEM_WRITE_JOURNAL` se compila sin el diario |
| Opción 3 | `patches/DolRecomp/0001-c-direct-calls.patch`: opción `--c-direct-calls`. Sin ella, el C generado es idéntico al de antes (`diff -rq`). Con ella, 35 367 de los 41 348 `bl` del DOL pasan a ser llamadas directas |
| `prepare` | `src/gatcha-force/main.cpp`: las dos activadas por defecto. `GATCHA_DIRECT_CALLS=0` y `GATCHA_MEM_JOURNAL=1` las desactivan para medir o para usar el verificador lockstep. Las dos quedan en `prepared.txt`, así que cambiarlas fuerza la recompilación |

Medidas en la Deck en la misma sesión, doble núcleo, Vulkan 3x, con el salto del bucle ocioso:

| | Base | Opción 1 (`mem`) | Opciones 1 + 3 (`h0`) |
|---|---|---|---|
| Demo, sin límite de velocidad | 0,798 y 0,802 | 0,951 y 0,957 | **1,219 y 1,227** |
| Demo, con límite (60 FPS) | 0,798 y 0,801 (p5 0,66-0,67) | 0,950 y 0,942 (p5 0,78-0,80) | **0,998 y 0,997** (p5 0,96 y 0,92) |
| Combate, con límite | 1,000 y 0,999 (p5 0,96 y 0,95) | 1,000 y 1,001 (p5 0,99) | **1,000 y 1,000** (p5 0,998) |
| Hilo del juego en el combate | 97 % | 68 % | 57-60 % |
| Demo, **un núcleo** (como la release), con límite | 0,683 | — | **0,983** |
| `.text` del módulo | 67,0 MB | 49,0 MB | — |

**La medida de referencia de la fase B (demo 0,679 y 0,678) no se reproduce:** la base da ahora
0,798-0,802 con el mismo módulo, el mismo estado y los mismos argumentos. En aquella sesión
todos los núcleos de la Deck estaban al 33-61 % y el hilo del juego al 97 %. Hoy están al
10-30 %. Había otra carga en la Deck. Por eso las variantes se comparan con la base medida en
la misma sesión.

**La opción 1 da más de lo estimado** (×1,19 frente a ×1,05-1,08): la llamada indirecta al
diario detrás de cada store obligaba al compilador a dar por perdido todo lo que tuviera de
`CPUState` en registros. Sin ella, el módulo ocupa un 27 % menos. En `func_8025D5E0`, las
llamadas indirectas bajan de 1258 a 884.

**La opción 3 también** (×1,28 sobre la 1, frente a ×1,10-1,20): el despachador de
ModernGekko hace mucho más que el de la prueba de upstream (+2,9 % en Mario Kart DD, según el
mensaje de `98f77b6`).

**Comportamiento igual** (`tools/bench/behavior.py`, capturas cada 0,5 s y audio de Dolphin,
640x528). Solo se compara `h0`, que incluye la opción 1:

| Comparación | Pantallas: diferencia media / p50 | Audio: desfase por ventanas de 5 s | Contadores por fotograma |
|---|---|---|---|
| Arranque 120 s, base contra base | 8,78 / 3,11 | 0 ms, r = 1,000 | iguales |
| Arranque, `h0` contra `h0` | 11,21 / 4,35 | 0 ms, r = 1,000 | iguales |
| Arranque, base contra `h0` (dos parejas) | 9,29 / 2,87 y 9,32 / 3,03 | 0 ms, r ≥ 0,998 | iguales salvo `native` ×0,29 |
| Demo 30 s, base contra base | 9,10 / 5,76 | 0 ms, r = 1,000 | iguales |
| Demo, `h0` contra `h0` | 12,56 / 6,73 | 0 ms, r = 1,000 | iguales (±1 %) |
| Demo, base contra `h0` (dos parejas) | 14,06 / 8,88 y 15,36 / 9,58 | 0 ms, r = 1,000 | iguales salvo `native` ×0,26 |

- En los contadores, `cycles`, `bursts`, `native_exc` y `hook_fb` por fotograma coinciden
  (±1 %), y `smc_failed` y `fallback` siguen en 0. `native` (despachos desde el chasis) baja a
  una cuarta parte: es justo el efecto de las llamadas directas.
- La demo con `h0` difiere de la base algo más que dos ejecuciones iguales entre sí, pero los
  cortes de escena siguen la misma secuencia. La diferencia de posición cabe en la separación
  entre capturas: cada 0,5 s de tiempo real son ~30 fotogramas a velocidad 1,0 y ~24 a 0,8, y
  la base va a 0,8. En el arranque, que va a ~1,0 en las dos, no hay diferencia por encima del
  ruido.

### 16.4 Lo que queda

- Opción 6 (coma flotante en línea) y 5 (`switch`): las siguientes por peso. Necesitan una
  prueba de equivalencia bit a bit contra el intérprete antes de medir.
- Opción 2 (dirección fija): en el runtime nativo, M1.
- Opción 7 (PGO): solo si se resuelve generarlo en la máquina del jugador.
- Proponer los dos parches a upstream: DolRecomp (`--c-direct-calls`) y GXRuntime
  (ModernGekko).
- Si el runtime nativo necesita el diario para invalidar texturas (sección 6.2), hará falta
  una versión en línea (generaciones por bloque) en vez de la llamada por puntero.

## 17. M0 con sustitución de funciones (21-12-2026)

Estado: **M0 cerrado el 25-12-2026: el juego llega al título, al menú principal y a la demo de
combate sin ModernGekko (17.18, con los pendientes).** Rama `runtime/m0`, que sale de `main`.

### 17.1 Enfoque

- Sin emulación de hardware ni CoreTiming (`CLAUDE.md`). El runtime sustituye **funciones del
  SDK** por implementaciones nativas, con los puntos de entrada del parche de DolRecomp
  (sección 3.3), como hacen los ports de Melee.
- Los callbacks del SDK (fin de lectura, retrace, alarmas, AX) los llama el código nativo,
  ejecutando la función traducida desde el runtime: se guarda el estado de la CPU, se pone un
  `lr` centinela y se despacha hasta que vuelve. Solo con `MSR.EE` activo, para respetar las
  secciones críticas de CRI (`OSDisableInterrupts`). El tiempo es el del reloj del host. No hay
  tiempo virtual.
- Se quedan traducidos: los hilos del OS (`OSCreateThread`, `SelectThread`, colas), los
  montículos, MTX, HSD, CRI, la parte de software de AX (voces y bloques de parámetros en RAM),
  CARD (que verá "sin tarjeta" a través de EXI) y la biblioteca GX salvo las funciones de la
  tabla F.
- GX: el puente a nivel de FIFO hacia aurora (sección 6) se mantiene.
- **Red de seguridad:** cualquier acceso de `external_read`/`external_write` que no sea la FIFO
  de GX (`0xCC008000`) para el runtime, con la dirección y el `pc`. Así, una función del SDK que
  toque hardware y no esté sustituida aparece en el primer arranque, en vez de comportarse a
  medias.
- Desarrollo en Windows nativo (MSVC o clang-cl y CMake, clon en `C:\dev\gatcha-force`). Cada
  commit compila también en Linux, comprobado en WSL. En WSL no se prueba la gráfica.

### 17.2 Accesos directos a hardware fuera del SDK

Prueba: `tools/sdkmap/hwregs.py` (registros por función, también a través de punteros globales
como los de GX, y SPR). Fuera del rango del SDK (0x801FE000-0x80233000):

| Funciones | Qué tocan | Tratamiento |
|---|---|---|
| 14 del juego (80027C34…80097560) y 1 de HSD (8024B7CC) | FIFO de GX `0xCC008000` | Puente GX (aprobado) |
| 8023CCF0-8023D4D0 (8 funciones) | EXI canal 2 (`0xCC006828`-`0xCC006838`) y `0xCC003000` | Controlador EXI2 de **MetroTRK**: las cadenas de sus llamadores son `"CALLING EXI2_Init"`, `"cc_read : error reading bytes from EXI2"` (8023218C, 8023206C) y `"MetroTRK for GAMECUBE v2.0"` (8022CE28). Solo se inicializa desde `__start` si hay monitor de depuración: `80003288 bl 8000314C` / `80003290 cmplwi r3,1` / `80003298 bl 80231408` (`InitMetroTRK_BBA` según la firma de Dolphin), y el indicador lo pone `80003140` cuando el campo leído de 0x800000F4 (o de 0x800030E8) vale 4. Esa memoria baja la escribe nuestro cargador con 0, así que no se ejecuta. No hace falta nada |

**Registros especiales de la CPU (SPR) fuera del SDK.** No son periféricos: los guarda el
`CPUState` del módulo (`gqr`, `hid2`) o los pide a `spr_read` (base de tiempo). **Aprobado el
21-12-2026:** la copia de `OSGetTime` de CRI (802A9654) se sustituye por el `OSGetTime` nativo;
GQR y HID2 los sigue gestionando el módulo.

| Función | SPR | Qué es | Tratamiento propuesto |
|---|---|---|---|
| 802A9654 (24 bytes) | `mftb` TBL/TBU | Segunda copia de `OSGetTime` (misma firma de Dolphin), fuera del SDK. La llama CRI desde 8029743C, 8029D3B8 y 802A29F8 | Sustituirla por el mismo `OSGetTime` nativo que 80207040 (pasa a ser una sustitución de función, con el mismo estado de confirmación que la del SDK) |
| 802818C0 → 8027C488, 80289414, 802A96A8, 802A96DC | GQR 914-919 | CRI configura y guarda los registros de cuantización de paired single | Nada: el módulo ya los lleva en `CPUState` |
| 8002A3E4, 801B7528, 801B7B98 | GQR 914-917 | El juego configura los registros de cuantización | Nada, igual que arriba |
| 802A028C → 80284048 | `mfspr HID2` | Lectura de HID2 (paired single y LSQE) | Nada: `CPUState.hid2` |
| 800034AC (7988 bytes, en `.init`) | SRR0/1, SPRG1-3 | Tabla de vectores de MetroTRK; solo la referencia 802314E8 (inicialización de TRK) | Inalcanzable, como el EXI2 de arriba |
| 802642EC → 802641F8 | SRR0/1, SPRG0, GQR | Volcado de contexto de un manejador de aserciones (`"%s in %s on line %d."`) | Solo en un fallo; no hace falta nada |

**Pantalla de la tarjeta.** Tres funciones del juego se sustituyen también, sin ser del SDK ni tocar hardware: 801AF0F4, 801B2080 y 801B27A0
(30-12-2026; `docs/MENU-AJUSTES.md`, «Fase 1»). Con el menú en la tele, también 800FF618 («Fase 2»).

Accesos con la base pasada como argumento entre funciones no los ve el script. Los cubre la red
de seguridad de 17.1.

El cargador del arranque (secciones del DOL, BSS, FST y memoria baja que dejan el IPL y el
apploader) escribe RAM. No es emulación de hardware ni usa ningún IPL. Cada campo se documenta
con su fuente al implementarlo.

### 17.3 Cómo se confirma una dirección

Hacen falta dos pruebas independientes de entre estas cinco. Las cuatro primeras son sobre el DOL
de Gotcha Force; la quinta, sobre una ejecución en ModernGekko:
1. **Orden:** alineamiento por tamaño y orden con Melee (`GALE01_symbols.txt`: solo nombre,
   dirección y tamaño, sin bytes), con `align.py` (anclas en todo el DOL) o con `orden.py` en
   bloques acotados entre funciones ya identificadas (`GG4E08-bloques.txt`). Tamaño idéntico, o
   con ¹ si difiere menos del 25 %.
2. **Cadena** que nombra la función (`GG4E08-cadenas.txt`; `confirma.py` comprueba que la
   función la referencia).
3. **Hardware:** la función toca registros o SPR de su propio bloque, según `hwregs.py` y el
   mapa de Dolphin (`lib/ModernGekko/vendor/dolphin/Source/Core/Core/HW/`, `VideoCommon/`,
   `PowerPC/Gekko.h`; la tabla está en `confirma.py`). Variantes aprobadas una a una: las
   funciones de caché por sus instrucciones; `OSInitAlarm` por la excepción cuyo manejador
   instala (23-12-2026); `OSLoadContext` por la vuelta de excepción con los registros cargados
   de r3 en las posiciones de `OSContext.h` (24-12-2026, 17.12).
4. **Firma de Dolphin:** `sigdb.py` calcula la suma de Dolphin (`SignatureDB.cpp`,
   `ComputeCodeChecksum`: opcodes sin los operandos que cambian entre compilaciones) y la busca
   en `totaldb.dsy`. Cuenta si el nombre sale en una sola dirección, con el mismo tamaño y al
   menos 32 bytes: las funciones más cortas chocan (todos los `mtspr; blr` dan `PPCMtwpar`).
   La base es de Dolphin (GPL-2.0-or-later); de dónde se descarga, en 17.5. Es una herramienta
   de desarrollo, como `GALE01_symbols.txt`, y ni ella ni su salida van en una release.
   Aceptada como cuarta prueba el 21-12-2026, con estas condiciones.
5. **Traza en ModernGekko** (aceptada el 21-12-2026): el comportamiento observado al ejecutar el
   juego, comprobado con un criterio propio de la firma de la función (17.9). Solo cuenta donde
   hay otra prueba en la misma dirección: la traza sola no basta.

En las funciones de caché, la prueba 3 son sus instrucciones (`dcbst`, `dcbf`, `dcbi`, `icbi` y
el `sc` final), y en `GXPokeDstAlpha`, `GXPokeDither` y `GXPokeZMode`, el registro exacto de PE.

**Descartes**, que la tabla anota con su motivo:
- una prueba de orden de F en una dirección cuya cadena o traza la identifica como otra función;
- una prueba de orden de F en una dirección, si F tiene en otra dos pruebas y una es cadena o
  traza;
- una candidata que toca su bloque pero no su registro exacto, o a la que le faltan las
  instrucciones esperadas.

`tools/sdkmap/confirma.py` junta las cinco y da el estado: **C** = dos pruebas distintas en la
misma dirección y ninguna en otra; **1** = una; **N** = ninguna; **X** = conflicto (pruebas en
direcciones distintas, o una dirección con pruebas para dos nombres). Solo se sustituyen las C.
Las demás se confirman antes de usarlas.

Las funciones se cortan con `funcs.functions(fine=True)` (también tras un `blr` seguido de
`mflr r0` o de una dirección que el código carga con `lis`/`addi`): 11 829 funciones frente a
11 661. Así salen, por ejemplo, `__OSUnmaskInterrupts` (80203C04, 136 bytes) y
`__OSDispatchInterrupt` (80203C8C, 836 bytes), que el corte normal juntaba. `align.py` sigue con
el corte normal y da lo mismo que antes (253 anclas, 438 emparejadas).

**Erratas del apéndice A:**
- `8020D4FC` es `DVDReadAsyncPrio`, no `DVDInit` (cadena, firma y orden).
- `8020D438` no es `DVDReadAsyncPrio`: solo llama a `8020D2D8`, que es recursiva (rutas de la
  FST).
- `DVDInit` es 8020D798 según la firma y los registros DI. Las dos pruebas de orden, que fallan
  en ese bloque, se descartan con la traza y la cadena (17.9).
- `80203C04` es `__OSUnmaskInterrupts` (C: orden y firma), no `__OSDispatchInterrupt`, que está
  en 80203C8C (firma, 836 bytes, lee `PI_INTERRUPT_CAUSE`).

### 17.4 Funciones a sustituir para llegar al título, en orden

La lista completa, con dirección, estado y pruebas de cada función, está en
**`docs/SDK-GG4E08.md`** (generada con `confirma.py`; la lista de entrada es
`tools/sdkmap/GG4E08-m0.txt`). Resumen por paso:

| Paso | Qué | Funciones | C | 1 | N | X |
|---|---|---|---|---|---|---|
| 1 | Esqueleto: `runtime/` con CMake, aurora (MIT; trae Dawn, SDL3 y nod), `runtime/third_party/GXRuntime` con los parches 0001 y 0002, `THIRD-PARTY.md`, `tools/win/build.ps1`. Windows nativo; compila en Linux | — | | | | |
| 2 | Parche de puntos de entrada de DolRecomp (`patches/DolRecomp/0002-entry-hooks.patch`), carga del módulo, despachador, cargador del DOL y de la FST con nod, llamada nativa a código traducido | — | | | | |
| 3 | Consola y arranque del OS: `OSReport`, `OSPanic`, inicio de audio, interrupciones, protección de memoria, SRAM, caché; EXI "sin dispositivos"; SI "sin mandos" | 65 | 54 | 9 | 0 | 2 |
| 4 | Tiempo y alarmas (reloj del host) | 7 | 5 | 2 | 0 | 0 |
| 5 | Disco sobre nod | 17 | 9 | 5 | 0 | 3 |
| 6 | VI sobre aurora (60 Hz de la ventana) | 13 | 9 | 4 | 0 | 0 |
| 7 | Puente GX y las funciones de GX que tocan CP, PE o PI | 19 | 12 | 3 | 1 | 3 |
| 8 | AI/DSP/AX mudos (callback de AX cada 5 ms de reloj del host, sin mezcla, donde irá el mezclador) y ARAM | 34 | 25 | 6 | 3 | 0 |
| | **Total** | **155** | **114** | **29** | **4** | **8** |

Lo que el paso 0 cambia del plan:
- **No están en el DOL** (el enlazador las quitó): `OSSetPeriodicAlarm`, `GXSetDrawSync`,
  `GXReadDrawSync`, `GXSetDrawDone`, `GXBeginDisplayList` y `GXEndDisplayList`. El juego no
  crea listas de visualización redirigiendo el gather pipe, y el dibujo se sincroniza con
  `GXDrawDone`/`GXWaitDrawDone` y los callbacks de token y de fin de dibujo.
- **Las internas no se sustituyen:** `DVDLow*`, la máquina de estados de DVD,
  `__DVDInterruptHandler`, `__VIRetraceHandler`, `SIInterruptHandler`, `__DSPHandler`,
  `__ARHandler`, `InsertAlarm`, `DecrementerExceptionCallback`, `SetInterruptMask`,
  `__OSDispatchInterrupt`… tocan hardware, pero solo las llaman funciones de la lista. Dejan
  de ejecutarse al sustituir a sus llamadoras; si alguna se ejecuta, la para la red de
  seguridad.
- **`GXInit`** (80224094, C) toca CP directamente, pero también prepara el estado de software de
  GX en RAM que usa el resto de la biblioteca traducida. En el paso 7 se decide entre
  sustituirla entera (llamando a la `__GXInitGX` traducida) o solo a sus llamadas con hardware.
  Se trae a revisión antes de escribirla.

### 17.5 Paso 0: hecho (21-12-2026)

- Herramientas nuevas en `tools/sdkmap/`: `hwregs.py`, `zone.py`, `sigdb.py`, `orden.py` y
  `confirma.py`, más los datos `GG4E08-m0.txt`, `GG4E08-bloques.txt` y `GG4E08-cadenas.txt`.
  `funcs.py` tiene el modo fino; su salida por defecto no cambia.
- **`GALE01_symbols.txt`** (solo desarrollo, fuera del repo, decisión 4): viene de Melee
  Unlocked, `https://github.com/Hero88go/melee-unlocked`, fichero `port/recomp/GALE01_symbols.txt`
  en el commit `33acc95ece7fb945d1578cc7765484854d2268ec` (el `HEAD` del 21-12-2026). Se
  descarga con:

  ```
  mkdir -p ~/.local/share/gatcha-force-dev
  curl -fsSL -o ~/.local/share/gatcha-force-dev/GALE01_symbols.txt \
    https://raw.githubusercontent.com/Hero88go/melee-unlocked/33acc95ece7fb945d1578cc7765484854d2268ec/port/recomp/GALE01_symbols.txt
  ```

  35 270 líneas, sha256 `3bd42223ca10de711e8467730c508e85dd9a2c22cca58d34df77a6947d5f16ed`.
  Con él, `align.py` da 253 anclas y 438 emparejadas, lo mismo que en la sección 2.
- **`totaldb.dsy`** (firmas de Dolphin, GPL-2.0-or-later; solo desarrollo, fuera del repo): viene
  de Dolphin upstream, `https://github.com/dolphin-emu/dolphin`, fichero `Data/Sys/totaldb.dsy`.
  El último commit que lo cambia es `b4b80e1be97781ceb5f7581abd854588252e867c` (19-11-2017), y
  en `master` del 21-12-2026 (`ff4754bc25541bc47513dd09823c6aee5bc133ac`) es el mismo fichero.
  Se descarga con:

  ```
  curl -fsSL -o ~/.local/share/gatcha-force-dev/totaldb.dsy \
    https://raw.githubusercontent.com/dolphin-emu/dolphin/b4b80e1be97781ceb5f7581abd854588252e867c/Data/Sys/totaldb.dsy
  ```

  sha256 `09fb4a167946dbdfee5890c0f027e40b3eacbb6cc5ee9184adeb9d1a81c2c0aa`, idéntico a la copia
  de `lib/ModernGekko/vendor/dolphin/Data/Sys/`. Las herramientas no dependen del submódulo:
  la base se les pasa como argumento.
- Inventario de las funciones del SDK que llaman el juego, CRI y HSD: no hace falta para
  confirmar direcciones. Las funciones de la lista que el juego no use simplemente no se
  ejecutarán. Se mide en el primer arranque del paso 3 con un contador por sustitución.

### 17.5.1 Paso 1: hecho (21-12-2026)

- **aurora** es el submódulo `lib/aurora`, fijado en `f77492f74b0a81895511220bafa6bdc7e8bb9734`.
  Se integra con `add_subdirectory(... EXCLUDE_FROM_ALL)` y las opciones `AURORA_ENABLE_GX` y
  `AURORA_ENABLE_DVD` activadas; CARD, THP, RmlUi, ejemplos y pruebas desactivados. Al
  configurar descarga Dawn, SDL3, nod y el resto de sus dependencias, en las versiones que fija
  (`packaging/THIRD-PARTY.md`).
- **SDL3:** en Windows, aurora usa un paquete precompilado, enlazado como DLL. En Linux lo
  compila desde las fuentes y necesita las cabeceras de desarrollo que pide SDL, las mismas que
  instala `.github/workflows/runtime.yml`. En WSL, si falta `libxss-dev`, se puede comprobar la
  compilación con `-DSDL_X11_XSCRNSAVER=OFF`, solo en la línea de órdenes.
- **`runtime/third_party/GXRuntime`:** copia con los parches 0001 y 0002 aplicados; la procedencia
  está en su `README.md`. El destino `gxruntime_check` compila sus fuentes en las dos
  plataformas; el runtime solo usa sus cabeceras (`CPUState`).
- **`gatcha-runtime`** (`runtime/src/main.cpp`): abre la ventana de aurora y la borra con un color
  liso cada fotograma; `--frames N` la cierra sola tras N fotogramas, para las pruebas.
- **Comprobado:**
  - Windows (aurora informa "Microsoft Windows 10.0 build 26300"), `tools/win/build.ps1` con MSVC 19.44 y con clang-cl 19.1.5: D3D12
    sobre la RTX 3060 Ti, ventana 1280×960, 400 fotogramas y salida normal.
  - Linux (WSL, Ubuntu, gcc 13.3, CMake 3.28, Ninja): compila y enlaza sin bibliotecas sin
    resolver (`ldd`). En WSL no se prueba la gráfica.

### 17.7 Paso 2: arranque sin IPL

**Piezas** (todo dentro de la carpeta de compilación, a partir de la ISO del jugador; se activa
configurando `runtime/` con `-DGATCHA_ISO=<imagen>`):
1. `runtime/cmake/DolRecompPatched.cmake`: copia `lib/DolRecomp` (`git archive` de su commit) y
   aplica `patches/DolRecomp/*.patch` con `git apply`. Nada de ModernGekko.
2. `gatcha-dol` (`runtime/tools/gatcha_dol.cpp`): saca `main.dol` del disco con nod y escribe
   `dol_info.h` (tamaño y FNV-1a de 64 bits).
3. DolRecomp traduce con `--c-direct-calls --entry-hooks runtime/sdk/GG4E08-hooks.txt`. La lista
   la genera `tools/sdkmap/hooks.py` desde `docs/SDK-GG4E08.md`: las funciones en estado C (114
   en el paso 2, 115 desde el paso 3) más `802A9654` (17.2).
4. `runtime/module`: el C generado, GXRuntime y `module_glue.c` en una biblioteca estática
   enlazada en `gatcha-runtime`.

**Parche `patches/DolRecomp/0002-entry-hooks.patch`.** No emite `dolrecomp_dispatch_replacement`
como proponía la sección 3.3. Emite la comprobación que el despachador generado ya hace en cada
salto (`dolrecomp_call`: `if (ctx->host_call && ppc_host_call(ctx, address)) return 1;`). Así
el runtime atiende las dos vías con una sola función: el gancho de `CPUState.host_call`. Si la
sustituye, ejecuta la función nativa y pone `pc` (normalmente en `lr`).

**El runtime atiende** (`runtime/src/guest.cpp`):
- `instruction_fallback`, lo que DolRecomp no traduce (313 sitios en el DOL de GG4E08):
  `mfspr`/`mtspr` de SPRG, HID0/1, BAT, PMC, L2CR, WPAR, DEC…; `mftb`; operaciones de caché
  (`dcbi`, `icbi`, `dcbst`, `dcbf`), que en el host no hacen nada. Tras ejecutarla avanza `pc`:
  el código generado vuelve al despachador con `pc` en la propia instrucción.
- La base de tiempo (TBL/TBU) a 40,5 MHz con el reloj del host.
- La red de seguridad: cualquier `external_read`/`external_write`, una DMA de la caché
  bloqueada, una instrucción desconocida, un salto sin código traducido o una excepción paran el
  runtime. El informe da el motivo, `pc`, `lr`, la última función del SDK enganchada y las
  llamadas a cada gancho.
- El módulo comprueba al arrancar que el `main.dol` del disco es el que se tradujo.

**Sin IPL: qué deja en memoria el arranque.** Dolphin no rellena la memoria baja por su cuenta:
ejecuta el apploader del disco (`Boot_BS2Emu.cpp`, `RunApploader`). Aquí no hay intérprete
general (GXRuntime solo trae las ayudas de coma flotante), y además el apploader lee un registro
de SI (`CC006430`, en `812002E0`). Por eso el cargador hace en nativo lo que hace el apploader de
esta ISO (`2003/04/17`, entrada `81200258`, 0x1954 bytes de código).

Se ha analizado con `tools/boot/lowmem.py`, que lleva un decodificador mínimo de PowerPC
(`tools/boot/ppcmini.py`):

```
python3 tools/boot/lowmem.py apploader "iso/Gotcha Force (USA).iso" --all
```

| Dirección | Valor | Instrucciones del apploader |
|---|---|---|
| `800000E8` | bi2[0x00] (tamaño del monitor de depuración) | `8120087C`-`81200884` |
| `800000EC` | `(0x80000000 + [0x80000028] - [E8]) & ~0x1F` | `8120088C`-`812008A4` |
| `800000F0` | bi2[0x04] (memoria simulada); si es 0, la física; si pasa de la física, la física | `812008A8`-`812008B0`, `81200944`-`8120095C`, `812009F4`-`81200A30` |
| FST | si `[F0]` < memoria: `(0x80000000 + [F0] - fst_max) & ~0x1F`; si no, `([EC] - fst_max) & ~0x1F` | `812009D4`-`812009EC`, `81200A34`-`81200A48` |
| `800000F4` | FST − 0x2000; se copian ahí los 0x2000 bytes de bi2 | `81200A4C`-`81200A74` |
| `800030EC` | si es 0, el desplazamiento del DOL (boot.bin 0x420) | `81200A90`-`81200AA8` |
| Secciones del DOL | cada una, `align32(tamaño)` bytes desde `[30EC] + desplazamiento`; las de desplazamiento 0 no existen | `81200D74`-`81200DB0` |
| FST | `align32(tamaño)` bytes desde boot.bin 0x424, si `[30EC]` < desplazamiento de la FST | `81200AB4`-`81200AC4`, `81200F40`-`81200F5C` |
| `800030D4` | suma de `align32` de las 18 secciones, más `align32` de la FST si se cargó | `81200530`, `81200C00`-`81200C2C` |
| `800030E4` | botones del mando al arrancar, que el apploader lee de SI: 0 (el M0 va sin mandos) | `81200FE4`-`81200FF8` |
| `80000020`-`8000003C` | `0D15EA5E`, 1, arena baja 0, arena alta = FST, FST, `fst_max` | `81200728` (llamada en `81200FD4`) |

Lo que escribe el IPL sale de `SetupGCMemory`, `EmulatedBS2_GC`, `SetupMSR`, `SetupHID` y
`SetupBAT` (`Boot_BS2Emu.cpp`):
- la cabecera del disco en `80000000`;
- memoria física, tipo de consola (`LatestDevkit`, igual que Dolphin, para poder comparar);
- vídeo NTSC, ARAM de 16 MiB, relojes;
- `rfi` en `0x300`, `0x800` y `0xC00`;
- la hora en `800030D8`;
- MSR `0x2032`, HID0, HID2, las BAT y `r1`/`r2`/`r13`.

En GG4E08 el FST mide 0x59 bytes (3 ficheros: `afs_data.afs`, `opening.bnr`,
`poq_adx_usa.afs`) y queda en `817FFFA0`; bi2, en `817FDFA0`.

**Resultado (21-12-2026, Windows, clang-cl 19.1.5).**
- DolRecomp, compilado desde `lib/DolRecomp` con los parches 0001 y 0002, genera en Windows el
  mismo C que en Linux: los 172 chunks y `generated.h` son idénticos salvo los finales de línea
  (CRLF).
- El arranque carga 3 888 672 bytes del DOL, la FST de 89 bytes en `817FFFA0` y bi2 en
  `817FDFA0`, y salta a `80003154`.
- Tras 896 despachos (0,7 ms) se para en la primera escritura a hardware:
  `CC003004` (máscara de interrupciones de PI) = `000000F0`, en `pc 80203878`, dentro de
  `__OSInterruptInit` (`80203830`, estado C), llamada desde `801FEF34` (OSInit).
- Antes pasa por `ICFlashInvalidate`, `__OSGetSystemTime`, `OSGetTime` y `ICInvalidateRange`
  (3 llamadas).
- El paso 3 empieza por ahí.

### 17.8 Paso 3: consola y arranque del OS

**Cómo se sustituye** (`runtime/src/sdk/`):
- `table.cpp` junta las funciones nativas por nombre. Al arrancar, `Guest` las asigna a los
  ganchos de `GG4E08-hooks.txt`; un nombre que no está en la lista para el runtime al arrancar (solo entran
  las de estado C).
- Al entrar en un gancho con función nativa, el runtime la ejecuta con los registros del guest
  (argumentos en `r3`…, resultado en `r3`) y vuelve a `lr`.
- Cuando el original llama a otra función que no se sustituye (`OSRegisterVersion`,
  `__OSSetInterruptHandler`, `OSRegisterResetFunction`…), la nativa la llama en el guest
  (`Guest::call`, con `lr` centinela `FFFF0000`). La dirección sale del propio `bl` del original,
  que se cita en el comentario; no es una sustitución y no pasa por el mapa.
- Cada nativa cita, por rangos de direcciones, qué hace el original y qué se quita (los accesos
  a hardware). Se mantiene en RAM todo lo que el resto del SDK lee.

**Funciones nativas** (todas en estado C):

| Función | Qué hace la nativa |
|---|---|
| `OSReport`, `OSPanic` | `printf` sobre los argumentos variables de la EABI (`format.cpp`); `OSPanic` para el runtime |
| `__OSMaskInterrupts`, `__OSUnmaskInterrupts` | solo las máscaras de `800000C4` |
| `__OSInterruptInit` | tabla de manejadores en `80003040`, máscaras a 0, todo enmascarado y el manejador de la excepción 4; sin PI |
| `__OSInitMemoryProtection` | manejadores de MI, `OSRegisterResetFunction`, máscaras; sin registros de MI ni BAT |
| `OSGetResetCode` | 0 (arranque en frío), o `0x80000000` si `800030E2` no es 0 |
| `__OSInitSram` | SRAM por defecto propia (inglés, estéreo, sin tarjetas, suma de control correcta) y `OSSetGbsMode(OSGetGbsMode())` |
| `__OSInitAudioSystem` | solo la copia de `81000000` en ArenaHi−128 que deja el original; sin DSP |
| `DCEnable`, `DCInvalidateRange`, `DCFlushRange`, `ICInvalidateRange`, `ICFlashInvalidate`, `ICEnable`, `LCDisable` | nada: memoria coherente y código traducido |
| `EXIInit`, `EXIProbe`, `EXIProbeEx`, `EXIAttach`, `EXIGetID` | bus vacío: manejadores registrados, sin dispositivos |
| `SIInit`, `SISetXY`, `SIGetType` | sin mandos: tipo "sin respuesta" (8) en los cuatro canales, copia del registro de sondeo en RAM |

**`OSGetResetCode`, añadida al mapa.** No estaba en la lista del M0 y el arranque llegó a ella
(`ClearArena`, en `OSInit`, la llama en `801FEC50`). Queda en estado C con dos pruebas:
- orden: nuevo bloque `OSRegisterResetFunction…OSGetResetButtonState` (`802046E8`-`80204F2C`)
  en `GG4E08-bloques.txt`, con tamaño idéntico (48 bytes):
  ```
  python3 tools/sdkmap/orden.py <main.dol> GALE01_symbols.txt OSRegisterResetFunction OSGetResetSwitchState 802046E8 80204F40
  OSResetSystem                      616 | 802048B8   696 ¹
  OSGetResetCode                      48 | 80204B70    48 =
  __OSResetSWInterruptHandler        244 | 80204BA0   244 =
  ```
- hardware: lee `CC003024`, el código de reset de PI (`ProcessorInterface.h` de Dolphin).

El mapa pasa a 156 funciones: C 115, 1 29, N 4, X 8.

**Tipo de consola configurable:** `--console devkit|retail|0xVALOR` (por defecto `retail`
desde el 25-12-2026, 17.18; hasta entonces `devkit`,
`0x10000006`). Con `retail` (3) el arranque llega a la misma parada. Al terminar el M0 se
compara otra vez para decidir el valor por defecto.

**Resultado (21-12-2026, Windows, clang-cl).** El OS arranca e imprime lo mismo que en una
GameCube de desarrollo:

```
<< Dolphin SDK - EXI	release build: Apr 17 2003 12:33:17 (0x2301) >>
<< Dolphin SDK - SI	release build: Apr 17 2003 12:33:19 (0x2301) >>

Dolphin OS
Kernel built : Apr 17 2003 12:33:06
Console Type : Development HW3 (10000006)
Memory 24 MB
Arena : 0x8044d540 - 0x817fffa0
<< Dolphin SDK - OS	release build: Apr 17 2003 12:33:06 (0x2301) >>
<< Dolphin SDK - DVD	release build: Apr 22 2003 15:49:00 (0x2301) >>

[gatcha] PARADA: escritura de hardware sin sustituir: CC006000 (DI), 4 bytes, valor 0000002A
  pc 8020D804  lr 8020D7FC
```

Tras 25 774 despachos (12 ms) se para en la primera escritura a DI, dentro de `DVDInit`
(`8020D798`, llamada desde `OSInit` en `801FF11C`). `DVDInit` es del paso 5 y es uno de los 8
conflictos: se resuelve con la prueba dinámica antes de sustituirla. `OSGetTime` y
`__OSGetSystemTime` (paso 4) todavía funcionan con el código original, que lee la base de tiempo
del host.

### 17.9 Prueba dinámica en ModernGekko (21-12-2026)

Antes del paso 4, una ejecución de ModernGekko (solo como referencia, en el PC) para resolver los
8 conflictos y revisar las 4 sin localizar, las 29 de una prueba y las del paso 4.

**Herramienta:** `tools/trazasdk` (uso en su README).
- Es un mod de ModernGekko con ganchos de entrada y de retorno, y se carga con `--mods`.
- No cambia el submódulo ni el juego, y no entra en ninguna release.
- Anota 47 direcciones: argumentos, `lr`, pila, valor devuelto, 64 bytes de los punteros y el
  hash de los búferes leídos hasta que llegan los datos.
- La traza se queda en `build/trazas/`.
- En 120 s el juego pasa la intro y llega al menú.

**Criterios** (`tools/trazasdk/analiza.py`). Las firmas y estructuras salen de las cabeceras del
SDK de aurora (`DVDFileInfo`, `DVDCommandBlock`, `OSAlarm`, `__OS_INTERRUPT_PI_RSW`); los ficheros,
de la ISO del jugador. Solo da la prueba si se cumple en todas las llamadas:
- `DVDOpen`: la ruta es un fichero de la FST, devuelve TRUE y `length` es el tamaño del fichero.
- `DVDReadAsyncPrio`: devuelve TRUE y los datos llegan después; son los del fichero en la ISO.
- `DVDGetCommandBlockStatus`: devuelve el `state` del bloque de una lectura en curso.
- `DVDInit`: se llama antes que cualquier otra función de disco.
- `__OSSetInterruptHandler`: cada llamada devuelve el manejador anterior.
- `__OSUnlockSramEx`: cierra un `__OSLockSramEx`.
- `OSCreateAlarm`: deja `handler` y `tag` a 0, y esa alarma pasa a `OSSetAlarm`.
- `SISetCommand`: la orden de sondeo del mando (`CMD_DIRECT`, Dolphin).

No dan prueba las funciones que solo se ven llamadas sin nada propio que comprobar. Tampoco cuenta
que una función no aparezca: el JIT puede seguir un `bl` sin pasar por el gancho.

**Resultado:** de C 115, 1 29, N 4, X 8 a **C 128, 1 24, N 4, X 0**. El detalle está en
`docs/SDK-GG4E08.md`.
- Conflictos resueltos:
  - `DVDInit` 8020D798, `DVDReadAsyncPrio` 8020D4FC y `DVDReadPrio` 8020D5EC (esta queda con una
    prueba);
  - `DCStoreRange` 80200660 y `DCFlushRangeNoSync` 80200690, por sus instrucciones;
  - `GXPokeDstAlpha` 8022732C, `GXPokeDither` 80227350 y `GXPokeZMode` 80227368, por su registro
    exacto.
- Confirmadas por traza: `DVDOpen`, `DVDGetCommandBlockStatus`, `__OSSetInterruptHandler`,
  `__OSUnlockSramEx`, `OSCreateAlarm` y `SISetCommand`.
- Ninguna de las 115 que ya eran C cambia de estado ni de dirección.
- Paso 4:
  - confirmadas: `OSGetTime`, `OSGetTick`, `__OSGetSystemTime`, `OSSetAlarm`, `OSCancelAlarm` y
    `OSCreateAlarm`;
  - con una sola prueba: `OSInitAlarm` (801FF5DC, orden). Se llama pronto, desde 8020C0AC, pero la
    traza no tiene nada propio que comprobar. Confirmada el 23-12-2026 con una segunda prueba
    estática: instala el manejador de la excepción 8 (decrementador), `li r3,8` y `bl` a
    `__OSSetExceptionHandler` (801FF5E0-801FF614).

### 17.10 Paso 4: tiempo y alarmas (23-12-2026)

Sin decrementador, sin su excepción y sin cola sobre tiempo virtual. Código en
`runtime/src/sdk/alarm.cpp` y `runtime/src/guest.cpp` (`service_events`, `deliver_alarm`,
`idle_wait`).

**Tiempo.** `OSGetTime` (80207040), su copia de CRI (802A9654, aprobada en 17.2), `OSGetTick`
(80207058) y `__OSGetSystemTime` (80207060) son nativas: la base de tiempo es el reloj monotónico
del host pasado a la frecuencia de la consola (40,5 MHz), más el desfase de `0x800030D8` en
`__OSGetSystemTime`, como el original (80207084-80207094).

**Alarmas.** `OSInitAlarm` (801FF5DC), `OSCreateAlarm` (801FF628), `OSSetAlarm` (801FF888) y
`OSCancelAlarm` (801FF8F0) son nativas y guardan la alarma en una cola del runtime ordenada por
hora de disparo. Los campos de `OSAlarm` en memoria del juego (handler, fire, periodo) se escriben
igual que el original, para quien los lea. En este DOL no hay `OSSetPeriodicAlarm` ni
`OSSetAbsAlarm`; `InsertAlarm` (801FF638) solo lo llaman `OSSetAlarm` y el manejador del
decrementador, y el decrementador solo lo escriben las funciones de alarmas (`SetTimer`,
801FEA0C). Con las cuatro nativas, la cola del SDK no se usa.

**Cuándo salta un manejador.** En el hilo de la CPU, en el punto seguro del bucle principal: entre
dos despachos, con todo el estado en `CPUState` y `pc` en una instrucción entera. Se mira cada 64
despachos y siempre en el bucle de espera de `SelectThread` (80206350), y solo con `MSR[EE]`
activo, así que las secciones críticas del SDK (`OSDisableInterrupts`) se respetan. Una alarma por
vez, como `DecrementerExceptionCallback` (801FFA0C): se guarda el estado en el contexto actual con
`OS_CONTEXT_STATE_EXC`, se ejecuta la misma secuencia del SDK (`OSDisableScheduler`, contexto de
excepción en la pila, `handler(alarm, context)`, `OSEnableScheduler`) y se sigue con
`__OSReschedule` y `OSLoadContext` sin anidar. Detalle de los hilos en la propuesta aprobada el
22-12-2026.

**Espera sin consumir CPU.** En el bucle de espera (pc 80206350, `RunQueueBits` = 0, EE activo)
el hilo del host duerme en una variable de condición hasta la siguiente alarma, un aviso de otro
hilo (`Guest::wake`, para los callbacks de disco y vídeo de los pasos siguientes) o 20 ms como
mucho, para ver el cierre de la ventana. `--sin-espera` lo desactiva para comparar.

**Paradas del host.** Límite: **50 ms**. Si entre dos pasos por el punto seguro pasan más de 50 ms
que el runtime no ha dormido (ventana arrastrada, depurador, tirón), la base de tiempo se corre
hacia delante lo que sobra: para el juego, la parada dura 50 ms. Solo vencen las alarmas de esos
50 ms, no las de toda la parada. Son 3 cuadros a 60 Hz: tapa un tirón normal sin que el juego note
un salto, y una parada larga no dispara de golpe los plazos que el juego no ha podido esperar. El
reloj del juego se queda atrás del de pared lo que dure la parada menos 50 ms; nada del juego
depende de la hora de pared (la fecha del RTC es del paso de SRAM).

**Medidas** (Windows, clang-cl, `--prueba-alarmas`). El arranque normal se para en `DVDInit`
(paso 5) antes de que el juego use alarmas, así que la prueba entra ahí, con `OSInit` ya hecho:
programa alarmas con `OSSetAlarm` nativo, deja la CPU en el bucle de espera del SDK y mide.

| Prueba | Con espera (por defecto) | `--sin-espera` (antes) |
|---|---|---|
| Precisión: 36 alarmas de 1 ms a 2 s | retraso medio 0,22-0,25 ms, máximo 0,53 ms (con temporizador de alta resolución, 24-12-2026) | medio 0,002 ms, máximo 0,005 ms |
| Reposo de 5 s: CPU del proceso | 0,9 % de un núcleo (hilo del juego 0,0 %) | 100,3 % (hilo del juego 100 %) |
| Parada de 500 ms con 20 alarmas de 10 a 200 ms | 1 parada detectada, 450,6 ms descontados; retraso máximo 39,7 ms; como mucho 5 en el mismo ms | igual |

El retraso con espera depende de cómo duerme el hilo. La primera medida (0,72 ms de media, 1,74
como mucho) salió así porque otro programa del sistema había subido la resolución del reloj de
Windows; sin eso, con la variable de condición, era de 8 ms de media y 15,6 ms como mucho (el tic
por defecto). Desde el 24-12-2026 la espera en Windows usa un temporizador de alta resolución
(`CreateWaitableTimerExW` con `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`) y un evento para los
avisos, y da lo de la tabla sin depender de otros programas. En Linux sigue la variable de
condición. En la
parada, las 5 alarmas que caen en los 50 ms permitidos saltan seguidas al volver; las otras 15
siguen con su separación de 10 ms.

**Lo que espera el juego.** En la traza de ModernGekko (17.9) el juego solo programa una alarma:
`OSSetAlarm` de 405 000 000 ticks (10 s) desde 8020C580, con el manejador 8020C420, el plazo de
vigilancia del disco; se cancela después de cada lectura. 1,7 ms sobre 10 s es un 0,02 %. El
ritmo de 60 Hz no va por alarmas (es VI, paso 6).

**Accesos al decrementador.** Si código no sustituido lee o escribe el decrementador, el runtime
se para. Fuera del SDK hay dos: `mfdec` en 802311AC y `mtdec` en 80231288, en la misma zona
(pendientes de aprobación uno a uno si se llega a ellos; en el arranque actual no se ejecutan).

**FPU perezosa.** El SDK cambia la FPU entre hilos de forma perezosa con la excepción "FPU no
disponible": `OSLoadContext` no restaura los FPR y el primer uso de coma flotante con `MSR[FP]` = 0
salta a su manejador. GXRuntime genera esa excepción y el runtime se para con ella. Alrededor de
los manejadores de alarma el runtime guarda y restaura la FPU en el host, así que no aparece aquí;
en el primer cambio de hilo real (pasos siguientes) sí puede. Propuesta pendiente de aprobación:
cambio de FPU nativo e inmediato en `OSLoadContext`/`OSSaveContext`.

### 17.11 Paso 5: disco con nod (23-12-2026)

Código en `runtime/src/sdk/dvd.cpp` y `runtime/src/guest.cpp` (`dvd_submit`, `deliver_dvd`,
`deliver_interrupt`). Sin DI emulado: las funciones del SDK que hablan con DI o con su cola de
órdenes se sustituyen; lo que es software sobre la RAM sigue traducido.

| Función | Tratamiento |
|---|---|
| `DVDInit` (8020D798) | Nativa: lo mismo que el original (versión, `__DVDFSInit`, cola de espera, 8020C07C, BootInfo, manejador de la interrupción 21, cola de hilos) sin las escrituras a DI (8020D7FC-8020D80C) |
| `DVDReadAbsAsyncPrio` (8020F380) | Nativa: rellena el bloque como el original y lo deja en `DVD_STATE_BUSY` |
| `DVDReadAsyncPrio` (8020D4FC) | Nativa: comprueba el rango como el original, guarda el callback en `DVDFileInfo` y lee desde `startAddr + offset` con el callback interno del SDK (`cbForReadAsync`, 8020D5BC) |
| `DVDReadDiskID` (8020F52C) | Nativa: 32 bytes desde el desplazamiento 0 |
| `DVDInquiryAsync` (8020F6BC) | Nativa (nueva en el mapa: firma de Dolphin y traza, segunda ejecución de ModernGekko). Respuesta del lector de Dolphin (`DVDInterface.cpp`, `00000002 20060526 41000000`), la misma que ve el juego en ModernGekko. `OSInit` solo usa `deviceCode` (lo guarda en 0x800030E6) |
| `DVDCancelAsync` (8020F928) | Nativa: una lectura en curso pasa a `DVD_STATE_CANCELED`, con el callback de la lectura (-3) y el de la cancelación (0), como el original con una orden en espera |
| `DVDGetDriveStatus`, `DVDCheckDisk`, `DVDReset` | Nativas: ocupado si hay lecturas en curso; siempre hay disco; `DVDReset` solo pone a 0 sus dos variables |
| `DVDOpen`, `DVDClose`, `DVDConvertPathToEntrynum`, `DVDGetCommandBlockStatus`, `DVDCancel`, `DVDReadPrio` | Traducidas: son software sobre la FST de la RAM (que carga el cargador desde la ISO) y sobre el bloque. `DVDReadPrio` (8020D5EC, una sola prueba, no se sustituye) llama a `DVDReadAbsAsyncPrio` y duerme el hilo hasta el callback |

**Cuándo terminan.** Una lectura se queda en curso al pedirla y termina en el siguiente punto
seguro del bucle principal con `MSR[EE]` activo, después de las alarmas vencidas: los datos se
leen con nod y se copian a la RAM, el bloque pasa a `DVD_STATE_END` con `transferredSize`, y su
callback se llama como al final de `__DVDInterruptHandler` (8020C0BC): contexto de excepción
(8020C33C-8020C384) dentro de la secuencia de `__OSDispatchInterrupt` (80203F84-80203FA8), la
misma que usan las alarmas (`deliver_interrupt`). Una por punto seguro y en el orden en que se
pidieron. Con lecturas en curso, el bucle de espera no duerme.

**Prueba** (Windows, clang-cl, `--prueba-disco`). El arranque llega a `GXInit` (paso 7) sin leer
ningún fichero: la única orden, la de `OSInit`, espera a que se activen las interrupciones. La
prueba entra en `GXInit`, activa EE como `OSRestoreInterrupts` y usa el mismo camino que el juego:

- la orden de `OSInit` termina y su callback (801FED68) deja `8002` en 0x800030E6 (`deviceCode`
  con el bloque terminado);
- `DVDOpen("afs_data.afs")` traducido devuelve TRUE con el `startAddr` y la longitud de la FST;
- 4 lecturas con `DVDReadAsyncPrio` (2 KiB a 128 KiB, al principio, en medio y al final del
  fichero): estado BUSY y luego END (`DVDGetCommandBlockStatus` traducido), callback con
  (tamaño, `DVDFileInfo`), datos iguales a los que lee nod; de la petición al callback, 2,5 ms de
  media y 4,4 ms como mucho, con la lectura de la ISO incluida;
- 4 lecturas seguidas terminan en el orden en que se pidieron;
- `DVDCancelAsync` de una lectura en curso: CANCELED, callback de la lectura con -3 y el de la
  cancelación con 0.

El juego espera hasta 10 s por lectura (la alarma de vigilancia de 17.10).

**Disco del juego.** La FST tiene 4 entradas: la raíz, `afs_data.afs` (434,8 MiB),
`opening.bnr` y `poq_adx_usa.afs` (338,3 MiB). El registro `[dvd]` nombra cada lectura por
fichero y desplazamiento, para compararlas con ModernGekko cuando el arranque llegue a leer.

### 17.12 Cambio de FPU nativo (24-12-2026)

Aprobado el 24-12-2026, con la condición de confirmar `OSSaveContext` y `OSLoadContext`:

- `OSSaveContext` (80200CE4): orden y firma de Dolphin.
- `OSLoadContext` (80200D64): orden y una prueba de hardware nueva (vuelta de excepción, aprobada
  el 24-12-2026): escribe SRR0 y SRR1, termina en `rfi`, y el valor final de los 32 GPR y lo que
  pasa a CR, LR, CTR, XER, SRR0 y SRR1 sale de r3 en las posiciones de `OSContext.h` de aurora
  (`confirma.py`, `loads_context`). De las 13 funciones del DOL que tocan SRR0 y SRR1, solo
  80200D64 cuadra; las otras 12 fallan por varios motivos cada una.

**Qué hace el SDK.** El cambio de FPU es perezoso: `OSSaveContext` y `OSLoadContext` no tocan la
FPU; `OSSetCurrentContext` (80200C7C) quita MSR[FP] si el contexto no es `__OSFPUContext`
(0x800000D8), y el primer uso de coma flotante salta a la excepción "FPU no disponible", cuyo
manejador (802011FC) guarda la FPU en el dueño anterior (`OSSaveFPUContext`, 80200B4C) y carga
la del nuevo si tiene `OS_CONTEXT_STATE_FPSAVED`. GXRuntime genera esa excepción y el runtime
se para con ella.

**Qué hace el runtime** (`runtime/src/sdk/context.cpp`, `Guest::save_fpu`/`load_fpu`):

- `OSSaveContext` nativa: lo mismo que el original (r13-r31, GQR1-7, CR, LR y srr0, MSR como
  srr1, CTR, XER, r1, r2, gpr[3] = 1, devuelve 0) y además guarda la FPU como
  `OSSaveFPUContext`: FPSAVED, los 32 FPR (0x90), FPSCR (0x190, mitad baja en 0x194) y, con
  HID2[PSE], las parejas (ps0, ps1) en `psf` (0x1C8) en precisión simple, con las mismas
  conversiones que el `psq_st` traducido.
- `OSLoadContext` nativa: lo mismo que el original (srr0 dentro de `OSDisableInterrupts` vuelve a
  su principio; r0-r2 y r5-r31 o r13-r31 según EXC; GQR1-7, CR, LR, CTR, XER; pc = srr0, MSR =
  srr1; r4 y r3) y además carga la FPU si el contexto tiene FPSAVED (FPSCR, ps1 y FPR, como
  `__OSLoadFPUContext`) y deja MSR[FP] activo: la excepción ya no se da.
- Interrupciones (alarmas y disco, `deliver_interrupt`): la FPU del código interrumpido se guarda
  en su contexto, junto con el resto del estado; el manejador la usa con MSR[FP] activo, y
  `OSLoadContext` la carga al retomar ese contexto, ahora o tras un cambio de hilo. Sustituye a la
  copia que se hacía en el anfitrión.
- GQR: el SDK guarda GQR1-7 (GQR0 no: ni el SDK ni el juego lo escriben, según `hwregs.py`), y
  así se hace aquí.

**`__OSFPUContext` coherente.** Siempre apunta al contexto cuyo estado está en la FPU:
`OSSaveContext` y `OSLoadContext` lo ponen en su contexto, y en una interrupción pasa al contexto
de excepción mientras corre el manejador. El resto del SDK lo sigue usando como el original:
`OSSetCurrentContext` (lee), `OSClearContext` (80200E74, lo pone a 0 si es ese contexto),
`__OSContextInit` (80201280) y la inicialización de hilos (80205DAC) lo escriben; el cambio
perezoso (802011FC) ya no se ejecuta; y el volcado de contexto (80200F54) y la excepción no
tratada (802017B8) solo corren tras un error. Fuera del SDK nadie lo usa: la búsqueda de cargas
y escrituras de 0x800000D8 da también 802A9B94 (CRI), pero ahí r30 es un puntero a una estructura
suya, no 0x80000000.

**Prueba** (`--prueba-fpu`, Windows, clang-cl). Entra en `GXInit` y crea dos hilos del SDK con el
código traducido (`OSCreateThread` 8020645C, `OSResumeThread`, `OSSleepThread`,
`OSWakeupThread`). A (prioridad 10) se duerme él solo: cambio voluntario por `SelectThread`,
`OSSaveContext` y `OSLoadContext`. B (prioridad 12) está ocupado hasta que una alarma de 0,5 ms
lo interrumpe y despierta a A: cambio por interrupción, sin `OSSaveContext`. Cada hilo pone su
patrón (32 FPR que no caben en precisión simple, 32 ps1, FPSCR y GQR1-7) y al volver a ejecutarse
comprueba que está entero, que `__OSFPUContext` es su contexto y que MSR[FP] está activo.

- 200 vueltas en 102 ms: 399 comprobaciones, 200 cambios por alarma, **0 fallos**.
- Con `load_fpu` desactivado (compilación temporal, no subida), los 399 fallan: la prueba
  detecta la mezcla.

`OSCreateThread` (8020645C) no está en el mapa (ni Melee ni la firma la dan): solo la llama la
prueba, no se sustituye. Se reconoce por su código: comprueba la prioridad (0-31), rellena
`OSThread` desde 0x2C8 (state, attr, suspend, priority, `OSThread.h` de aurora), llama a
`OSInitContext` (80200E98), pone como vuelta 80206644 (`OSExitThread`, la función siguiente) y
marca la pila con 0xDEADBABE.

### 17.13 Paso 7: puente GX (24-12-2026, en curso)

**Segundas pruebas.** Una tercera ejecución de ModernGekko traza también los callbacks que registra
el juego (`tools/trazasdk/direcciones.txt`: 8025479C y 80254320). Con ella quedan confirmadas
`GXSetDrawDoneCallback` (devuelve el anterior, y el que registra se ejecuta una vez dentro de cada
`GXDrawDone`: 400 de 400, desde el manejador de fin de dibujo, 802274EC), `GXDrawDone` (firma de
Dolphin y esa traza) y `VISetPreRetraceCallback` (su callback se ejecuta 59,91 veces por segundo
desde el manejador de retrazado, 802107AC). `GXFlush` sigue con una sola prueba: no se sustituye ni
la usa el puente (solo escribe en la FIFO, que se captura).

`GXInit` llama al final a `GXSetGPMetric` (8022C2A0) y `GXClearGPMetric` (8022CAE8), que no estaban
en la lista: bloque de orden nuevo (`GXSetScissorBoxOffset`…`GXClearGPMetric`, 8022C1B4-8022CB08,
acotado por las firmas de `GXSetScissorBoxOffset` y `TRKNubMainLoop`), firma de Dolphin para la
primera y, para la segunda, registro exacto: escribe 4 en el registro de borrado de CP (0x04), cuyo
bit 2 lleva en `VideoCommon/CommandProcessor.h` de Dolphin el comentario "set by GXClearGPMetric".
Solo las llama `GXInit`. `GXClearGPMetric` es nativa (no hace nada); `GXSetGPMetric` se queda
traducida porque con los valores de `GXInit` (sin métricas) no toca el hardware.

**Nativas** (`runtime/src/sdk/gx.cpp`): `GXSetCPUFifo` y `GXSetGPFifo` guardan la FIFO y la marca de
enlace (r13-19864, -19860, -19852) sin los registros de PI y CP; `__GXPEInit` registra los
manejadores de PE e inicia la cola de `GXWaitDrawDone` sin escribir en PE; `__GXAbort` y los
`GXPoke*` no hacen nada. La escritura de `GXInit` al selector de contadores (`80224798`, `CC000006`)
se ignora solo en esa instrucción (aprobado).

**Captura y traducción** (`runtime/src/gxbridge.cpp`). Las escrituras a 0xCC008000 llegan por el
aviso de escritura de hardware y se juntan; en el punto seguro se procesan por órdenes enteras
(longitudes de `OpcodeDecoding.cpp` de Dolphin; tamaño de vértice con VCD/VAT de `CPMemory.h`). Pasan
tal cual a aurora salvo las que llevan direcciones de la GameCube, que se traducen a sus órdenes
propias (`GXAurora.h`) con punteros a la RAM del juego:
- base de array de CP (0xA0-0xAF) → `GX_AURORA_LOAD_ARRAYBASE`, con el tamaño hasta el mayor índice
  usado por el dibujo (redondeado a 4 KiB), también para las cargas indexadas de XF;
- imagen de textura (BP Image0/Image3/Mode0/TLUT) → `GX_AURORA_LOAD_TEXOBJ` antes del dibujo, sin
  identificador (aurora la reconoce por su contenido);
- carga de paleta (BP 0x64/0x65: aurora usa 0x65 de otra forma) → `GX_AURORA_LOAD_TLUT` con el sitio
  de TMEM de la textura;
- copia de EFB (BP 0x49/0x4A/0x4B/0x4D/0x52) → `GX_AURORA_LOAD_COPY_SRC/DST/DEST` o
  `GX_AURORA_LOAD_DISP_COPY_SRC`; la copia a XFB cierra el fotograma;
- display list (0x40) → se mete su contenido.
El fin de dibujo (BP 0x45) y los tokens (0x47/0x48) no van a aurora: dejan un suceso que el punto
seguro entrega como sus manejadores (`Guest::deliver_pe`): marca, callback en contexto de excepción y
`OSWakeupThread` de la cola de `GXWaitDrawDone` (802274F4-80227500). La máscara de BP (0xFE) se aplica.

**Paso a aurora.** Cada fotograma cerrado va por una cola al hilo principal, que lo mete en la FIFO
de aurora con su API pública (`GXCmd1u32`/`GXCmd1u8`) entre `aurora_begin_frame` y
`aurora_end_frame`. No ha hecho falta parche de aurora. Si el hilo principal se retrasa, el
fotograma se junta con el último en cola (no se tira ninguno: cambian registros).

**Medidas** (en el informe de parada, `[gx]`): escrituras, bytes y dibujos por fotograma, tiempo de
captura (dentro del aviso de escritura) y de traducción. **Copias leídas por la CPU:**
`DCInvalidateRange` (nativa) avisa si cae sobre el destino de una copia de EFB a textura.

### 17.14 VI mínimo (adelantado del paso 6)

Sin VI no se llega a un fotograma. La imagen la presenta aurora con la copia a la XFB; de VI solo
hace falta lo que el juego ve en la RAM. `VIConfigure`, `VIFlush`, `VISetNextFrameBuffer` y
`VISetBlack` no tocan el hardware (`hwregs.py`): se quedan traducidas.
- `VIInit` se queda traducida; `runtime/src/sdk/vi.cpp` solo contesta a los registros que lee (17.40). Lo que
  leería de VI es el estado en que lo deja el IPL: control `0x0001` (activado,
  entrelazado, NTSC), como `VideoInterfaceManager::Preset` de Dolphin. Se ignoran los coeficientes
  del filtro y el borrado de las interrupciones de pantalla.
- Retrazado (`Guest::deliver_retrace`) a 59,94 Hz (675675 ticks) con el reloj del host, en el punto
  seguro, como `__VIRetraceHandler` en la RAM: cuenta, callback previo, cambios pendientes de
  `VIFlush` (marcas y modo nuevo, sin escribir en VI), `SIRefreshSamplingRate`, callback posterior y
  `OSWakeupThread` de la cola de `VIWaitForRetrace`. La espera del SDK duerme hasta el siguiente.
  Si el host se retrasa más de un campo, no se juntan. Cada retrazado va en una rejilla fija desde
  el arranque (inicio + n × campo), no "última entrega + campo": los retrasos de cada espera no se
  acumulan. Si el juego reescribe la base de tiempo (`mttb`), la rejilla se mueve con ella. El
  informe da el retraso de entrega sobre la rejilla y la deriva (tiempo real entre la primera y la
  última entrega menos los campos por 1001/60 ms), y repite la deriva cada 600 campos.
- `SIRefreshSamplingRate` nativa (con la misma parte de `SISetSamplingRate` que ya hacía `SIInit`).
  Reloj de VI de 27 MHz (sin barrido progresivo). Dolphin hace de IPL con 54 MHz en NTSC: solo cambia
  el valor de sondeo de mandos de SI (`SISetXY`), que todavía no se usa.

### 17.15 Audio mudo y ARAM (paso 8, adelantado; 24-12-2026)

> **Corregido el 26-12-2026 (M1).** La mezcla ya es nativa, dentro de `__AXOutNewFrame` (17.19). Lo
> de esta sección sigue igual y es definitivo: AI, ARAM y un DSP que no existe. De AX solo se
> sustituye esa función, con dos pruebas (orden y traza). `__AXOutInit`, `__AXOutInitDSP` y
> `AXRegisterCallback` también tienen ya dos, pero siguen traducidas. `AXInit` (80216D98) solo tiene
> la traza, así que en el mapa sigue sin confirmar; tampoco se sustituye.

El arranque pasa por `DSPInit`, `AIInit`, `ARInit`, `ARQInit` y el inicio de AX antes del primer
fotograma con dibujos. El inicio de AX se ejecuta traducido; por debajo se sustituyen las
funciones confirmadas de AI, DSP y ARAM (`runtime/src/sdk/audio.cpp`):
- **AI:** `AIInit` se queda traducida, con sus registros contestados por el runtime (17.40); el estado que el original guarda en AICR y AIVR
  (frecuencias, flujo, volúmenes) va en variables nativas. `AIStartDMA` pone en marcha la
  interrupción de fin de bloque: cada 5 ms (640 bytes a 32 kHz, estéreo de 16 bits) con el reloj del
  host, en rejilla fija como VI, el runtime hace lo de `__AIDHandler` (callback de
  `AIRegisterDMACallback`, en la pila de AI si la hay).
- **DSP, sin correos:** el buzón hacia el DSP está siempre libre, nunca hay correo del DSP y lo que
  se envía se descarta. `DSPAddTask` mete la tarea en la lista (con `__DSP_insert_task` traducida) y,
  en vez de cargarla en el DSP, deja en el punto seguro lo que haría `__DSPHandler` con el correo de
  tarea iniciada: estado 1 e `init_cb`. `DSPAssertTask` sobre la tarea actual la marca como
  afirmada y, en el punto seguro, lo de `__DSPHandler` con el correo de cesión: afirmación a 0 y
  `res_cb`. Con eso AX hace su ciclo de 5 ms (callback de AI → `DSPAssertTask` → `res_cb` → trama
  nueva y callback del juego) sin DSP. Otra tarea con más prioridad para el runtime.
- **ARAM:** 16 MiB en el host. `ARInit` deja lo mismo que el original con `__ARChecksize` sin
  expansión (16 MiB en r13-20272, r13-20276 y 0x800000D0, expansión 0). `ARStartDMA` copia en el
  momento y el fin llega en el punto seguro, como `__ARHandler` (callback de
  `ARRegisterDMACallback`).

### 17.16 Fuente del sistema (paso 7; 24-12-2026)

`OSInitFont` (8020352C) → `ReadFont` (80202B44) lee 0x3000 bytes de la ROM del IPL en 0x1FCF00
con `__OSReadROM` (8020562C), en trozos de 256 bytes desde 80202B08. Comprueba la marca `Yay0`
(80202BAC), descomprime con 802028EC y 8020317C pasa la hoja de 2 bits por píxel a I4 con los
grises de la cabecera (+44). Esa fuente no está en la ISO. Como hace Dolphin cuando no hay volcado
del IPL, se pone una fuente libre (opción A, aprobada el 24-12-2026; regla de `CLAUDE.md`
actualizada para permitir recursos libres que no derivan de ningún juego ni de la consola):
- **`runtime/tools/fontgen.cpp`** (propia) rasteriza Droid Sans (Apache-2.0) con stb_truetype a
  20 px, en celdas de 24×24, 21 columnas y 11 filas (hoja I4 de 512×264), con la cabecera
  `OSFontHeader` que lee `ReadFont`: tabla de anchos en 0x30, hoja en 0x120, grises 00/55/AA/FF,
  224 caracteres desde 0x20. La comprime en Yay0 y la comprueba descomprimiéndola con el mismo
  algoritmo que 802028EC; rellena hasta 0x3000 bytes.
- CMake descarga Droid Sans, su licencia y `stb_truetype.h` con commit y sha256 fijos
  (`packaging/THIRD-PARTY.md`), y genera `font_ansi.bin` y `font_ansi-LICENSE.txt` junto al
  ejecutable. El runtime se niega a arrancar si `font_ansi.bin` no mide 0x3000 bytes.
- **`__OSReadROM` nativa** (confirmada: prueba de lectura de la ROM y traza; ver
  `docs/SDK-GG4E08.md`): copia de `font_ansi.bin` lo pedido dentro de [0x1FCF00, 0x1FFF00) y
  devuelve 1. Cualquier otra zona de la ROM para el runtime. `ReadFont`, `OSLoadFont` y
  `OSInitFont` no se sustituyen: siguen traducidas.

### 17.17 Primer fotograma con dibujos (24-12-2026)

Lo que hizo falta, en el orden en que apareció:
- **Funciones nativas nuevas, todas confirmadas:** `DCStoreRange` y `DCFlushRangeNoSync` (no hacen
  nada, como las demás de caché); `OSGetResetButtonState` (botón siempre suelto; desde 17.40, la
  traducida, y el runtime solo contesta al registro); `VIGetDTVStatus` (devuelve 0:
  sin cable de componentes). **Diferencia con ModernGekko:** Dolphin da 1 porque
  `SYSCONF_PROGRESSIVE_SCAN` vale `true` por defecto; aquí se queda en 0 hasta que haya barrido
  progresivo.
- **Excepciones de la CPU dentro del código traducido:**
  - *FPU no disponible:* `OSInit` borra MSR.FP con un `mtmsr` en línea, y el primer uso de coma
    flotante (80224454, en `GXInit`) da la excepción. Se hace en nativo lo de `OSSwitchFPUContext`
    (802011FC): el contexto actual pasa a ser el dueño de la FPU (0x800000D8), se guarda la del
    dueño anterior y se carga la del actual, con el mismo `save_fpu`/`load_fpu` de 17.12.
  - *Llamada al sistema (`sc`):* la usa `PPCSync` (desde `GXDrawDone`). Se hace lo del manejador
    que `__OSInitSystemCall` (80205D44) copia a 0xC00 (80205D24): lee HID0 (registro de la CPU,
    como HID2 en 17.2), pone r9 = HID0 y r10 = HID0 | 8, y vuelve.
- **Puente GX:**
  - Dirección de la paleta (BP 0x64): el juego pone bits altos (`2797CF`, `E797CF`). La GameCube
    no los mira: `(tlut_src << 5) & 0x01FFFFFF` (`BPStructs.cpp:403-408` de Dolphin).
  - **Scissor y viewport (la causa de la imagen negra).** En el hardware, el desplazamiento del
    scissor (BP 0x59) se resta: esquina = coordenada − 2 × (campo & 0x1FF), y el SDK guarda
    (desplazamiento + 342) / 2 (`BPMemory.h:1265-1276`, `BPFunctions.cpp:81-97`); el origen del
    viewport también se le resta (`VertexManagerBase.cpp:698-699`). aurora sigue el convenio de su
    propio SDK: guarda (desplazamiento − 342) / 2, extiende el signo y lo suma, y al viewport le
    resta un 340 fijo (`lib/gx/regs.cpp`, `bp_scissor` y `xf_load_viewport`; `GXCull.cpp` y
    `GXTransform.cpp`). Con el 171 que escribe el juego (`02ACAB`), aurora ponía el scissor 342
    píxeles fuera y no se dibujaba nada. El puente traduce al convenio de aurora sin parchearla:
    manda −(campo & 0x1FF) en BP 0x59 y el origen del viewport como origen − 2 × campo + 340 (y lo
    vuelve a mandar si cambia BP 0x59). No reproduce la vuelta cada 1024 del hardware.
  - aurora con `emulateXfb`: la imagen que se presenta es la de la copia a la XFB, como en la
    consola. Si el juego no ha cerrado un fotograma nuevo (o con `--congelar N`), se vuelve a
    mandar el último.
- **Comparación con ModernGekko, sin tarjetas en ninguno de los dos** (en MG, `SlotA = 255` y
  `SlotB = 255` en `Dolphin.ini` del directorio de usuario de referencia, en `build/`): en el
  fotograma 600 los dos enseñan la pantalla «No Memory Card found in Slot A». El número de
  fotograma no corresponde en todo el arranque: en el 300, ModernGekko enseña «Checking the Memory
  Card...» y el runtime ya abre el panel de información, porque el CARD nativo responde «sin
  tarjeta» enseguida. El juego espera ahí una pulsación del mando (M2).
- **Medidas** (Windows, clang-cl, 65 s, 3900 fotogramas): por fotograma, 6239 escrituras en la FIFO
  (19286 bytes), 129 dibujos y 20799 bytes para aurora; captura 0,160 ms (máx. 0,457) y traducción
  0,050 ms (máx. 0,353). Con la captura de pantalla de por medio, la traducción llegó una vez a
  15,7 ms. VI en un minuto: periodo medio 16,6833 ms (teórico 1001/60 = 16,6833), deriva entre
  −0,06 y +0,42 ms (como mucho 0,0017 %), retraso de entrega medio 0,28 ms y máximo 0,71 ms.
  Audio: 13017 bloques de 5 ms sin saltos.

### 17.18 Mando mínimo y pantalla de título (25-12-2026)

La pantalla «No Memory Card found in Slot A» espera al mando, así que se adelanta de M2 lo mínimo:
`PADRead`. El resto de PAD sigue traducido y ve SI sin dispositivos.

**`PADRead` (8021379C), confirmada con dos pruebas.** Orden: bloque nuevo `PADClamp`…
`PADSetSamplingCallback` (80212A14-80214574), tamaño idéntico (940 bytes). Traza (quinta ejecución de
ModernGekko): 400 llamadas desde 8010D4CC; deja un `PADStatus` de 12 bytes por canal con su error y
devuelve la máscara de canales con motor. Criterio en `tools/trazasdk/analiza.py`.

**Nativa** (`runtime/src/sdk/pad.cpp`). El hilo principal lee los mandos con aurora (SDL3) en cada
vuelta de la ventana y deja una copia; `PADRead` escribe esa copia en la RAM como el original.
Devuelve 0 (sin motor) hasta que haya vibración. No hay teclas por defecto. Pendiente de M2:
vibración, teclado, remapeo y tarjeta.

**Guion de pruebas:** `--guion N:BOTONES[:DURACIÓN],...`, contado en llamadas a `PADRead` (una por
fotograma). `--guion 600:UP,660:A` elige «START WITHOUT SAVING» y llega al título y, sin más
pulsaciones, al menú principal.

**Caída con el hilo principal parado: arreglada.** El puente juntaba los fotogramas atrasados en uno.
aurora copia los arrays de vértices de cada fotograma a un búfer de 8 MiB
(`lib/gfx/resources.hpp`) y aborta si no caben; el menú gasta hasta 2,71 MiB por fotograma. Ahora, con 3
fotogramas en cola, el hilo del juego espera al principal, y esa espera se descuenta como parada del
host (17.10). `--prueba-parada N MS` para el hilo principal: con 2 s en el fotograma 2700 (menú), antes
abortaba; ahora sigue. Con la entrega del fin de dibujo de más abajo, el juego espera dormido en
`GXDrawDone` y los retrazados siguen llegando, como en la consola con la GPU ocupada. Si la
pantalla refresca a menos de 60 Hz, el juego va a ese ritmo.

**Objetos que aparecían de golpe en la demo de combate: arreglado.** Tres cambios:
- aurora omite los dibujos cuyo shader aún se está compilando. Ahora se le pide que espere
  (`AuroraSetDrawsBlocking`). A cambio, la primera vez que sale un efecto puede haber una pausa (hasta
  1,27 s, medida al entrar por primera vez en la demo); los shaders quedan en caché y después el máximo
  medido por fotograma es de 3,5 ms, salvo uno suelto de 97 ms con un shader nuevo. El registro avisa de
  cada fotograma en que aurora pasa de 25 ms. Pendiente: evitar la pausa de la primera vez (#12).
- El fin de dibujo se entrega al juego cuando aurora ya ha leído la RAM de ese fotograma
  (`GxBridge::pe_ready`), no al traducirlo: antes el juego podía cambiar vértices o texturas sin copiar.
- Si no hay fotograma nuevo no se reenvía el último (17.17 lo hacía, y volvía a leer la RAM): la ventana
  conserva lo presentado.

**`--avance N`** (solo pruebas): hasta el fotograma N, sin vsync y sin dormir; cuando el juego no tiene
nada que hacer, su reloj salta al siguiente suceso. El fotograma 3900, poco antes de la demo de combate,
llega a los 15,8 s en vez de a los 65 s. La demo se dibuja y corre; no se ha comparado con ModernGekko.

**Comparación con ModernGekko:**
- Imagen: la animación del logo (también el destello amarillo), el título con el copyright y el menú
  principal se ven igual, comparando a ojo capturas de la ventana con su volcado de fotogramas.
- Lecturas de disco: las 69 primeras son iguales (fichero, desplazamiento, tamaño y orden), hasta el
  primer flujo ADX. Después el runtime pide los dos primeros bloques de cada flujo ADX de `poq_adx_usa.afs`, pero
  no las continuaciones, y el resto de lecturas coincide. Causa probable, sin comprobar: con el audio
  mudo nadie consume el flujo (M1).
- Hilos: el informe de parada lista la cola de hilos activos (0x800000DC). Están el principal y los 4
  de CRI (804006A0, 804009B8, 80400CD0 y 80400FE8).
- `--console retail`: misma salida de `OSReport` que `devkit`, salvo la línea «Console Type», y las
  mismas funciones del SDK en 900 fotogramas (sin captura). **Decisión del 25-12-2026: `retail` por
  defecto.** Para comparar con ModernGekko, `--console devkit`.

**M0 cerrado (25-12-2026). Pendientes:**
- pausas por compilación de shaders la primera vez que sale un efecto (hasta 1,27 s medidos):
  [#12](https://github.com/Crosus97/gatcha-force/issues/12), caché de shaders;
- ~~posibles fallos gráficos en la demo de combate (en una captura, un polígono azul y unas letras
  gigantes)~~: comparada con ModernGekko el 26-12-2026 con la misma semilla (82 capturas de 4 demos,
  error medio de 1/255 o menos). ModernGekko dibuja esos dos efectos igual: son del juego;
- la música no sigue con el audio mudo: se piden los dos primeros bloques de cada flujo ADX y no las
  continuaciones. Causa: CRI lee la posición de su voz (80279CE4) y solo repone lo consumido; sin
  mezcla no avanzaba. Con el mezclador, resuelto (17.20);
- el mando solo se ha probado con guion (`--guion`), no con uno físico (M2).

### 17.19 Mezclador de AX (M1; 26-12-2026)

**Qué se sustituye:** solo `__AXOutNewFrame` (80217DD8), el ciclo de 5 ms. Pruebas: orden y traza
(17.440 veces en una ejecución, 200,1 por segundo de juego, dos correos `BABE0180` + dirección). La
versión nativa (`AXOutNewFrame` en `runtime/src/sdk/audio.cpp`) sigue el orden del original:

1. `__AXSyncPBs` y `__AXPrintStudio`, traducidas;
2. la mezcla, en el sitio de los dos correos al DSP;
3. `__AXServiceCallbackStack`, `__AXProcessAux` y el callback del juego, traducidas;
4. el coste de la lista en ciclos del DSP (r13-0x4EA8), siguiente búfer, `AIInitDMA` y perfil.

Dos cosas que en el original dependían de la lista:
- **Coste.** `__AXSyncPBs` decide con él cuántas voces caben. Lo calculaba `__AXNextFrame` al
  construir la lista; aquí se suman las mismas constantes. Da `0x67FD`, lo mismo que se lee en la
  memoria de ModernGekko (804366F8).
- **Búfer.** El bloque de un ciclo se escribe en el búfer que nombraba la lista del ciclo anterior:
  el previo al índice actual (r13-0x4E98).

**Mezclador** (`runtime/src/ax/mixer.cpp`): los cálculos de Dolphin para `0xE2136399`, sin
dependencias del runtime. Hace ADPCM y PCM, remuestreo lineal o ninguno, envolvente de volumen, filtro
paso bajo, cambios programados por milisegundo, los nueve canales con rampa y el compresor (umbral
0x8000, 10 pasos, tabla de 803A5C80 del DOL). No hace, y el runtime se para si aparecen: canales
auxiliares, Dolby Surround, Dolby Pro Logic II, retardo entre oídos y remuestreo polifásico.

**Prueba muestra a muestra** (`tools/axprueba`): un mod graba en ModernGekko lo que lee y lo que escribe
cada mezcla; las mismas entradas pasan por `mixer.cpp` y se compara todo.

| Grabación | Ciclos | Muestras | Distintas | Bloques de voz distintos |
|---|---|---|---|---|
| Título, menú y demo (semilla 0x1234) | 18.175 (90,9 s) | 5.816.000 | 0 | 0 |
| Casos forzados (semilla 0x5A71) | 12.074 (60,4 s) | 3.863.680 | 0 | 0 |

- La demo llega a 19 voces a la vez y el compresor actúa en 3.501 ciclos.
- Los casos forzados activan en las voces lo que el juego no usa: filtro, rampas, envolvente, cambios
  programados, todos los canales y voces sin remuestreo. Solo hay sonido en parte de la grabación
  (659.236 muestras distintas de cero).
- Control: con el redondeo de ADPCM cambiado en 1, la prueba da 75.633 muestras distintas; con la
  fracción del remuestreo cambiada en 1, 17.480 (sobre los primeros 32 s de la grabación).
- Límite: se compara con el HLE de Dolphin, no con una consola. Por ejemplo, en Dolphin el envolvente
  del ciclo anterior sustituye a la rampa que suaviza el corte de voces en los canales principales.

**Modo de sonido del juego:** el menú OPTION solo ofrece STEREO y MONO (visto en ModernGekko). Los dos
usan AX en modo 0 con las mismas órdenes; cambia el reparto de volumen que calcula MIX. El código
acepta además Dolby Surround (AX 1) y Pro Logic II (AX 2) en 800ED4C4, pero sus dos únicos llamantes
(8008BD90 y 800FF848) solo pasan 0 o 1. Dolby no hace falta.

### 17.20 Música ADX (M1; 26-12-2026)

Con el mezclador, CRI vuelve a pedir las continuaciones sin código propio. Lecturas de disco comparadas
con ModernGekko (`tools/axprueba/lecturas.py`: fichero, desplazamiento, bytes y dirección), con el mismo
guion y la misma semilla:

| Recorrido | Lecturas | Resultado |
|---|---|---|
| Título, menú y demo entera | música 89, datos 97 | iguales, en el mismo orden dentro de cada fichero |
| Menú y STORY hasta el vídeo | música 18 | iguales |
| Vídeo de introducción (`op.sfd`) | 85 nuestras | mismos bytes seguidos, sin huecos ni repeticiones, al mismo ritmo; el tamaño de cada lectura cambia porque rellena el hueco libre del búfer |

- Entre ficheros, 9 o 10 lecturas del título se intercalan en otro orden: aquí el disco es más rápido.
- El juego pregunta por la tarjeta (`No Memory Card found in Slot A`) y ModernGekko tiene una, así que
  las pantallas van unas 371 lecturas del mando más tarde. Se quitará con la tarjeta (M2).
- **Bucle de 80279D20:** no ha entrado en ninguna ejecución. Si entrase, el runtime para y lo dice.
- `op.sfd` va dentro de `poq_adx_usa.afs` y sale al empezar STORY. En reposo (200 s) el juego solo
  repite título, menú y demo.

### 17.21 Salida de sonido con SDL3 (M1; 26-12-2026)

`runtime/src/audio_out.cpp`. En cada interrupción de AI, el hilo del juego deja en un `SDL_AudioStream`
el bloque que programó `AIInitDMA`; el hilo de audio de SDL lo consume y convierte de 32 kHz a la tarjeta.
- **Colchón:** 40 ms. Si la cola se vacía se cuenta un corte y se rehace; por encima de 160 ms se tiran
  bloques.
- **Reloj de la tarjeta:** la velocidad se ajusta según la media del colchón, como mucho ±0,2 %.
- **Retrasos del PC:** los ciclos de 5 ms atrasados se entregan seguidos, hasta 10 (50 ms); antes se
  saltaban.
- Sin tarjeta de sonido, el juego sigue mudo. Para pruebas: `--sin-sonido` y `--volcado-audio FICHERO`.

**Medido** en Windows (WASAPI, 44,1 kHz, 97 s hasta el final de la demo): 19.431 bloques, 0 cortes, 0
tirados, 0 ciclos saltados; colchón de 38,0 a 48,6 ms (media 40,9); ajuste máximo +0,011 %.

**Sonido enviado frente a ModernGekko** (`tools/axprueba/sonido.cpp`, trozos de 2 s): parecido 1,0000 en
la música del menú y en el vídeo. En el título y la demo baja a 0,4-1,0, porque los efectos no caen en el
mismo punto de la música: las cargas duran distinto y esa ejecución perdió fotogramas (abajo).

**Fotogramas perdidos en la demo, medidos (`--tiempos`, 26-12-2026).** Las pérdidas de unos 50
fotogramas que se vieron al comparar el sonido se midieron con otros procesos cargando el PC. Con la
máquina libre casi no hay:

| Ejecución | Fotogramas | Perdidos | Tiempo ocupado por fotograma (media, p95) |
|---|---|---|---|
| Demo, semilla 0x1234 | 2.250 | 7 | 10,1 y 11,4 ms |
| Demo, semilla 0x5A71 | 1.566 | 4 | 10,2 y 11,7 ms |
| Demo 0x1234 con una carga de fondo de CPU | 1.495 | 24 | 10,3 y 12,0 ms |

- Sin carga, el desfase entre música y juego se queda fijo durante la demo; con carga, crece.
- De los 16,7 ms de un fotograma, el hilo del juego usa unos 10: 2,0 en el puente GX, 0,25 en AX y el
  resto, en código traducido y el resto del runtime. No espera nunca a la ventana.
- Los perdidos sin carga son picos sueltos, casi todos de 15 a 35 ms de ocupado y uno de 53 ms. Causa
  sin identificar.
- El margen en este PC es de unos 6 ms. Falta medirlo en la Deck (M4).

### 17.22 Primera prueba en la Steam Deck (26-12-2026)

El binario de WSL (Ubuntu 24.04, gcc) corre tal cual en SteamOS 3.9.10. Deck LCD, enchufada, modo
escritorio, Vulkan. Demo con semilla 0x1234 y `--tiempos`; mismas 990 lecturas del mando (4400-5389):

| Ejecución | Trabajo del hilo del juego (media, p95) | De ello GX / AX | FPS |
|---|---|---|---|
| gcc, como en `b1a8c26` | 20,8 y 23,1 ms | 3,5 / 0,75 | 29,9 |
| Módulo con clang 23 `-O2` | 21,8 y 24,3 ms | — | ~30 |
| clang y 3 hilos de relleno (la CPU sube a 3,3 GHz) | 19,2 y 24,8 ms | — | ~31 |
| gcc, sin mirar el reloj en `GxBridge::write` | 17,2 y 19,4 ms | 1,25 / 0,77 | 29,9 |

- **El menú va a 60; el combate, a 30.** El límite no es 16,7 ms de trabajo, sino unos 13,7: el fin de
  dibujo se entrega cuando aurora ha terminado de leer el fotograma (unos 2,9 ms) y el juego lo espera.
  Si la suma pasa de un campo, el fotograma dura dos. Por eso bajar 3,6 ms no cambia los FPS.
- **Reloj:** `GxBridge::write` lo miraba dos veces por escritura en la FIFO, solo para una estadística.
  Quitado.
- **Frecuencia:** con uno o dos hilos cargados la CPU se queda en 2,42 GHz (3 W, 38 °C); con tres sube a
  3,5. ModernGekko (`h0`, doble núcleo, sin límite) da ese mismo día 1,185, a 3,07 GHz de media.
- **Picos.** Shaders: solo la primera vez (hasta 1,7 s); con la caché hecha, ninguno. Disco: 2 ms como
  mucho por fotograma. Quedan tres fijos, todo CPU del hilo del juego: lecturas 4161 (35 ms) y 4374
  (47 ms), al cambiar de escena, y 5313 (107 ms; 53 en el PC). Sin investigar qué código es.
- **Proporción:** la imagen se estiraba a 16:10 porque aurora arranca con el ajuste FIT apagado; se pide
  con `AuroraSetViewportPolicy`.

### 17.23 Por qué ModernGekko va más rápido en la Deck (26-12-2026)

Misma demo (semilla 0x1234), mismas 900 lecturas alineadas por instrucciones por fotograma (desfase 336,
correlación 0,986). Ciclos e instrucciones de usuario del hilo del juego, con los contadores del
procesador: columnas nuevas de `--tiempos` y, en ModernGekko, un mod con un gancho en `PADRead`. Su módulo
se compiló con el mismo DolRecomp y los mismos parches que el nuestro (doble núcleo, sin límite de velocidad).

| Combate, por fotograma | Nuestro | ModernGekko | Nuestro, CPU acelerada |
|---|---|---|---|
| Ciclos (millones) | 40,1 | 50,2 | 44,4 |
| Instrucciones (millones) | 74,4 | 83,2 | — |
| De los ciclos, código del juego (perfil) | ~32 | ~37 | — |
| Frecuencia real del hilo | 2,35 GHz | 3,45 GHz | 3,46 GHz |
| CPU del hilo | 17,1 ms | 14,5 ms | ~12,9 ms |
| FPS | 29,9 | ~66 | 54,3 |

- **La diferencia es la frecuencia, no el código.** En modo escritorio la Deck se queda en 2,42 GHz con uno o
  dos hilos ocupados y sube a 3,5 con tres. "CPU acelerada" son tres hilos de `pause` atados a otros núcleos:
  sirven para medir, no son una solución (de 3 a 8,6 W).
- **Mismo módulo:** las cabeceras y la coma flotante de GXRuntime son idénticas a las de la release (acceso
  a memoria de GameCube y paired single), y lleva llamadas directas. `downcount` y la comprobación de
  rango de la RAM son iguales en los dos. Los ganchos de entrada cuestan cerca del 3 % del hilo.
- **Compilador:** gcc `-O3` aquí y clang 23 `-O2` allí; con clang, el nuestro no mejora (17.22).
- Con la CPU acelerada, el trabajo es de 13,0 ms de media y 16,0 en el percentil 99; lo que aún pierde
  fotogramas es la espera a aurora (2 ms).

### 17.24 Combate a 60 en la Deck: espera activa y fotograma por trozos (26-12-2026)

**Modo juego, lanzado desde Steam**, preferencia de energía de fábrica (`balance_performance`), con sonido.
Demo con semilla 0x1234, lecturas 4400-5389 (990 fotogramas):

| Ejecución | FPS | Perdidos | Frecuencia | Trabajo (media, p95) | De cerrar a leído | APU |
|---|---|---|---|---|---|---|
| Durmiendo, por trozos | 37,6 | 589 | 2,37 GHz | 17,6 y 20,3 ms | 0,13 ms | 4,3 W |
| **Espera automática, por trozos** | **59,7** | **4** | 3,48 GHz | 12,5 y 14,1 ms | 0,10 ms | 10,1 W |
| Espera automática, fotograma entero | 58,6 | 23 | 3,49 GHz | 12,3 y 13,8 ms | 2,46 ms | 9,6 W |

El menú va a 59,9 en las tres y sigue durmiendo (2,3-2,4 GHz). Sonido: 0 cortes y 0 bloques tirados.

- **Espera automática** (`--espera-activa auto`): las esperas no duermen mientras el trabajo por fotograma
  (media móvil) pase de 9 ms, y vuelven a dormir por debajo de 7. Si el hilo duerme en cada espera, la Deck
  no sube de 2,4 GHz. En escritorio, dormir hasta 2 ms antes no basta (30,3 FPS, 2,37 GHz); no dormir
  nunca, sí (59,3 FPS, 3,49 GHz, 7,3 W).
- **Fotograma por trozos:** aurora recibe las órdenes en trozos de 16 KiB mientras el juego dibuja, como la
  GPU de la consola, y el fin de dibujo solo espera al último. No se copia nada. `--gx-entero` vuelve a lo
  anterior. Las imágenes son iguales (17.25).
- **Gobernador `performance`**, solo como medida: 58,6 FPS. Al volver a `powersave`, la preferencia de
  energía se queda en `performance` hasta reiniciar.
- `--avance` no acelera en modo juego (SteamOS limita a 60) y no envía sonido: no sirve para medir allí.

### 17.25 Por trozos y entero dibujan lo mismo (27-12-2026)

En Windows (D3D12), demo con semilla 0x1234, cuatro ráfagas de cinco fotogramas seguidos en el combate (4700,
4900, 5100 y 5300), capturando solo la ventana (1280x960) con `tools/win/captura.ps1`:

| Comparación | Capturas idénticas píxel a píxel |
|---|---|
| Por trozos, dos ejecuciones | 20 de 20 |
| Por trozos y `--gx-entero` | 16 de 20 |

- Las 16 coinciden con un fotograma de desfase fijo: el N por trozos es el N-1 entero. Las 4 sin pareja son
  la primera de cada ráfaga, cuya pareja no se capturó. El desfase es del juego, que usa el reloj real; por
  eso no basta con comparar el mismo número de fotograma.
- `--congelar` acepta ahora una lista: para medio segundo en cada fotograma y del todo en el último.
- **`--espera-activa auto` es el valor por defecto en Linux.** `--espera-activa 0` vuelve a dormir siempre.

### 17.26 Tarjeta de memoria (M2; 27-12-2026)

**Dónde se corta.** El diseño (sección 5) hablaba de sustituir las `CARD*` de alto nivel. El juego usa además
tres sin nombre confirmado (80223BFC, 80223CC0 y 80223D00: ni firma ni pareja en Melee), así que se corta más
abajo: solo es nativa la frontera con el hardware, y el directorio, la FAT, los permisos, el reparto de bloques
y `__CARDVerify` siguen siendo el SDK traducido. Las siete, con orden y firma de Dolphin:

| Función | Qué hace la nativa |
|---|---|
| `CARDProbeEx` 80220F58 | Tarjeta de 16 Mbit (251 bloques) en la ranura A; la B, vacía |
| `CARDMountAsync` 8022161C | Rellena el bloque de control como `DoMount`, copia los 5 bloques del sistema y deja el último paso a `__CARDMountCallback` traducida |
| `CARDUnmount` 80221858, `DoUnmount` 802217BC | Sueltan la ranura |
| `__CARDReadSegment` 8021DC60, `__CARDWritePage` 8021DD94, `__CARDEraseSector` 8021DEB0 | 512 bytes, 128 bytes y 8 KiB sobre la imagen en memoria |

Cada orden termina en el siguiente punto seguro, con su callback como interrupción. El juego no pasa callbacks:
consulta `CARDGetResultCode` en cada fotograma.

**Ficheros** (`runtime/src/memory_card.cpp`): un `.gci` por partida (cabecera de 64 bytes y bloques de 8 KiB).
- Carpeta `tarjeta-A` en los datos del usuario (Windows: `%APPDATA%\Gatcha Force`; Linux:
  `~/.local/share/Gatcha Force`). `--tarjeta DIR` la cambia y `--sin-tarjeta` deja la ranura vacía. Las medidas y
  capturas repetibles usan `--sin-tarjeta`.
- Se escriben cuando la ranura queda libre, enteros en un fichero aparte y cambiando el nombre después.
- Las partidas que borra el juego pasan a `borradas/`. Un `.gci` dañado, de otro juego o que no cabe se ignora
  y no se toca: si el nombre está ocupado, el juego guarda en otro.
- Si no se puede escribir en la carpeta, el juego ve la ranura vacía.
- Importar imágenes `.raw` (decisión 3): hecho, 17.30. Pendiente: comprobar un `.gci` nuestro en Dolphin.

**Pruebas:**
- `gatcha-prueba-tarjeta` (`tools/tarjeta`), con partidas inventadas: guardar con bloques salteados, recargar,
  borrar, directorio a medias y ficheros dañados. También con ASan y UBSan.
- En el juego, en Windows: sin partida lo dice; guarda al salir de EDIT FORCE y de OPTION (10 bloques); se carga en
  otro proceso; un `.gci` cortado queda intacto. Con tarjeta, el arranque se salta «No Memory Card found».

**Fallos encontrados al probarla:**
- **Reloj:** `timebase_now` multiplicaba nanosegundos por 40.500.000 y desbordaba 64 bits a los 455 s: el
  reloj del juego daba un salto atrás. Ahora multiplica por 81/2000. `--prueba-reloj 440` arranca cerca de ese punto.
- **Sonido mono:** `OSSetSoundMode` escribe la SRAM por EXI y el runtime se paraba. `UnlockSram` (80205298, orden y
  firma) es la traducida (17.40) y la SRAM se guarda en `sram.bin`, junto a la carpeta de la tarjeta. El modo de sonido no va
  en la partida.
- **Fecha:** la base de tiempo arrancaba en 0 (partidas del 1-1-2000). Ahora, con la fecha, como en Dolphin. Con
  `--semilla` sigue en 0, para que las pruebas se repitan.

### 17.27 Mando y teclado (M2, en curso; 27-12-2026)

**Mando físico:** funciona en la Deck en modo juego (probado por el usuario). En el PC, sin probar.

**Teclado** (`set_keyboard_defaults`, `runtime/src/main.cpp`), en el puerto 1 y a la vez que el mando. Son teclas
por posición, así que no dependen del idioma:

| Mando | Teclas | Mando | Teclas |
|---|---|---|---|
| Palanca | W A S D | Y | I |
| Cruceta | flechas | L | U |
| Palanca C | T F G H | R | O |
| A | K o espacio | Z | P |
| B | J | START | Intro |
| X | L | | |

Probado en Windows mandando pulsaciones a la ventana: START, palanca, cruceta y A, del título a OPTION.

**Vibración: pendiente.** `PADControlMotor` (80213B48) solo tiene la prueba de orden. Falta la traza en ModernGekko.

**Vídeo del opening en la Deck: arreglado (17.29).** Con la espera desactivada (`--espera-activa 0`), el usuario oyó el
sonido mal hacia la mitad. La salida no tuvo cortes. En las lecturas 5040-5280 baja el trabajo, la CPU cae de 3,5
a 2,4 GHz y sigue ahí hasta la 5460, con el hilo del juego ocupado casi todo el tiempo desde la 5280.

- **No es falta de potencia, es el coste del código traducido.** `--perfil` en el PC libre (i7-12800H): el hilo
  804006A0 de CRI se lleva el 59 % de un núcleo durante el vídeo. De ese hilo, el 51 % es una sola función,
  8027C0DC (904 bytes, casi toda `ps_add`, `ps_sub`, `ps_mul`, `psq_lu` y `psq_stu`).
- En la Deck son 130 millones de instrucciones por fotograma, frente a unos 74 del combate (17.23). La GameCube
  tiene unos 8 millones de ciclos por campo.
- Arreglo en 17.29.
- En el PC, sin otra carga, el vídeo va fluido y suena bien (probado por el usuario). Se ve entrelazado (issue aparte).

### 17.28 Datos en pantalla y registro (27-12-2026)

**F1**, o **Select + R1** en el mando (`runtime/src/osd.cpp`): FPS y peor fotograma del último segundo, gráfica de
los últimos 180, ms del hilo del juego y de dibujo, shaders nuevos, colchón y cortes de sonido, CPU de todo el
equipo, GHz (solo Linux) y el último tirón con su causa probable. `--osd` empieza con ellos.

**Registro:** una línea por segundo en `registros/registro-FECHA.csv`, en la carpeta de datos del usuario. Se guardan
los diez últimos. Con guion o semilla no se escribe, salvo con `--registro DIR`.

La causa es una regla simple: shaders nuevos en ese fotograma; si no, equipo por encima del 90 % de CPU; si no,
dibujo o juego si pasan de la mitad del fotograma; si no, «otra».

### 17.29 Coma flotante por parejas más barata (27-12-2026)

**Causas**, vistas en el código máquina de 8027C0DC:
- gcc no metía en línea las funciones `static inline` del parche 0002: una llamada por operación.
- Cada operación leía y reescribía FPSCR para apuntar FPRF, así que esperaban unas por otras. En todo el DOL solo
  hay tres `mffs` (801FEA68, 80200BD8 y 80201358).

**Cambios** (`runtime/third_party/GXRuntime`, parche 0003, y `patches/DolRecomp/0003`):
- `ps_add`, `ps_sub`, `ps_mul`, `psq_l` y `psq_st` (tipos 0 y 7) con SSE2 y siempre en línea. Los casos raros van a
  las funciones de antes.
- FPRF aplazado (`fprf_pending`): se guarda el último resultado y se calcula al leer FPSCR, al cambiar parte de él o
  en `fcmp`. También lo usan `fadds`, `fsubs` y `fmuls`.

**Pruebas** (`tools/fpcheck`): 24 millones de operaciones y 20.000 llamadas a la función real, con infinitos, NaN y
denormales: registros, FPSCR y memoria idénticos. Demo: 20 de 20 capturas idénticas píxel a píxel a las de antes.

| | Antes | Ahora |
|---|---|---|
| 8027C0DC, gcc, por llamada | 13,9 µs | 6,8 µs |
| Hilo del vídeo en el PC (Windows, clang-cl) | 59 % de un núcleo | 36 % |
| Trabajo por fotograma en el vídeo (mismo PC) | 10,9 ms | 7,1 ms |

**En la Deck, en modo juego** (`tools/deck/medida/gatcha-medida.sh`, que ahora hace el opening y la demo): el opening
suena bien de principio a fin, y la demo va bien (de oído y a la vista, por el usuario).

| | Antes | Ahora |
|---|---|---|
| Opening: trabajo por fotograma, por tramos de 600 | 15,4 a 16,7 ms | 13,1 a 14,4 ms |
| Opening: peor fotograma | 55,1 ms | 18,6 ms |
| Opening: instrucciones por fotograma (tramos cargados) | 131-134 millones | 107-110 millones |
| Opening: fotogramas perdidos | 4 | 0 |
| Demo (lecturas 4400-5389): trabajo, media y p95 | 12,4 y 14,4 ms | 11,6 y 13,1 ms |
| Demo: FPS | 59,9 | 59,8 |

- Sonido del opening: 29.930 bloques, 0 cortes, 0 tirados.
- El "antes" del opening es una pasada con `--espera-activa 0` y el "ahora" lleva la espera automática: la mejora mezcla
  las dos cosas, aunque en los tramos cargados la frecuencia es la misma (3,5 GHz). La demo es con espera automática en las dos.
- El margen en el vídeo sigue siendo justo: el p95 del trabajo está en 16,8 ms. Siguiente paso si hiciera falta: las
  etiquetas de entrada de cada instrucción, que impiden guardar valores en registros.

### 17.30 Release 0.1.0 (alfa) para RecompLauncher (27-12-2026)

**Reparto.** En la release van compilados `gatcha-runtime` (aurora, Dawn, SDL3), `gatcha-dol` y `dolrecomp`. En la
máquina del jugador, `gatcha-force --prepare` (`runtime/launcher`) saca `main.dol` de la ISO, lo traduce y compila
`build/gg4e08_module.so` con el toolchain de la release. El runtime lo carga con `dlopen` y comprueba antes que
`CPUState` mide lo mismo en los dos. El resto del disco se lee de la ISO al jugar. Se monta con `make tarball`.

**Carpeta de datos** (`--datos`): `user/GC/USA/Card A` (partidas), `user/GC/sram.bin`, `config`, `cache`
y `logs`, con una carpeta por sesión (`runtime/src/session_log.hpp`; hasta la 0.3.0, `registros`, `logs` y `fallos`). Tras un `prepare` correcto se borran `build/gGG4E08_recomp.so` y `game/`, de las 0.0.x.

**Informe de fallos** (`runtime/src/crash.cpp`): `logs/FECHA_HORA/fallo.log` con versión, causa, registros del juego y el
registro de la sesión y la pila. Lo dejan las caídas del programa y las paradas del runtime.
Cerrar la ventana no.

**Importar de Dolphin** (`MemoryCard::import`): un `.gci`, o la partida de `GG4E08` de una `.raw`. La que había pasa a
`sustituidas/`. Sin pedirlo, solo se importa si nunca ha habido partida y hay un `MemoryCardA*.raw` en `user/GC`.

**Pruebas:**
- `prepare` completo en WSL (i7-12800H, 20 hilos), en una ruta con espacios, tilde y apóstrofo, con `PATH` vacío y
  restos de la 0.0.x: 354 s, módulo de 70 MB, restos borrados y `SRAM.raw` intacto. Otra pasada: `Already built`. Otro
  disco: `wrong-input`. **Sin medir en la Deck.**
- Arranque desde esa carpeta: 400 fotogramas y salida 0. Con `kill -SEGV`: informe con pila y salida 139.
- Módulo con clang 23 `-O3` (`tools/fpcheck`): 20 millones de operaciones y 20.000 llamadas a 8027C0DC, idénticas bit a
  bit. Por llamada, 6,42 µs; con gcc, 6,78.
- Partida real hecha con ModernGekko: importada, cargada desde el título y continuada en el mapa (Windows).
- `tools/comprueba-release.cpp`: ningún fichero de la release lleva 64 bytes seguidos de `main.dol`, sin contar
  tablas genéricas (enteros consecutivos, mayúsculas y minúsculas, zigzag de JPEG).

**Vibración, lo averiguado** (sin empezar el código): `PADControlMotor` 80213B48 (canal, orden) llama a `SISetCommand`
con `0x40 << 16 | modo | orden` y a `SITransferCommands` (retornos 80213BC4 y 80213BC8). La llaman 8010D450
(secuencias) y 8010D8F8 (orden 0 o 2). Las peticiones entran por 8010D880(jugador, patrón), desde 80068124
(combate) y 800FF8C4 (OPTION: activar la vibración lanza el patrón 5). Para la traza en ModernGekko, el guion
`1000:START,1200:RIGHT,1260:UP,1330:A` lleva a OPTION con la tarjeta vacía.

### 17.31 Paradas por shaders nuevos (27-12-2026)

aurora ya guardaba en disco los shaders vistos: su configuración (`cache/aurora/pipeline_cache.db`) y lo compilado
(`dawn_cache.db`). Al arrancar los prepara en segundo plano. Demo en Windows, semilla 0x1234, 5.200 fotogramas y
una carpeta `--datos` vacía: 25 paradas de más de 25 ms en la primera sesión y **ninguna en la segunda**. Faltaba la primera vez: un
solo hilo de compilación, y el hilo que graba el fotograma esperaba cada shader nuevo antes de pedir el siguiente.

`patches/aurora/0001-shaders-en-paralelo.patch`:
- Hasta 4 hilos (la mitad de los del equipo). Solo uno prepara la caché al arrancar, como antes.
- Grabar el fotograma ya no espera: encola. Espera el hilo de dibujo de aurora al llegar a un dibujo cuyo shader
  no está. No se omite ningún dibujo.
- Si la espera pasa de 50 ms, ese hilo presenta otra vez el último fotograma con el icono «Preparando gráficos». Si
  pasa de 20 ms, el icono sigue 700 ms más para que no parpadee. El icono lo dibuja el runtime (`draw_pipeline_notice`).

Misma demo, caché vacía, hasta el fotograma 5.400:

| Windows, 209 shaders | Antes | Ahora |
|---|---|---|
| Suma de las paradas de más de 25 ms | 13,3 s | 3,2 s |
| La peor | 3,43 s (44 shaders) | 0,80 s (54 shaders) |

- Imagen: 8 de 8 fotogramas (4400-4403 y 4900-4903) idénticos píxel a píxel entre las dos versiones.
- Icono durante la espera: visto en Linux leyendo la ventana del runtime con `XGetImage`. En Windows, `PrintWindow`
  no responde mientras el hilo principal espera; ahí se ha visto el icono después de la espera.
- **Sin medir en la Deck.**

### 17.32 Combate cargado: runtime más barato (28-12-2026)

Bajadas a 30-40 FPS en un combate jugado en la Deck: el hilo del juego tardaba 17-20 ms por fotograma. Combate
reproducible con guion (Sunnyside Park, semilla 0x1234, lecturas 3500-4399), medido **en WSL (i7-12800H), no en la
Deck**; tres pasadas alternadas por versión.

- **Ganchos:** la búsqueda binaria en cada función sustituida pasa a una tabla con un sitio por instrucción.
- **Puente GX:** búfer propio que escribe cada valor de una vez en lugar de byte a byte, y la disposición del
  vértice se calcula al cambiar el formato y no en cada dibujo.

| CPU del hilo del juego por fotograma | Antes | Ahora |
|---|---|---|
| Media (las tres pasadas) | 8,90 ms (8,61, 9,15 y 8,94) | 8,37 ms (8,53, 8,29 y 8,29) |
| De ella, puente GX | 0,88 ms | 0,63 ms |

Lo que recibe aurora es lo mismo: en 2.725 fotogramas con la misma entrada (`--volcado-gx`, 151 MB) solo cambian los
punteros a la RAM, todos con el mismo desplazamiento. Solo 74 de ellos son del combate: dos ejecuciones no llevan los
mismos fotogramas.

Perfil del mismo combate, versión anterior: ninguna función del juego pasa del 1,1 %. Matrices y vectores del SDK,
10,1 % con sus ayudas. Versiones SSE2 de `ps_madd` y familia (idénticas bit a bit en 240 millones de casos) no dan
ganancia medible aquí (8,52 ms de media). En la Deck, con más carga, sí: ver 17.33.

### 17.33 Traductor: menos entradas y `pc` bajo demanda (28-12-2026)

Perfil en la Deck (demo, lecturas 4400-5389, 3,5 GHz): memoria 20,6 % del tiempo, coma flotante 20,1, instrucciones
propias del juego 19,7, saltos y despachos 17,0, runtime 12,3, guardar `pc` 5,4, otros 4,9. Ninguna función destaca:
la mejora tenía que venir del traductor.

**Opción `--c-reduced-entries` de DolRecomp** (`patches/DolRecomp/0004`, `patches/runtime-GXRuntime/0005`):
- **Entradas.** Antes se podía entrar en una función por cualquiera de sus instrucciones, y el compilador no podía tener
  los registros del juego en los del procesador. Ahora solo por 83.056 de 701.464: destinos de `bl` y de saltos hacia
  atrás o a otro bloque, vueltas de llamada, y toda constante del DOL que sea una dirección de código.
- **Copia de reserva.** Cada bloque lleva otra versión con todas las entradas, compilada con `-O1`. Si se salta a una
  dirección no prevista, se sigue por ella. El registro nombra cada dirección la primera vez
  (`[módulo] entrada por la copia de reserva en …`) y, al cerrar, las veces de cada una.
- **`pc`** solo se guarda donde se lee. En un informe de fallo puede ser el de una instrucción anterior.
- **RAM:** una sola comparación por acceso. Lo demás, incluida la FIFO de GX (0xCC008000), va por la función de siempre.
- **Matrices:** `ps_madd` y familia con SSE2 (`patches/runtime-GXRuntime/0004`).

**Prueba:** `tools/verifica` ejecuta cada tramo con los dos módulos desde el mismo estado y compara registros, escrituras
en la RAM (orden y valor), datos de la FIFO y contactos con el runtime. Módulo de la 0.1.0 contra el nuevo, en Linux:

| | Hasta la lectura | Tramos | Escrituras | Diferencias |
|---|---|---|---|---|
| Demo | 5527 | 161 millones | 1.174 millones | 0 |
| Combate del guion | 4931 | 118 millones | 851 millones | 0 |
| Opening (`op.sfd` entero) | 9056 | 67 millones | 567 millones | 0 |

- No se compara `pc` al entrar en una función del SDK sustituida: nadie lo lee y el módulo nuevo no lo guarda.
- La reserva se compara compilada con `-O0`: con `-O1` y el diario de escrituras, clang agota la memoria.
- Entradas inesperadas: 8 direcciones, una vez cada una, las mismas en las tres pruebas.

**Medidas**, 0.1.0 contra el paquete 0.1.1 (shaders en paralelo, 17.32 y esta sección). Deck enchufada, en modo
escritorio, pasadas alternadas; trabajo del hilo del juego por lectura del mando:

| | 0.1.0 | 0.1.1 |
|---|---|---|
| Deck, demo: media | 11,96 ms (12,08, 11,95 y 11,86) | 8,21 ms (7,99, 8,22 y 8,43) |
| Deck, demo: p95 | 13,3 a 13,8 ms | 9,3 a 10,4 ms |
| Deck, combate del guion: media | 8,63 ms (8,68 y 8,58) | 7,85 ms (7,83 y 7,87) |
| Deck, `prepare` | unos 12 min | 7 min 29 s |
| Módulo del juego | unos 70 MB | 112 MB |

**Sesión jugada en la Deck** (modo juego, 294 s, dos combates; registro por segundo): el trabajo del juego no pasa de
10,7 ms de media en ningún segundo (en la sesión de la 0.1.0, 17-20 ms en el combate cargado; no es el mismo combate).
8 segundos por debajo de 55 FPS, ninguno seguido de otro: 7 por shaders nuevos y uno por el propio juego; el peor
fotograma, 282 ms. 0 cortes de sonido, y la partida se guarda. Entradas inesperadas: las mismas 8.

- El combate del guion no es comparable del todo: con la 0.1.1 la carga es tan baja que la espera activa automática no
  salta y el procesador va a unos 2,3 GHz, no a 3,5.
- `prepare` en la Deck: nunca menos de 6,1 GB de memoria libre. En el portátil (WSL), 3 min 20 s.
- Windows (clang-cl), demo, una pasada: 6,85 y 4,62 ms. «Antes» es el ejecutable anterior a esta sección.

### 17.34 Escalador de textos (28-12-2026)

Las texturas de textos, menús y HUD se amplían al cargarlas (#3; investigación en `docs/ANALISIS.md`, «Textos»).
El original sale siempre de la ISO del jugador: no se guarda ni se distribuye ninguna textura.

- **Método:** interpolación bicúbica y más contraste entre el mínimo y el máximo de los 3x3 texels vecinos, con
  SSE2. Está en `patches/aurora/0002-escalador-de-textos.patch`.
- **Factor:** `--escalado-textos auto|1|2|3|4`. Automático: x2 hasta 960 líneas (la Deck), x3 hasta 1440 y x4 después.
- **Qué se amplía:** C4 e IA4 sin mipmaps ni repetición. De las C8, solo 21 rótulos e iconos de botones, elegidos
  mirando las 305 que hay sin comprimir en `afs_data.afs` (`runtime/src/text_textures.hpp`).
- **Qué no:** retratos de borgs y personajes y miniaturas de escenarios (C8), ni los demás formatos. El usuario
  pidió no tocar los borgs: ampliados quedaban raros.

Windows (clang-cl), CHALLENGE con combate hasta el fotograma 3300:

| | x1 | x2 | x4 |
|---|---|---|---|
| Texturas ampliadas | 0 | 19 | 19 |
| Memoria | 0 | 14,3 MB | 57,0 MB |
| Tiempo en total | 0 | 47,8 ms | 108,4 ms |
| La más lenta | 0 | 7,5 ms | 17,2 ms |

Tiempos con otra compilación en marcha a la vez, así que son un máximo. Cada textura se amplía una vez, al cargarla.

Comparación de x1 con x4 en tres fotogramas (número de jugadores, «SELECT A FORCE» y combate): cambian el 4,1, 3,0 y
1,2 % de los píxeles, todos en textos, iconos y HUD. El borg de «SELECT A FORCE» no cambia.

**En la Deck** (28-12-2026, modo juego, `gatcha-medida-textos.sh`; demo de combate, cuatro pasadas seguidas):

| Pasada | Escalador | Trabajo del juego (media / p95) | aurora | GPU | Potencia |
|---|---|---|---|---|---|
| t1 | No | 6,25 / 6,86 ms | 0,39 ms | 14 % a 498 MHz | 3,5 W |
| tA | x2 | 9,92 / 11,41 ms | 0,43 ms | 12 % a 363 MHz | 6,8 W |
| tB | x2 | 9,61 / 10,72 ms | 0,44 ms | 10 % a 335 MHz | 6,9 W |
| t2 | No | 9,50 / 10,89 ms | 0,44 ms | 9 % a 363 MHz | 6,9 W |

- Con t2, la comparable, no hay diferencia fuera de lo que varían tA y tB entre sí. Las cuatro van a 60 FPS (59,8 y
  59,9) y sin cortes de sonido.
- 8 texturas, 4,0 MB y 25 ms en total; la más lenta, 6,4 ms. Ningún fotograma pasa de 25 ms por ampliar: los tres
  con más trabajo de aurora (lecturas 968, 2251 y 4161) duran lo mismo o casi en t2.
- **t1 no es comparable:** en ella no saltó la espera activa automática, que en las otras tres mantiene el procesador a
  3,5 GHz. Tampoco tiene los picos de las lecturas 4161, 4374 y 5313, que sí salen en las otras tres, con y sin
  escalador. Es una pista para esos picos, sin investigar.

### 17.35 Volumen de música y efectos (28-12-2026)

El menú OPTION del juego tiene BGM, SFX y VOICE por separado, con cinco niveles cada uno (#17). Comprobado en Windows
con `--volcado-audio`, la misma semilla y el mismo recorrido, moviendo el cursor para que suenen efectos:

| Comparación | Música | Seis efectos del cursor |
|---|---|---|
| BGM al máximo o al mínimo | 1,660 veces más alta al máximo | |
| SFX al máximo o al mínimo, con BGM al mínimo | Idéntica (ganancia 1,000) | Lo único que cambia |

- El nivel más bajo no es silencio: deja la música al 60 % de la amplitud.
- VOICE se ve en el menú; su efecto no se ha medido.

### 17.36 Fichero de ajustes (28-12-2026)

Fase 1 de `docs/MENU-AJUSTES.md`. `runtime/src/settings.cpp` lee `{data}/config/ajustes.ini`, el mismo fichero que
escribe RecompLauncher (`config` y `settings` de `recomplauncher.json`). Sin `--datos`, está en la carpeta de datos del
usuario.

| Clave | Valores |
|---|---|
| `[Pantalla] resolucion` | `auto` o de 1 a 4 veces 640x480 |
| `[Pantalla] completa` | `auto`, `si`, `no`. `auto`: completa solo desde Big Picture |
| `[Pantalla] rendimiento` | `si`, `no`. Se guarda también al cambiarlo con F1 o Select + R1 |
| `[Textos] ampliacion` | `auto` o de 1 (sin ampliar) a 4 |

La línea de órdenes manda sobre el fichero y no se guarda. Con guion o semilla no se lee, salvo con `--ajustes FICHERO`.

**Pruebas:**
- `gatcha-prueba-ajustes` (`tools/ajustes`), en Linux también con ASan y UBSan: fichero que falta, vacío, con basura,
  demasiado grande o ilegible, claves desconocidas y repetidas, valores que no valen, CRLF y BOM.
- Windows: resolución x1, x4 y automática distintas en captura; un valor malo se avisa y se ignora; F1 dos veces guarda
  `si` y `no` y deja lo demás como estaba.
- `recomplauncher.json` cumple el esquema publicado. **Sin probar dentro de RecompLauncher** ni en la Deck.

### 17.37 Menú dentro del juego y pausa (28-12-2026)

Desde el 30-12-2026, en `feat/menu-tv`, el dibujo y los canales son otros, y en OPTION el juego no se para: `docs/MENU-AJUSTES.md`, «Fase 2: el menú en
la tele». La pausa es la misma.

Fase 2 de `docs/MENU-AJUSTES.md`: `runtime/src/menu.cpp` (dibujo y ajustes) y `menu_input.cpp` (mando). Se abre con Select
al soltarlo solo, Esc o F2.

**Pausa** (`Guest::pause_point`). El juego no se para en `PADRead`, como decía el plan, sino al cerrar un fotograma: en
`PADRead` podría quedar uno a medio enviar y el hilo principal lo estaría esperando. El hilo del juego se queda ahí y se
para la salida de sonido sin vaciar su cola. Al seguir, se corren el origen de su reloj y las marcas de las medidas, así
que para el juego no ha pasado el tiempo. Con la tarjeta ocupada o sin volcar al fichero, espera a un fotograma posterior.
La hora del juego (la fecha de las partidas) se retrasa lo que dure la pausa, como ya pasaba con las paradas del host.

**Imagen.** Con el juego parado se presentan fotogramas vacíos: aurora conserva la XFB y la vuelve a enseñar con el menú
encima. No hizo falta otro parche.

**Letra.** Droid Sans, que ya se descargaba para la fuente del sistema: ahora va también `bin/DroidSans.ttf`.

**Opciones de prueba:** `--prueba-pausas CADA MS` abre el menú cada tantos fotogramas; `--prueba-mando MS:BOTONES,...`
usa un mando virtual de SDL, que recorre el mismo camino que uno de verdad.

**Pruebas en Windows**, con y sin pausas y la misma semilla:

| Escena | Pausas | Resultado |
|---|---|---|
| Presentación y menú, con sonido | 123 | 0 cortes; retrazado a 16,683 ms de media; mismo sonido (correlación 1,0) |
| Vídeo del opening, con sonido | 145 | 0 cortes; mismo sonido (correlación 1,0) |
| Combate (2 menús y 3 fotogramas de combate) | cada 38 fotogramas | 5 de 5 capturas idénticas píxel a píxel |
| Guardar desde OPTION | 760 | Mismas 1506 órdenes de tarjeta; la partida se carga bien |

- La partida guardada con pausas difiere de la otra en 626 bytes, los mismos que dos guardados sin pausas entre sí.
- Mando virtual: Select abre, Select + R1 no abre y enseña el rendimiento, B cierra. Teclado: Esc y F2.
- Cambiar resolución, textos y pantalla completa con el juego parado se aplica y se guarda.
- `gatcha-prueba-ajustes` cubre Select solo, repetición, palanca y botones que el juego no debe ver (Windows y Linux).
- Linux (WSL): 89 pausas, 0 cortes; el menú abre, cambia y cierra.

**En la Deck (28-12-2026):** el usuario ha probado la versión de prueba y todo va bien. **Sin medir:** la memoria al subir la
ampliación en pleno combate.

### 17.38 Efectos de sonido sin hacer: aviso en vez de parada (28-12-2026)

Los canales auxiliares, los modos Dolby y el retardo entre oídos cerraban el juego. Ahora se avisa una vez en el registro
(`[audio] aviso: …`) y se sigue sonando sin ese efecto; el informe de salida cuenta en cuántos ciclos se han pedido. Lo mismo con
el remuestreo polifásico (se usa el lineal), los formatos de muestra que no son de ARAM (silencio en esa voz) y las
direcciones fuera de la memoria (se salta esa voz o ese cambio).

- **Dolby:** se mezcla en estéreo. **Canales auxiliares:** falta lo que devuelven sus callbacks (reverberación, eco).
- `--prueba-ax dolby,aux,itd,cambios` los fuerza en la RAM desde los 20 s.

**Prueba (Windows, demo, 54 s, semilla 0x1234):** sin forzar, y con cada uno de los cuatro forzado, 0 cortes y el juego sigue. Desde
los 34 s, el sonido es idéntico muestra a muestra al del ejecutable anterior. Entre los 26 y los 32 s también varían dos pasadas
normales. El juego no ha pedido ninguno de estos efectos por su cuenta en lo que se ha jugado. **Sin probar:** el remuestreo
polifásico y los formatos raros.

### 17.39 La 0.2.0: vibración, salir, vídeo sin líneas, RVZ y GCZ (30-12-2026)

**Vibración.** `PADControlMotor` (80213B48) se queda traducida; no hay ganchos nuevos, así que el módulo no cambia. Solo manda la orden si
el canal está en la máscara de activos (r13-20380, 80213B70-80213B80) y su tipo no lleva el bit 0x20000000 (80213B88-80213B90). `PADRead`
nativa rellena la máscara, `SIGetType` da 0x09000000 con mando, y `SISetCommand` nativa guarda la orden. El hilo principal la pasa a
`PADControlMotor` de aurora, y para los motores con el menú abierto y al salir.
- El juego empieza con RUMBLE en OFF: 8008BCE8-8008BCEC pone a 0 los bits por jugador (+48).
- Prueba: mando virtual y RUMBLE 1P en ON desde OPTION: `vibración del mando: 32767 32767` y después `0 0`. **Sin probar:** un mando de verdad.

**Salir del juego.** Última fila del menú, con confirmación. Se cierra cuando el juego ya está parado, es decir, sin nada pendiente en la
tarjeta (17.37). Prueba con mando virtual: código 0 y sin informe de fallo.

**Vídeo del opening (#22).** Es animación de 24 imágenes por segundo pasada a 30 mezclando campos. En los cuadros peinados, las líneas pares
son de una imagen y las impares de otra, y las que faltan están en el cuadro anterior. `video_fields.cpp` se queda con lo menos peinado: el cuadro
tal cual, o sus pares con las impares del anterior. Donde no encaja ninguno (cortes, cuadros saltados), mezcla solo los píxeles peinados.
- Dónde: 801B79EC convierte cada cuadro (802AB110) y llama a `DCFlushRangeNoSync` (vuelta 801B7AE8), que ya era un gancho. Plano de luz, 640x448 en I8.
- El color no se toca: ya viene mezclado del codificador, sin líneas.
- 1420 cuadros a velocidad real: 813 sin tocar, 601 rehechos y 6 mezclados. En los rehechos, de un 34 % de píxeles peinados a un 0,01 %. Tarda 0,13 ms
  por cuadro en el portátil. **Sin medir en la Deck.**
- `--video-original` lo quita. `gatcha-prueba-video` lo comprueba con imágenes inventadas.

**RVZ y GCZ (#16).** nod ya los leía; faltaba que el lanzador los aceptase. La demo, con los tres formatos a la vez en el portátil, 117 lecturas:

| Formato | Media por lectura | Peor fotograma, leyendo |
|---|---|---|
| ISO | 0,25 ms | 2,0 ms |
| RVZ (zstd 19, bloques de 128 KB) | 0,84 ms | 8,1 ms |
| GCZ | 1,79 ms | 17,8 ms |

**Mensajes de `--prepare`** en español o en inglés según `LC_ALL`, `LC_MESSAGES` o `LANG`.

### 17.40 Funciones del SDK sin reescribir: solo los registros (31-12-2026)

`VIInit`, `OSGetResetButtonState`, `UnlockSram` y `AIInit` eran versiones en C++ escritas siguiendo el desensamblado. Ya no
están: se ejecuta la función del disco del jugador, traducida, y el runtime solo contesta a los registros de hardware que toca.

- **Mecanismo:** `sdk::Registers` (`runtime/src/sdk/sdk.hpp`): tramo de código, tramo de registros y dos funciones, leer y
  escribir. Fuera de esos tramos, un acceso al hardware sigue parando el runtime.
- **VI:** contesta el control que deja el IPL e ignora lo demás. Los retrazados empiezan al desenmascarar su interrupción.
- **Botón de reset:** siempre suelto.
- **SRAM:** `UnlockSram` la corrige y la manda por EXI con funciones también traducidas; al otro lado está el chip de 64 bytes, que se
  guarda en `sram.bin`.
- **AI:** AICR y AIVR son el estado que ya leían las funciones nativas.

La lista de ganchos no cambia, así que el módulo es el mismo y no hay que recompilarlo.

**Comprobado** contra la versión anterior, con la misma semilla, volcando los 24 MB de RAM en `GXInit` y tras `AIInit`, y después de tres
llamadas a `OSSetSoundMode`: lo que calculan las cuatro queda igual, y `sram.bin` es idéntico. Cambian la hora, restos de la pila, el
estado del canal EXI (que antes no se tocaba) y dos registros volátiles guardados cuando un retrazado corta `GXInit` en otra vuelta
de un bucle. Imagen de la demo, en Windows (D3D12 y Vulkan) y en Linux: idéntica en todos los fotogramas que coinciden.

**En la Deck (1-1-2027):** el usuario confirma que va bien y que el mono se conserva. `sram.bin` queda con flags 0x28 (0x2C es estéreo) y no cambia al
volver a arrancar.

**Qué hace el mono (1-1-2027):** el port hace lo mismo que el original. Misma demo y semilla (`0x1234`), con la SRAM en estéreo (0x2C) o en mono (0x28),
y muestras en las que el canal izquierdo y el derecho son distintos:

| | Estéreo | Mono |
|---|---|---|
| ModernGekko (`tools/axprueba`, 75 s) | 1.958.737 | 0 |
| Port (`--volcado-audio`, 83 s) | 2.269.019 | 0 |

Una medida anterior decía que en el port los canales seguían siendo distintos en mono. Estaba mal hecha: el `sram.bin` de la prueba tenía mal la suma de
control, el runtime lo descartó («[sram] fichero dañado») y las dos grabaciones eran en estéreo.

### 17.6 Hitos rehechos

| Hito | Qué funciona | Validación |
|---|---|---|
| **M0. Título** | Arranca sin ModernGekko y llega a la pantalla de título dibujada con aurora. Sin sonido ni mandos; vale lento o con fallos gráficos. Windows nativo; compila en Linux | Mismas líneas de `OSReport` y mismos ficheros leídos, en el mismo orden, que ModernGekko; los 4 hilos de CRI creados; captura del título frente a la de ModernGekko |
| M1. Intro con sonido | AX nativo a nivel de API (`0xE2136399`), salida SDL3; vídeo `op.sfd` y ADX | Envolvente y desfase de audio contra ModernGekko |
| M2. Mandos y tarjeta | PAD sobre SDL3/aurora, CARD en `.gci` | Guion de mando desde el arranque |
| M3. Combate jugable | Copias de EFB, lecturas de EFB, lo que falte del puente | Demo de batalla y combate por guion contra capturas de ModernGekko |
| M4. Deck y release | Ritmo, rendimiento, empaquetado | `deck-bench`; a la Deck solo cuando arranque en el PC, preguntando antes |

## Apéndice A. Funciones del SDK localizadas en el DOL de Gotcha Force

> **Erratas (21-12-2026, sección 17.3):** `8020D4FC` es `DVDReadAsyncPrio`, no `DVDInit`;
> `8020D438` no es `DVDReadAsyncPrio`; `DVDInit` es 8020D798 según la firma y los registros
> (en conflicto con las pruebas de orden); `80203C04` es `__OSUnmaskInterrupts` y
> `__OSDispatchInterrupt` está en 80203C8C. El mapa vigente es `docs/SDK-GG4E08.md`.

¹ = localizada por orden y tamaño parecido (no idéntico). Sin marca = tamaño idéntico al de
Melee. Ojo: `OSLoadFPUContext` y `OSSaveFPUContext` comparten dirección en el `symbols.txt` de
Melee, y por eso salen con la misma aquí.

**OS (hilos, interrupciones, contexto, memoria)** (64 localizadas; 9 de ellas en la lista de Melee Unlocked):
`OSAllocFromHeap` 801FFD38, `OSFreeToHeap` 801FFE34, `OSSetCurrentHeap` 801FFEB0, `OSInitAlloc` 801FFEC0, `OSCreateHeap` 801FFF30, `OSDestroyHeap` 801FFF9C, `OSCheckHeap` 801FFFB0, `OSGetArenaHi` 80200310, `OSGetArenaLo` 80200318, `OSSetArenaHi` 80200320, `OSSetArenaLo` 80200328, `OSAllocFromArenaLo` 80200330, `__OSInitAudioSystem` 8020035C, `__OSStopAudioSystem` 80200518, `DCEnable` 802005F0, `__OSCacheInit` 80200934, `__OSLoadFPUContext` 80200A28, `__OSSaveFPUContext` 80200B4C, `OSLoadFPUContext` 80200C74, `OSSaveFPUContext` 80200C74, `OSSetCurrentContext` 80200C7C, `OSGetCurrentContext` 80200CD8, `OSSaveContext` 80200CE4, `OSLoadContext` 80200D64, `OSGetStackPointer` 80200E3C, `OSDisableInterrupts` 802037B4, `OSEnableInterrupts` 802037C8, `OSRestoreInterrupts` 802037DC, `__OSSetInterruptHandler` 80203800, `__OSGetInterruptHandler` 8020381C, `__OSInterruptInit` 80203830, `SetInterruptMask` 802038A4, `__OSMaskInterrupts` 80203B7C, `__OSDispatchInterrupt` 80203C04¹, `__OSModuleInit` 80204020, `__OSInitMemoryProtection` 80204204¹, `__OSUnlockAllMutex` 8020431C, `OSRegisterResetFunction` 802046E8, `__OSDoHotReset` 80204870, `OSResetSystem` 802048B8¹, `__OSResetSWInterruptHandler` 80204B70¹, `OSGetResetButtonState` 80204C94¹, `__OSInitSram` 802050A4¹, `__OSLockSram` 802051E0, `__OSLockSramEx` 8020523C, `__OSUnlockSram` 802055D4, `__OSUnlockSramEx` 802055F8, `__OSSyncSram` 8020561C, `OSGetSoundMode` 80205750, `OSSetSoundMode` 802057D0, `OSGetProgressiveMode` 80205874, `OSSetProgressiveMode` 802058E4, `OSInitThreadQueue` 80205F04, `OSGetCurrentThread` 80205F14, `OSDisableScheduler` 80205F20, `OSEnableScheduler` 80205F60, `__OSGetEffectivePriority` 80206008, `SelectThread` 80206204¹, `__OSReschedule` 8020642C, `OSCancelThread` 80206728, `OSResumeThread` 802068E4, `OSSuspendThread` 80206B6C, `OSSleepThread` 80206CDC, `OSWakeupThread` 80206DC8

**DVD** (41 localizadas; 9 de ellas en la lista de Melee Unlocked):
`Read` 8020C490, `SeekTwiceBeforeRead` 8020C5A0, `DVDLowRead` 8020C620, `DVDLowSeek` 8020C8B8, `DVDLowWaitCoverClose` 8020C94C, `DVDLowReadDiskID` 8020C978, `DVDLowStopMotor` 8020CA1C, `DVDLowRequestError` 8020CAA8, `DVDLowInquiry` 8020CB34, `DVDLowAudioStream` 8020CBD0, `DVDLowRequestAudioStatus` 8020CC68, `DVDLowAudioBufferConfig` 8020CCF4, `DVDLowReset` 8020CD90, `DVDLowBreak` 8020CE4C, `DVDLowClearCallback` 8020CE60¹, `__DVDLowSetWAType` 8020CE7C, `__DVDFSInit` 8020CEC0, `DVDConvertPathToEntrynum` 8020CEF8, `DVDClose` 8020D2B4, `DVDReadAsyncPrio` 8020D438¹, `DVDInit` 8020D4FC¹, `cbForStateReadingFST` 8020D728¹, `cbForStateGoToRetry` 8020DED4¹, `cbForStateCheckID2` 8020E168¹, `cbForStateMotorStopped` 8020E6EC¹, `DVDReadAbsAsyncPrio` 8020F380, `DVDReadAbsAsyncForBS` 8020F45C, `DVDReadDiskID` 8020F52C, `DVDReset` 8020F78C, `DVDGetDriveStatus` 8020F81C, `DVDSetAutoInvalidation` 8020F8C8, `DVDCancelAsync` 8020F928¹, `DVDCancel` 8020FBA4¹, `DVDGetCurrentDiskID` 8020FC74, `DVDCheckDisk` 8020FC7C¹, `__DVDPrepareResetAsync` 8020FD74, `__DVDClearWaitingQueue` 8020FE90, `__DVDPushWaitingQueue` 8020FEC8, `__DVDPopWaitingQueue` 8020FF30, `__DVDCheckWaitingQueue` 8020FFD0, `__DVDDequeueWaitingQueue` 80210028

**SI / PAD** (12 localizadas; 8 de ellas en la lista de Melee Unlocked):
`SIEnablePollingInterrupt` 80209B44, `SIRegisterPollingHandler` 80209BDC, `SIUnregisterPollingHandler` 80209CA8, `SIInit` 80209D9C¹, `__SITransfer` 80209E50, `SIGetStatus` 8020A05C, `SISetCommand` 8020A0D8, `SITransferCommands` 8020A0EC, `SISetXY` 8020A0FC¹, `SIEnablePolling` 8020A168, `SIDisablePolling` 8020A204, `SIGetResponseRaw` 8020A270

**EXI** (13 localizadas; 11 de ellas en la lista de Melee Unlocked):
`SetExiInterruptMask` 802074F8, `EXIImm` 802075EC, `EXIImmEx` 80207848, `EXIDma` 802078E8, `EXISync` 802079D4¹, `EXIClearInterrupts` 80207C20, `EXISetExiCallback` 80207C68, `__EXIProbe` 80207CE4, `EXIProbe` 80207E58, `EXIProbeEx` 80207ED8, `EXIAttach` 80207F8C, `EXIDetach` 80208098, `EXISelect` 80208154

**AI** (15 localizadas; 12 de ellas en la lista de Melee Unlocked):
`AIRegisterDMACallback` 802145F0, `AIInitDMA` 80214634, `AIStartDMA` 802146BC, `AISetStreamPlayState` 802146D4, `AIGetStreamPlayState` 802147AC, `AISetDSPSampleRate` 802147BC, `AIGetDSPSampleRate` 8021489C, `__AI_set_stream_sample_rate` 802148B0, `AIGetStreamSampleRate` 80214984, `AISetStreamVolLeft` 80214994, `AIGetStreamVolLeft` 802149B0, `AISetStreamVolRight` 802149C0, `AIGetStreamVolRight` 802149DC, `__AICallbackStackSwitch` 80214C80, `__AI_SRC_INIT` 80214CD8

**AR / ARQ** (4 localizadas; 4 de ellas en la lista de Melee Unlocked):
`ARRegisterDMACallback` 80214EBC, `ARStartDMA` 80214F00, `ARAlloc` 80214FF0, `ARFree` 80215058

**DSP** (3 localizadas; 0 de ellas en la lista de Melee Unlocked):
`__DSP_exec_task` 8021CCF0, `__DSP_boot_task` 8021CE90, `__DSP_insert_task` 8021D01C

**AX** (36 localizadas; 0 de ellas en la lista de Melee Unlocked):
`__AXAllocInit` 80216E94, `__AXPushFreeStack` 80216F48, `__AXPushCallbackStack` 80216F68, `__AXPopCallbackStack` 80216F78, `__AXRemoveFromStack` 80216F94, `AXFreeVoice` 80217028, `AXAcquireVoice` 802170A8, `__AXAuxInit` 8021721C¹, `__AXGetAuxAInput` 80217300, `__AXGetAuxAOutput` 80217354, `__AXGetAuxBInput` 802173D0, `__AXGetAuxBOutput` 80217404, `__AXGetCommandListCycles` 802176AC, `__AXGetCommandListAddress` 802176B4, `__AXClInit` 80217DA0¹, `__AXOutInitDSP` 802180DC¹, `__AXOutInit` 802181A8¹, `AXRegisterCallback` 80218548, `__AXGetStudio` 80218550, `__AXPrintStudio` 8021855C, `__AXSPBInit` 80218954, `__AXDepopVoice` 80218980, `__AXGetNumVoices` 80218A14, `__AXServiceVPB` 80218A1C¹, `__AXSyncPBs` 80219168¹, `__AXGetPBs` 802193E0, `__AXSetPBDefault` 802193EC¹, `__AXVPBInit` 8021942C, `AXSetVoiceState` 802196F0, `AXSetVoiceMix` 80219798¹, `AXSetVoiceVe` 802199EC, `AXSetVoiceAddr` 80219A44, `AXSetVoiceAdpcm` 80219B54, `AXSetVoiceSrc` 80219BF8, `AXSetVoiceSrcRatio` 80219C90, `AXSetVoiceAdpcmLoop` 80219D28

**CARD** (26 localizadas; 7 de ellas en la lista de Melee Unlocked):
`__CARDStart` 8021DAAC, `__CARDReadSegment` 8021DC60, `__CARDWritePage` 8021DD94, `__CARDEraseSector` 8021DEB0, `CARDInit` 8021DF90¹, `__CARDSetDiskID` 8021E044, `__CARDGetControlBlock` 8021E07C, `__CARDPutControlBlock` 8021E134, `CARDFreeBlocks` 8021E1C8, `__CARDRead` 8021F86C, `CARDGetXferredBytes` 8021F8D0, `__CARDAllocBlock` 8021FA8C, `__CARDFreeBlock` 8021FBA4, `__CARDUpdateFatBlock` 8021FC40, `__CARDUpdateDir` 8021FE8C, `__CARDCheckSum` 8021FF50, `VerifyID` 80220100, `__CARDVerify` 80220848, `CARDCheckExAsync` 802208D4, `CARDCheckAsync` 80220E64, `CARDProbeEx` 80220F58¹, `__CARDMountCallback` 802214E4¹, `CARDMountAsync` 8022161C, `__CARDFormatRegionAsync` 80221A48, `CARDFormatAsync` 802220A0, `__CARDCompareFileName` 802220E8

**VI** (1 localizadas; 0 de ellas en la lista de Melee Unlocked):
`VIWaitForRetrace` 802110D0

