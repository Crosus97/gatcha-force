# Roadmap

Estado: [x] hecho, [ ] pendiente.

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
      DolRecomp acepta un fichero MAP para nombrar funciones en la salida.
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
- [ ] Fase B: `StaticRecompIdlePC` para Gotcha Force, doble núcleo de Dolphin, opciones de
      compilación del módulo, `DOLRECOMP_C_MAX_CALL_DEPTH` y `LOOP_CYCLE_BUDGET`, resolución
      interna. Cada cambio medido contra la base.
- [ ] Medir el combate (necesita entrada automatizada o un estado guardado).
- [ ] Fase C: diseño de un runtime nativo (`docs/RUNTIME-NATIVO.md`).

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
