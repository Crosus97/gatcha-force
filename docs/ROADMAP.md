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
- [x] **Hito 0, traducción** (antes del runtime): mejorar el código que genera DolRecomp y
      las cabeceras `GXRuntime` del módulo, medido con ModernGekko en la demo de batalla.
      Acceso a memoria solo de GameCube y llamadas directas entre chunks: demo sin límite de
      0,80 a 1,22, con límite a 60 FPS, sin cambios de comportamiento
      (`docs/RUNTIME-NATIVO.md`, sección 16; `docs/ANALISIS.md`, "hito 0").
- [ ] Hito 0, lo que queda: coma flotante en línea y `switch` de entrada al chunk (opciones
      6 y 5 de la sección 16), con prueba de equivalencia bit a bit; proponer los dos parches
      a upstream.
- [x] Release 0.0.4 con el hito 0 y el doble núcleo por defecto (`CPUThread = True`). Probada
      jugando en la Deck: combates sin tirones, guardado y menú correctos. La build de
      depuración (`GATCHA_SMC_WATCH=1`) solo ve las 31 escrituras del arranque del OS en
      0x801FF4BC, que dejan la instrucción original (`docs/ANALISIS.md`, "Prueba jugada de la
      candidata a 0.0.4").
- [ ] Hitos del runtime nativo (`docs/RUNTIME-NATIVO.md`, sección 12):
  - [ ] M0: mapa del SDK completo (`tools/sdkmap`), parche de puntos de entrada en DolRecomp y
        esqueleto CMake en `runtime/` (Windows y Linux).
  - [ ] M1: arranca y lee el disco.
  - [ ] M2: imagen (puente GX → aurora).
  - [ ] M3: intro con imagen y sonido.
  - [ ] M4: combate jugable.
  - [ ] M5: Deck y release.

### Estado exacto para retomar (15-12-2026, después del hito 0)

**Rama.** `perf/runtime-nativo` está integrada en `main`: la fase A, la fase B, el diseño
aprobado del runtime nativo y el hito 0. La release publicada es la **0.0.4**, que lleva el
hito 0 y el doble núcleo por defecto. Se probó jugando en la Deck, con la build normal y con la
build de depuración del vigilante `smc_watch` (`docs/ANALISIS.md`, "Prueba jugada de la
candidata a 0.0.4"). El #6 está cerrado con la 0.0.4: el audio va limpio en combates y menús.

**Hecho en el hito 0:**
- Scripts rescatados de los prototipos: `tools/sdkmap/` (`funcs.py`, `align.py`, `refs.py`;
  `GALE01_symbols.txt` se pasa como argumento) y `tools/bench/` (`perf_lines.py`,
  `perf_cat.py`, `perf_attr.py`). Dan la misma salida, byte a byte, que los prototipos.
  `build/prototipos/` ya no hace falta.
- Parches sin tocar `lib/` (`patches/README.md`):
  - `patches/DolRecomp/0001-c-direct-calls.patch`, que se aplica en `make dolrecomp-patched`;
  - `patches/DolRecomp/GXRuntime/0001-gamecube-memory-fast-path.patch`, que se aplica en
    `make dist`.
- `gatcha-force --prepare` los activa por defecto. `GATCHA_DIRECT_CALLS=0` y
  `GATCHA_MEM_JOURNAL=1` los desactivan.

**Medidas** (Deck, doble núcleo, Vulkan 3x, misma sesión):

| | Base | Hito 0 |
|---|---|---|
| Demo sin límite | 0,798 y 0,802 | 1,219 y 1,227 |
| Demo con límite | 0,798 y 0,801 | 0,998 y 0,997 |
| Combate con límite | 1,000 y 0,999 (p5 0,95-0,96) | 1,000 y 1,000 (p5 0,998) |
| Demo, un núcleo | 0,683 | 0,983 |

La referencia de la fase B (demo 0,679 y 0,678) no se reproduce: aquella sesión tenía otra carga
en la Deck (`docs/ANALISIS.md`, "hito 0"). **Nueva referencia para lo siguiente:** demo sin
límite 1,219 y 1,227 (`h0`).

**En la Deck** (`deck@10.210.10.107`, en `local.mk`):
- `~/gatcha-force-dev/` con `data-prueba` (candidata a 0.0.4) y `data-smc` (depuración con
  `smc_watch`); las variantes `data-base`, `data-mem` y `data-h0`, y las antiguas
  `data-o2g`, `data-o3`, `data-o3-znver2-lto` y `data-znver2`.
- Estados `states/combate1.sav` y `states/demo1.sav`. Son memoria del juego: nunca en git ni
  en una release.
- Nada ejecutándose. No se pudo suspender por SSH: `systemctl suspend` pide autenticación
  interactiva (polkit). Para suspenderla en remoto haría falta una regla de polkit para el
  usuario `deck`.

**Comandos:**
- Variante del módulo: `GATCHA_DIRECT_CALLS=0 dist/gatcha-force/gatcha-force --prepare
  --game=<iso> --data build/deck/data-<v>` (o `GATCHA_EXTRA_CFLAGS=...`), y después
  `DATA=build/deck/data-<v> VARIANT=<v> sh tools/deck/deck.sh sync` con `DECK` exportado.
- Medida: `VARIANT=<v> sh tools/deck/deck.sh bench --graphics Vulkan --load-state
  /home/deck/gatcha-force-dev/states/demo1.sav --frames 1800 --dual-core on --speed-limit 0`.
- Comportamiento: lo mismo con `--resolution 640x528 --trace 0.5 --dump-audio`, y
  `python3 tools/bench/behavior.py <A> <B>` sobre `build/deck/bench-results/...`.
- Perfil por líneas: variante con `GATCHA_EXTRA_CFLAGS=-gline-tables-only`, `--perf 20` en el
  bench. Después, en la Deck, se sacan las IP del hilo del juego (`ips-module.txt`, como en
  la fase B). Luego `tools/bench/perf_lines.py`, `perf_cat.py` y `perf_attr.py` en el PC.

**Siguiente paso recomendado:**
1. Perfil por líneas de `h0`, para ver qué pesa ahora. Es probable que suban el `switch` de
   entrada, la coma flotante y la parte de Dolphin, porque el módulo ha adelgazado.
2. Opción 6 (coma flotante en línea) con prueba de equivalencia contra el intérprete exacto.
3. M0 del runtime nativo (la 0.0.4 ya está publicada).

## Fase 4: Windows

- [ ] Versión para Windows ([#19](https://github.com/Crosus97/gatcha-force/issues/19)). Con el runtime nativo el motor es el mismo
      (aurora con D3D12/Vulkan); falta el módulo como DLL, el toolchain empaquetado para
      Windows y sustituir lo que depende de Linux.

## Runtime nativo

- [ ] Sustituir ModernGekko por un motor propio (aurora + Melee Unlocked)
      ([#9](https://github.com/Crosus97/gatcha-force/issues/9)). Diseño aprobado en `docs/RUNTIME-NATIVO.md`, seis hitos.
      Las mejoras que dependen de él llevan la etiqueta `runtime-nativo` en GitHub.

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
- [ ] Más de 60 FPS en pantalla interpolando las animaciones de HSD
      ([#11](https://github.com/Crosus97/gatcha-force/issues/11)), como Melee Unlocked.
- [ ] Apuntado con giroscopio ([#10](https://github.com/Crosus97/gatcha-force/issues/10)).
- [ ] Caché de shaders precompilada en la preparación ([#12](https://github.com/Crosus97/gatcha-force/issues/12)).
- [ ] Opciones gráficas: resolución interna, MSAA, anisotrópico y filtros
      ([#13](https://github.com/Crosus97/gatcha-force/issues/13)). FSR/DLSS no hacen falta: la carga de GPU es muy baja.
- [ ] Texturas en HD generadas desde la ISO del jugador (ampliación de [#3](https://github.com/Crosus97/gatcha-force/issues/3)):
      primero la interfaz, después probar las 3D.
- [ ] Saltar logos y vídeos de inicio, cargas más rápidas ([#14](https://github.com/Crosus97/gatcha-force/issues/14)).
- [ ] Importar partidas de Dolphin `.gci`/`.raw` ([#15](https://github.com/Crosus97/gatcha-force/issues/15)).
- [ ] Aceptar RVZ y GCZ además de ISO ([#16](https://github.com/Crosus97/gatcha-force/issues/16)).
- [ ] Volumen de música y efectos por separado ([#17](https://github.com/Crosus97/gatcha-force/issues/17)).
- [ ] Logros con Recomp Achievements ([#18](https://github.com/Crosus97/gatcha-force/issues/18)).
- [ ] Iconos según el mando ([#8](https://github.com/Crosus97/gatcha-force/issues/8), antes parte 2 del #5). Investigado (`docs/ANALISIS.md`, "Iconos de botones"): atlas de
      128×128 C8 en las entradas 2498 y 2499 de `afs_data.afs`, con el pulsado como cambio de
      sprite. Falta: el HUD de combate, ver en pantalla una sustitución de textura y decidir
      cómo se generan los iconos nuevos en `prepare`.
- [ ] Reasignar botones desde los ajustes (#5 parte 1 y #2).
- [x] Tabla de controles del juego en `docs/ANALISIS.md`, con lo verificado.
- [ ] Completar la tabla jugando: Y, Z, L, R, stick C y el combate.

## Pendiente de decidir

- [ ] Multijugador en línea con rollback ([#20](https://github.com/Crosus97/gatcha-force/issues/20)): primero estudiar los modos
      multijugador del juego y si la lógica es determinista.
- [ ] Traducción al español ([#21](https://github.com/Crosus97/gatcha-force/issues/21)): decidir si cumple la regla de la ISO.

- [x] Licencia del repositorio: GPL-3.0-or-later (`LICENSE`).
