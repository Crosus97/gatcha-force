# Roadmap

Estado: [x] hecho, [ ] pendiente.

**Dirección del proyecto (15-12-2026).** El objetivo es un port nativo:
- código del juego traducido con DolRecomp;
- funciones del SDK reimplementadas en nativo;
- renderizador GX propio y mezclador de audio nativo;
- sin emulación de hardware ni CoreTiming.

ModernGekko es un andamio temporal que se retirará. El camino principal es la fase C
(`docs/RUNTIME-NATIVO.md`). Las fases 1-3 describen el andamio actual.

## Fase 0: análisis

- [x] Verificar el dump y extraer el disco.
- [x] Identificar SDK, middleware y motor.
- [x] Recompilar `main.dol` con DolRecomp y compilar el C generado.

## Fase 1: primer arranque

- [x] `make check` y `make tools` en la máquina de desarrollo (WSL2, Ubuntu 24.04).
- [x] `make recompile` y `make run` con el backend C; anotado hasta dónde llega
      (`docs/ANALISIS.md`, "Primer arranque").
- [ ] `--headless` se cae en ImGui si no se pasa `--graphics Null`. Decidir si se
      documenta como parche para upstream.
- [ ] Averiguar qué lee el juego en el hueco 0x003D9960-0x26B49800 del disco, fuera del FST,
      y si ModernGekko lo sirve bien arrancando desde `extracted/`.
- [x] Con ventana llega a la pantalla de título (logos bien renderizados, 4:3).
- [x] Averiguar por qué baja de 30 a unos 10 FPS: en WSL el único dispositivo Vulkan es
      llvmpipe (CPU); con Null la CPU emulada va unas 3 veces más rápido.
