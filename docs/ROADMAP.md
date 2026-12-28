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
- [x] Paired single (rama `perf/paired-single`, commit `e3d91e1`, sin integrar en `main`):
      parche `patches/DolRecomp/GXRuntime/0002`, con `psq_l`/`psq_st` cuantizados en línea.
      Equivalencia bit a bit con `make fpcheck`. En la Deck, el opening pasa de 0,693 a 0,79 y
      la demo no cambia. La tanda se cortó antes del combate y de la comparación de
      imagen/audio.
- **Fin del trabajo sobre ModernGekko (21-12-2026).** Ni optimizaciones, ni opciones de
  Dolphin, ni arreglos encima de él: solo se usa como referencia para comparar
  resultados. Lo que quedaba del hito 0 (coma flotante en línea, `switch` de entrada)
  solo vuelve si se mide en el runtime nativo.
- [x] Release 0.0.4 con el hito 0 y el doble núcleo por defecto (`CPUThread = True`). Probada
      jugando en la Deck: combates sin tirones, guardado y menú correctos. La build de
      depuración (`GATCHA_SMC_WATCH=1`) solo ve las 31 escrituras del arranque del OS en
      0x801FF4BC, que dejan la instrucción original (`docs/ANALISIS.md`, "Prueba jugada de la
      candidata a 0.0.4").
- [ ] Hitos del runtime nativo, rehechos el 21-12-2026 (`docs/RUNTIME-NATIVO.md`, sección 17):
      sustitución de funciones del SDK, sin emular registros ni CoreTiming. Rama `runtime/m0`.
  - [x] **M0: título (cerrado el 25-12-2026).** El juego arranca sin ModernGekko y llega a la pantalla de título dibujada
        con aurora. Sin sonido ni mandos; vale lento o con fallos gráficos. Plan aprobado el
        21-12-2026 (17.4):
    - [x] Paso 0: mapa del SDK (`docs/SDK-GG4E08.md`, generado con `tools/sdkmap/confirma.py`):
          155 funciones, 114 confirmadas con dos pruebas, 29 con una, 4 sin localizar y 8 en
          conflicto. Solo entran en el runtime las confirmadas. `tools/win/build.ps1` para
          compilar en Windows sin la Developer PowerShell (también desde WSL).
    - [x] Firma de Dolphin aceptada como cuarta prueba; accesos a SPR fuera del SDK aprobados
          (17.2). Procedencia de `GALE01_symbols.txt` y `totaldb.dsy` en 17.5.
    - [x] Prueba dinámica en ModernGekko (`tools/trazasdk`, 17.9): los 8 conflictos resueltos;
          el mapa queda en C 128, 1 24, N 4, X 0.
    - [ ] Las 4 sin localizar, antes del paso en que hagan falta; las 29 de una prueba, antes
          de usarlas.
    - [x] Paso 1: esqueleto `runtime/` (CMake, aurora en `lib/aurora`, SDL3, Dawn, nod,
          `runtime/third_party/GXRuntime` con los parches 0001 y 0002, `THIRD-PARTY.md`, CI).
          Ventana vacía con aurora sobre D3D12 en Windows (MSVC y clang-cl); compila en Linux
          (WSL, gcc 13). Detalle en `docs/RUNTIME-NATIVO.md`, 17.5.1.
    - [x] Paso 2: parche de puntos de entrada de DolRecomp (`patches/DolRecomp/0002`), módulo
          generado desde la ISO al compilar (`-DGATCHA_ISO`), despachador, cargador sin IPL
          (lo que dejan el IPL y el apploader, analizado en 17.7) y disco con nod. Arranca en
          Windows y se para en `__OSInterruptInit` (escritura a PI `CC003004`).
    - [x] Paso 3: consola y arranque del OS (`runtime/src/sdk/`): interrupciones, protección de
          memoria, SRAM por defecto, cachés, audio del OS, EXI y SI sin dispositivos,
          `OSReport`/`OSPanic`; `OSGetResetCode` añadida al mapa (156 funciones, C 115). Tipo de
          consola configurable (`--console`). El OS imprime su cabecera y se para en `DVDInit`
          (escritura a DI `CC006000`), del paso 5. Detalle en `docs/RUNTIME-NATIVO.md`, 17.8.
    - [x] Tipo de consola: `retail` por defecto (25-12-2026).
    - [x] Paso 4: tiempo y alarmas nativos con el reloj del host, disparo en el punto seguro del
          bucle, espera sin CPU en el bucle de `SelectThread` (0,9 % de un núcleo frente a 100 %)
          y límite de 50 ms para paradas del host. El arranque sigue parándose en `DVDInit`.
          Detalle y medidas en `docs/RUNTIME-NATIVO.md`, 17.10.
    - [x] Paso 5: disco con nod. `DVDInit`, las lecturas, `DVDInquiryAsync`, la cancelación y el
          estado del lector son nativos; lo demás de DVD sigue traducido. Las lecturas terminan en
          el punto seguro con el callback como la interrupción de DI. `--prueba-disco` pasa entera.
          El arranque se para en `GXInit` (escritura a CP), del paso 7. Detalle en
          `docs/RUNTIME-NATIVO.md`, 17.11.
    - [x] Cambio de FPU nativo en `OSSaveContext`/`OSLoadContext`, con `__OSFPUContext`
          coherente; `--prueba-fpu` (dos hilos, 200 vueltas) sin fallos. Espera de alta
          resolución en Windows. Detalle en `docs/RUNTIME-NATIVO.md`, 17.12 y 17.10.
    - [x] Paso 7: puente GX. Captura de la FIFO, traducción de las órdenes con
          direcciones y paso a aurora con su API pública; fin de dibujo y tokens como sus
          manejadores; VI mínimo adelantado (`VIInit` nativa y retrazado a 59,94 Hz). El arranque
          cierra el primer fotograma. `OSGetFontEncode` confirmada con la prueba de codificación
          de fuente y nativa (ANSI). Retrazado en rejilla fija con medida de deriva. Audio mudo y
          ARAM adelantados del paso 8 (AI, tareas del DSP sin correos, ARAM en el host;
          **provisional**: el mezclador irá a nivel de AX y para entonces hay que confirmar
          `AXInit`, `__AXOutInit` y `AXRegisterCallback`). Fuente del sistema libre (Droid Sans)
          generada al compilar y `__OSReadROM` nativa y confirmada. **Primer fotograma con
          dibujos** (24-12-2026): el juego llega a «No Memory Card found in Slot A», igual que
          ModernGekko sin tarjetas, y espera al mando. Detalle en `docs/RUNTIME-NATIVO.md`,
          17.13 a 17.17.
    - [x] Mando mínimo adelantado de M2: `PADRead` confirmada y nativa sobre aurora, con guion de
          pulsaciones. **El juego llega a la pantalla de título y al menú principal** (25-12-2026).
          El hilo del juego espera si el principal se retrasa (antes abortaba aurora). Detalle en
          `docs/RUNTIME-NATIVO.md`, 17.18.
    - [ ] Pasos 6 y 8: el resto de VI (medida del ritmo de fotogramas) y AX.
  - Pendientes que deja el M0:
    - [ ] pausas por compilación de shaders la primera vez que sale un efecto (hasta 1,27 s medidos):
          [#12](https://github.com/Crosus97/gatcha-force/issues/12), caché de shaders;
    - [x] posibles fallos gráficos en la demo de combate (un polígono azul y unas letras gigantes):
          comparada con ModernGekko el 26-12-2026, son del juego;
    - [x] la música no sigue con el audio mudo: se piden los dos primeros bloques de cada flujo ADX y no las
          continuaciones. Resuelto con el mezclador (M1);
    - [ ] el mando solo se ha probado con guion (`--guion`), no con uno físico (M2).
  - [ ] M1: intro con sonido (AX nativo a nivel de API). Detalle en `docs/RUNTIME-NATIVO.md`, 17.19.
    - [x] `__AXOutNewFrame` confirmada (orden y traza) y sustituida por el mezclador nativo (26-12-2026).
    - [x] Prueba muestra a muestra contra ModernGekko (`tools/axprueba`): 9,7 millones de muestras,
          ninguna distinta.
    - [x] Modo de sonido del menú: solo STEREO y MONO, sin Dolby.
    - [x] Música ADX: mismas lecturas de disco que ModernGekko en título, menú, demo y vídeo de
          introducción, sin entrar en el bucle de 80279D20 (17.20).
    - [x] Salida con SDL3: colchón de 40 ms, ajuste de ±0,2 % y recuperación de ciclos (17.21).
    - [x] Prueba de oído en el PC, por el usuario: suena bien (26-12-2026).
    - [x] Fotogramas perdidos en la demo, medidos (17.21): era sobre todo carga de fondo en el PC. Sin
          ella, 7 de 2.250 y 4 de 1.566.
    - [x] Primera medida en la Deck (17.22): menú a 60, combate a 30.
    - [x] Combate a 60 en la Deck, en modo juego: 59,7 FPS con `--espera-activa auto` y el fotograma por
          trozos (17.24).
    - [x] Comparar las imágenes por trozos y con `--gx-entero`: idénticas píxel a píxel (17.25).
    - [x] `--espera-activa auto` por defecto en Linux.
    - [ ] Picos fijos de la demo (lecturas 4161, 4374 y 5313): son CPU del juego, no disco ni shaders.
    - [ ] Primera aparición de cada shader: paradas de hasta 1,7 s en la Deck (#12). Reducidas en Windows (17.31); falta medir en la Deck.
    - [ ] **Antes de la primera release del runtime nativo:** canales auxiliares, Dolby y retardo entre
          oídos hacen hoy que el runtime se pare (vale para desarrollo). Tiene que pasar a ser un aviso en
          el registro, y el juego sigue sonando sin ese efecto.
  - [ ] M2: mandos y tarjeta.
    - [x] Tarjeta de memoria en la ranura A, con un `.gci` por partida (17.26). Probada en Windows.
    - [x] El reloj del juego desbordaba a los 455 s; elegir MONO paraba el runtime; las partidas salían con
          fecha del año 2000. Los tres, corregidos (17.26).
    - [ ] Tarjeta en la Deck, intercambio con Dolphin e importar `.raw`.
    - [x] Teclado en el puerto 1 y mando físico en la Deck (17.27).
    - [ ] Vibración, y mando físico en el PC.
    - [x] Datos de rendimiento en pantalla (F1 o Select + R1) y registro en fichero (17.28).
    - [x] Coma flotante por parejas más barata: el hilo del vídeo baja del 59 al 36 % en el PC (17.29).
    - [x] Opening en la Deck: suena bien de principio a fin, sin fotogramas perdidos (17.29).
    - [ ] Líneas del entrelazado en el vídeo ([#22](https://github.com/Crosus97/gatcha-force/issues/22)).
  - [ ] M3: combate jugable.
  - [ ] M4: Deck y release.

### Estado para retomar (28-12-2026, runtime nativo)

**Rama `runtime/m0`**, sin merge a `main`. Para montar otra máquina: `docs/ENTORNO.md`. El detalle de lo último está en
`docs/RUNTIME-NATIVO.md`, 17.25 a 17.33. Hecho: M0, M1 (sonido confirmado de oído en Windows y en la Deck) y buena
parte de M2. Se han jugado combates en el PC y en la Deck.

**Última release: 0.1.1 (alfa), publicada el 28-12-2026** (tag `v0.1.1`, commit `a6c35ae`; notas en
`packaging/notas/0.1.1.md`). La 0.1.0, del 27-12, fue la primera con el runtime nativo (17.30). Novedades de la 0.1.1:
- **Traductor** (17.33): menos puntos de entrada, `pc` bajo demanda y matrices con SSE2. Demo en la Deck, de 11,96 a
  8,21 ms por fotograma. `tools/verifica` compara el módulo de la 0.1.0 con el nuevo, registro a registro y escritura a
  escritura: 0 diferencias en la demo, el combate del guion y el opening. Hay que pasarlo con cada cambio del traductor.
- **Shaders en paralelo** e icono «Preparando gráficos» (17.31, #12), y runtime más barato (17.32).
- **`prepare`** en la Deck: 7 min 29 s, frente a unos 12.
- **Sesión jugada en la Deck** con el paquete de la release: sin bajadas sostenidas ni cortes de sonido, y guarda.
  Entradas inesperadas en el módulo: 8, las mismas en todas las pruebas.

**Falta que el usuario confirme**, ya con la 0.1.1 instalada desde RecompLauncher:
- [ ] que carga la partida guardada en la Deck (28-12-2026, 03:55), que ya está en su instalación;
- [ ] que no hay bajadas en un combate tan cargado como el de la 0.1.0 (17-20 ms por fotograma). `registros/` lo dice.

**Hecho el 27-12-2026:**

| Qué | Estado |
|---|---|
| Fotograma por trozos | Dibuja lo mismo que entero (17.25). `--espera-activa auto` por defecto en Linux |
| Tarjeta de memoria | Ranura A, un `.gci` por partida (17.26). Guarda y carga en Windows; en Linux (WSL) guarda. Importa `.gci` y `.raw` (17.30), y carga una partida de ModernGekko. En la Deck guarda (28-12-2026); falta volver a cargar esa partida |
| Reloj del juego | Desbordaba a los 455 s. Corregido |
| Sonido mono y fecha de las partidas | Corregidos. La SRAM se guarda en `sram.bin` |
| Coma flotante por parejas | SSE2 en línea y FPRF aplazado, igual bit a bit (17.29) |
| Opening en la Deck | Suena bien de principio a fin, 0 fotogramas perdidos. Va justo: p95 del trabajo, 16,8 ms |
| Demo en la Deck | 59,8 FPS, 11,6 ms de trabajo por fotograma |

**Mando, OSD e informe de fallos:**
- [x] Mando físico en la Deck, en modo juego.
- [x] Teclado en el puerto 1 (17.27), probado en Windows.
- [x] OSD con F1 y registro por segundo en `registros/` (17.28). **Sin probar:** Select + R1 en el mando.
- [ ] Mando físico en el PC: sin probar.
- [ ] Vibración: sin empezar el código. `PADControlMotor` (80213B48) solo tiene la prueba de orden. Falta la traza en
      ModernGekko (`tools/trazasdk`), que ya está compilado en el portátil, con el módulo y el disco extraído. Después:
      sustituirla y llamar a `PADControlMotor` de aurora desde el hilo principal. `PADRead` nativa devuelve 0 (sin motor).
- [x] Informe de fallos en `fallos/` (17.30), probado en Windows (parada) y en Linux (caída).
- [ ] Build de pruebas: sin empezar.

**Lo siguiente, en este orden:**
1. **Textos (#3): investigar sin implementar.** Todo a partir de la ISO del jugador, sin fuentes ni texturas de terceros
   que sustituyan a las del juego. Hay que responder:
   1. cómo dibuja el juego sus textos: qué texturas de letras (formato, tamaño, ficheros de la ISO) y cuántas fuentes;
   2. a qué resolución dibujamos y si aurora permite subir la interna;
   3. opciones con capturas de prueba: mejor filtrado, escalador (xBRZ u otro con licencia libre) en la máquina del
      jugador, o vectores calcados de las originales. Recomendación, cuánto lleva y si afecta a la Deck.

   Solo está empezada. Pistas, sin comprobar todavía en el runtime nativo:
   - `docs/ANALISIS.md`, «Dónde están»: una textura de letras sueltas C4 de 240x168 y textos ya dibujados en texturas
     C4 y C8, vistos con ModernGekko en LOAD BOX DATA;
   - aurora trae sustitución de texturas (`lib/aurora/include/aurora/texture.hpp`), con la clave por contenido;
   - `VISetFrameBufferScale`: su valor por defecto en aurora es 0, que según su cabecera es el tamaño de la ventana.

   Siguiente paso: volcar las texturas de cada pantalla en `GxBridge::send_textures` (cambio temporal, fuera del repo)
   y buscar sus bytes en `afs_data.afs`.
2. **Menú de ajustes (#2).**
3. 16:9 (planteamiento en el #1), vibración (17.30) y build de pruebas.

**Pendiente, sin orden:** los picos fijos de la demo (lecturas 4161, 4374 y 5313), las paradas que quedan la primera vez que
sale cada shader (#12; en la sesión de la 0.1.1, la peor de 0,28 s) y las líneas del entrelazado en el opening (#22).

**Normas de trabajo acordadas:**
- Lo que rompe el dibujo en general se arregla al momento; los fallos visuales sueltos, a una issue.
- Capturas solo de la ventana del programa, nunca de la pantalla entera.
- ModernGekko, de una en una: varias a la vez agotan la memoria de WSL.
- Los ajustes de la Deck no se cambian: la solución no puede depender de ellos.
- En la Deck no se hace nada sin preguntar. Los juegos los lanza el usuario.
- Nada pesado en segundo plano mientras el usuario prueba en el portátil, ni medidas con el PC ocupado: una
  compilación llegó a dejar a tirones el vídeo, el combate y la demo.

**En el portátil:** el git de Windows no tiene acceso a GitHub; se sube desde WSL. Los `ninja` internos usan todos los
hilos. `lib/ModernGekko` sale modificado: es su parche.

**Restos de las pruebas de la 0.1.1 en la Deck.** Borrarlos solo cuando el usuario confirme que la partida carga:
- el acceso de Steam «Gatcha Force 0.1.1 (prueba).sh»;
- `~/gatcha-force-perfil/` (1,2 GB): módulos, resultados y copias de la partida.

Las copias de seguridad de `~/gatcha-force-copias/` se quedan: `20261227-193142-antes-de-0.1.0`,
`20261228-035057-accesos-steam` (listas de accesos de Steam) y `20261228-040009-antes-de-partida-0355` (la partida del
27-12 a las 20:59).

Para saber si el juego está abierto en la Deck, mirar `/proc/*/exe`: `pgrep -x gatcha-runtime` no lo encuentra, porque
el hilo principal se llama «Main thread».

**En la Deck** (`~/gatcha-force-dev/`; medidas en `tools/deck/medida/`):
- `runtime/`, el runtime nativo:
  - `gatcha-runtime`, el del commit `3271644`, con `font_ansi.bin` y la copia de la ISO;
  - ejecutables anteriores: `gatcha-runtime-1226`, `-1227` y `-1227b`, y `gatcha-runtime-clang`. Los de antes del
    `-1227b` tienen el fallo del reloj;
  - `gatcha-medida.sh`, que es la entrada que hay en Steam: opening (150 s) y demo (110 s), sin tarjeta y con
    cronómetro. No sirve para jugar. Datos en `v.*` y `d.*`; los de la pasada anterior, en `antes/`;
  - `gatcha-titulo.sh`, que no está en Steam, `lanza.sh` y `muestra.sh`;
  - `scripts-antes/`, los scripts sustituidos hoy, y los datos sueltos de las medidas del 26-12 y de hoy.
- Lo de ModernGekko (`data-*` y `states/`), como en la sección siguiente.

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

**En la Deck** (la dirección va en `local.mk`):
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

**Actualización del 21-12-2026:** los puntos 1 y 2 de arriba quedan descartados (no se trabaja
más sobre ModernGekko). El M0 se cerró el 25-12-2026; el siguiente paso es el M1 de la sección 17 de
`docs/RUNTIME-NATIVO.md`, en la rama `runtime/m0`.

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