- [x] `--graphics OGL` en WSL: no arranca (`Failed to initialize video backend!`). Descartado.
- [x] Medir el rendimiento con GPU real en la Steam Deck (`docs/ANALISIS.md`, "Rendimiento en la
      Steam Deck").
- [ ] Revisar los avisos de código automodificable (`docs/ANALISIS.md`).
      Decidir cuáles necesitan parche.

## Fase 2: entender el código

- [ ] Mapa de símbolos: firmas del Dolphin SDK y de HSD (decompilación de Melee).
      DolRecomp acepta un fichero MAP para nombrar funciones en la salida. Primer paso hecho
      por tamaño y orden de enlace (`docs/RUNTIME-NATIVO.md`, sección 2); falta completarlo
      para las funciones del SDK que reimplementa el runtime nativo.
- [ ] Documentar el formato de los contenedores AFS y de los ficheros que contienen.
      Referencia: proyecto NeoGF de Virtual World RE.

## Fase 2b: distribución con RecompLauncher (Easy Setup)

Objetivo: el launcher descarga la release, pide el disco del jugador, ejecuta prepare y juega.
La release solo lleva herramientas. El módulo se construye en la máquina del jugador.

- [x] Programa único `gatcha-force` (`src/gatcha-force/main.cpp`): `--prepare --game=<iso>
      --data <dir>` extrae, recompila y compila el módulo; sin prepare, arranca el juego.
      Genera `build.ninja` por su cuenta, sin cmake.
- [x] `make dist`: release en `dist/gatcha-force` con solo herramientas (42 MB sin toolchain).
- [x] Medir prepare de principio a fin (`docs/ANALISIS.md`).
- [x] Borrador de `recomplauncher.json`.
- [x] Toolchain en la release, fijado por URL, tamaño y sha256 (`tools/deps.json`):
      clang + lld de LLVM 23.1.3, ninja 1.13.2 y cabeceras de glibc 2.31. Enlace `-nostdlib`
      sin crt. Recortado a los 198 ficheros que abre la build y sin símbolos: 377 MB.
- [x] `gen_module_tables.py` portado a C++ (salida idéntica). Sin Python ni cmake.
- [x] Medir prepare con clang (568 s) y ThinLTO (633 s) frente a gcc (381 s).
- [ ] Evitar que `chunk_0161` (256 s con clang) quede para el final de la build.
- [x] Escrituras: todo en `{data}`; la caché de shaders de Mesa, con `MESA_SHADER_CACHE_DIR`.
      Sin autoactualización.
- [x] Release 0.0.1 en GitHub (`v0.0.1`).
- [x] 0.0.2: rutas de instalación con espacios, acentos y comillas (fallaba en la Deck desde
      RecompLauncher); licencias en el repo (GPL-3.0-or-later) y en la release.
- [ ] Prueba en la Steam Deck (`docs/PRUEBA-STEAMDECK.md`): tiempo de prepare, FPS, audio.
- [ ] Aceptar RVZ y GCZ (más adelante): `dolrecomp extract` solo lee `.iso` y `.wbfs`.
- [ ] Build de la release en el SDK de Steam Runtime sniper
      (`registry.gitlab.steamos.cloud/steamrt/sniper/sdk`): `moderngekko-run` pide GLIBC 2.38 y
      45 bibliotecas del sistema. En espera: primero se prueba en la Deck el build de WSL.
- [ ] Ruta de fuentes fija en `moderngekko-port` (`MODERNGEKKO_SOURCE_DIR`): no se usa en la
      release, pero si se quiere volver a moderngekko-port hace falta un parche para upstream.
- [ ] `keeps_copy`: recompilar desde `{data}/game` sin pedir otra vez el disco.
- [ ] Empaquetar tarball y AppImage (`DEVELOPERS.md` de RecompLauncher) y probar en el launcher.

## Fase 3: Steam Deck

- [x] `GCPadNew.ini` por defecto: `gatcha-force` lo genera en `{data}/user/Config` con el
      generador de ModernGekko para el mando SDL conectado (0.0.3, #5 parte 1).
- [x] Salir con el mando: View/Back + LB mantenidos 1 s (parche
      `patches/ModernGekko/0001-exit-hotkey.patch`).
- [x] Pantalla completa con `RECOMPLAUNCHER_MODE=bigpicture`, ventana con `desktop`.
- [x] `gatcha-force --input-test`.
- [ ] Probar en la Deck: `--input-test`, jugar en Konsole y desde RecompLauncher
      (`docs/PRUEBA-STEAMDECK.md`). Incluye la ventana LOAD que no aceptaba con A en la 0.0.2.
- [ ] Un mando distinto conectado con el juego abierto no se asigna hasta reiniciar.
- [ ] Varios mandos: de momento solo el puerto 1.
- [ ] Build Linux x86_64 que arranque en el modo escritorio de la Deck.
- [ ] Lanzarlo desde el modo juego como juego no-Steam.
- [ ] Decidir cómo empaquetar las dependencias (formato por decidir).

## Rendimiento (rama perf/runtime-nativo, #6)

- [x] Fase A: `make deck-sync`, `deck-run` y `deck-bench`; `tools/bench` (`bench.py`,
      `compare.py`); medición base de la 0.0.3 en la Deck. Cuello de botella: CPU, un solo
      hilo al 96-98 %, con el 27-30 % en el bucle ocioso del Dolphin OS (`0x80206350`).
- [x] Fase B sobre ModernGekko (`docs/ANALISIS.md`): salto del bucle ocioso
      (`StaticRecompIdlePC`, en la release), doble núcleo, resolución interna y opciones de
      compilación del módulo, medidos contra la base. No se optimiza más ModernGekko.
- [x] Medir el combate: `combate1.sav` con guion de mando y la demo de batalla (`demo1.sav`).
- [x] Fase C, diseño: `docs/RUNTIME-NATIVO.md`, aprobado el 15-12-2026 (decisiones en su
      sección 15).
- [ ] **Hito 0, traducción** (antes del runtime): mejorar el código que genera DolRecomp y
      las cabeceras `GXRuntime` del módulo, medido con ModernGekko en la demo de batalla.
- [ ] Hitos del runtime nativo (`docs/RUNTIME-NATIVO.md`, sección 12):
  - [ ] M0: mapa del SDK completo (`tools/sdkmap`), parche de puntos de entrada en DolRecomp y
        esqueleto CMake en `runtime/` (Windows y Linux).
  - [ ] M1: arranca y lee el disco.
  - [ ] M2: imagen (puente GX → aurora).
  - [ ] M3: intro con imagen y sonido.
  - [ ] M4: combate jugable.
  - [ ] M5: Deck y release.

### Estado exacto para retomar (15-12-2026)

**Rama.** `perf/runtime-nativo`, publicada en `origin`. Contiene la fase A, la fase B y el
diseño aprobado. ModernGekko sigue siendo la release (0.0.3 + salto del bucle ocioso en
`packaging/GameSettings/GG4E08.ini`).

**En la Deck** (`deck@10.210.10.107`, en `local.mk`):
- `~/gatcha-force-dev/` con las variantes `data-base`, `data-o3`, `data-o3-znver2-lto` y
  `data-o2g` (`-gline-tables-only`).
- Estados `states/combate1.sav` y `states/demo1.sav`. Son memoria del juego: nunca en git ni
  en una release.
- Nada ejecutándose.

**Medida de referencia para el hito 0** (base, `-O2`, doble núcleo, salto del bucle ocioso,
Vulkan 3x):
- demo de batalla desde `demo1.sav`, 1800 fotogramas: velocidad 0,679 y 0,678;
- combate desde `combate1.sav` con `tools/bench/scenarios/combate.txt`: 0,999 y 0,978.

**Comandos:**
- `make deck-sync VARIANT=<v>` + `make deck-bench VARIANT=<v> ARGS=...`.
- Para variantes de compilación: `GATCHA_EXTRA_CFLAGS=... dist/gatcha-force/gatcha-force
  --prepare --game=<iso> --data build/deck/data-<v>`, y después
  `DATA=build/deck/data-<v> VARIANT=<v> sh tools/deck/deck.sh sync` (con `DECK` exportado si
  no se pasa por `make`).

**Perfil por líneas del módulo** (`docs/ANALISIS.md`, fase B, sección 6). Del tiempo del
módulo en la demo:
- acceso a memoria 20,9 %; la línea más caliente es `cpu.h:188` de `GXRuntime`, la
  comprobación de rango, después de la de la memoria del Wii;
- inversión de bytes 10,6 %;
- coma flotante fuera de línea 8,6 %;
- despacho entre chunks 6,2 %;
- `switch` de entrada al chunk 10,5 %.

Método: `perf script` en la Deck → `addr2line` en el PC → comentario `// 80xxxxxx:` del C
regenerado.

**Siguiente paso: hito 0, solo documentación.**
1. Añadir a `docs/RUNTIME-NATIVO.md` una sección "Hito 0: mejoras en la traducción" con las
   opciones y la ganancia estimada de cada una, a partir del perfil:
   - acceso a memoria sin comprobación de rango (RAM de la GameCube mapeada en una dirección
     fija, sin la comprobación de la memoria del Wii, sin reservas ni diario cuando no se
     usan);
   - inversión de bytes;
   - despacho (`switch` de entrada al chunk, llamadas entre chunks);
   - coma flotante en línea;
   - PGO.

   Para cada opción: dónde se cambia (DolRecomp `src/backend`, `GXRuntime/include/core/cpu.h`
   y `types.h`), si va como parche en `patches/`, y cómo se mide (`deck-bench` en la demo
   contra la referencia de arriba).
2. **PARAR** y enseñárselo al usuario antes de implementar nada.
3. Preguntar antes de cada commit.

Prototipos de la sesión anterior, copiados a `build/prototipos/` (ignorado por git, solo en
el PC de desarrollo):
- `sdkmap/`: `funcs.py`, `align.py`, `refs.py` y el resultado `align.json`;
- `perfmap/`: `attr.py`, `cat.py` y las muestras ya resueltas.

Llevan rutas del scratchpad escritas en el código. Su método está descrito
en `docs/RUNTIME-NATIVO.md` (sección 2.1) y `docs/ANALISIS.md` (fase B, sección 6). El mapa se
rehará como `tools/sdkmap` en M0.

## Fase 4: Windows

- [ ] Build con MSVC (Visual Studio 2022), que es la vía que documenta la plantilla.

## Fase 5: mejoras

Todas se construyen solo a partir de la ISO del jugador (regla de `CLAUDE.md`).

- [ ] Resolución interna alta: la escala el renderizador de Dolphin, sin FSR ni reescalado.
- [ ] Panorámico real: 16:10 en la pantalla de la Deck, 16:9 en TV y monitor
      ([#1](https://github.com/Crosus97/gatcha-force/issues/1)).
      Ajustar el aspecto de la cámara (HSD CObj) y recolocar el HUD en vez de estirarlo.
      Comprobar antes si el juego trae alguna opción de 16:9 propia.
- [ ] Interfaz nítida en alta resolución: HUD, menús y texto
      ([#3](https://github.com/Crosus97/gatcha-force/issues/3)). Primero documentar cómo se
      dibujan; nada de assets del juego en el repo ni en la release.
- [ ] Menú de ajustes propio, en RecompLauncher (`config` y `settings` de
      `recomplauncher.json`) y dentro del juego
      ([#2](https://github.com/Crosus97/gatcha-force/issues/2)).
- [ ] Guardado moderno: sin pantallas de tarjeta de memoria, solo un icono propio mientras guarda
      ([#4](https://github.com/Crosus97/gatcha-force/issues/4)). Primer paso: documentar
      el flujo actual y las llamadas `CARD*` del SDK.
- [ ] Framerate. Requiere entender primero el código de cámara y render.
- [ ] Mandos ([#5](https://github.com/Crosus97/gatcha-force/issues/5)), parte 2: iconos
      según el mando. Investigado (`docs/ANALISIS.md`, "Iconos de botones"): atlas de
      128×128 C8 en las entradas 2498 y 2499 de `afs_data.afs`, con el pulsado como cambio de
      sprite. Falta: el HUD de combate, ver en pantalla una sustitución de textura y decidir
      cómo se generan los iconos nuevos en `prepare`.
- [ ] Reasignar botones desde los ajustes (#5 parte 1 y #2).
- [x] Tabla de controles del juego en `docs/ANALISIS.md`, con lo verificado.
- [ ] Completar la tabla jugando: Y, Z, L, R, stick C y el combate.

## Pendiente de decidir

- [x] Licencia del repositorio: GPL-3.0-or-later (`LICENSE`).
