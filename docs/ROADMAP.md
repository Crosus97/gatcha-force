# Roadmap

Estado: [x] hecho, [ ] pendiente. Lo anterior a la 0.1.2, con los pasos del runtime y las versiones sobre ModernGekko, está en
`docs/HISTORIAL.md`.

Gatcha Force es un port nativo:
- código del juego traducido con DolRecomp;
- funciones del SDK reimplementadas en nativo (`docs/RUNTIME-NATIVO.md`);
- gráficos con aurora, que traduce las órdenes GX a Vulkan o D3D12, y mezclador de audio propio;
- sin emulación de hardware ni CoreTiming.

ModernGekko, el andamio de las 0.0.x, ya no va en las releases. Solo se usa para comparar resultados.

## Runtime nativo ([#9](https://github.com/Crosus97/gatcha-force/issues/9))

- [x] M0: el juego llega al título sin ModernGekko (25-12-2026).
- [x] M1: sonido. El mezclador da las mismas muestras que ModernGekko, y suena bien en Windows y en la Deck.
  - [x] Canales auxiliares, Dolby y retardo entre oídos: avisan en el registro y el juego sigue sonando sin ese efecto (17.38).
        Publicado en la 0.1.3.
- [ ] M2: mandos y tarjeta de memoria.
  - [x] Mando en la Deck, teclado y tarjeta en la ranura A, con un `.gci` por partida.
  - [x] Importar partidas de Dolphin ([#15](https://github.com/Crosus97/gatcha-force/issues/15)). Sin probar: devolverlas a Dolphin.
  - [ ] Vibración: hecha (17.39) y probada por el usuario en la Deck. Mando físico en el PC y más de un mando, sin probar.
- [ ] M3: el juego entero. Se juegan combates a 60 FPS en la Deck; sin probar una historia completa.
- [x] M4: release para Linux y la Deck, desde la 0.1.0 (27-12-2026).
- [x] Versión para Windows, publicada en la 0.4.0 ([#19](https://github.com/Crosus97/gatcha-force/issues/19)). El runtime compila y funciona; falta la
      release, con el módulo como DLL y el toolchain para Windows.
      Plan para la 0.4.0, aprobado y en la rama `feat/windows`: `docs/WINDOWS.md`. Hechas las tareas 1 a 8 y parte de la 9 (pruebas); la 10 es publicar. Compila todo con
      llvm-mingw, sin código de Microsoft; las rutas admiten cualquier alfabeto; módulo como DLL, toolchain recortado y
      `gatcha-force.exe`, con el aviso de Smart App Control.

## Estado para retomar (31-12-2026)

Se trabaja en la rama **`runtime/m0`** y se integra en `main`. Para montar otra máquina: `docs/ENTORNO.md`. El detalle de lo último está en
`docs/RUNTIME-NATIVO.md`, 17.25 a 17.38. Hecho: M0, M1 (sonido confirmado de oído en Windows y en la Deck) y buena
parte de M2. Se han jugado combates en el PC y en la Deck.

**0.1.2 (alfa), publicada el 28-12-2026** (tag `v0.1.2`, commit `af7373d`; notas en
`packaging/notas/0.1.2.md`): menú de ajustes dentro del juego y en RecompLauncher (#2) y textos nítidos (#3). El usuario ha
jugado y guardado en la Deck con la versión de prueba.

**Última release publicada: 0.4.0 (beta), publicada el 2-1-2027** (tag `v0.4.0`, commit `046273a`, integrado en `main`; notas en `packaging/notas/0.4.0.md`): versión para Windows.
Descargados de la página, los dos ficheros coinciden. VirusTotal: ningún motor detecta nada.
- `GatchaForce-0.4.0-Windows-x64.zip`: `8d0336dc95e5f405f54a418c46a0e7304f84ff9df3ab151c551e8c37500eacc5` (0 de 65)
- `GatchaForce-0.4.0-Linux-x64.tar.xz`: `8842de46984273075b3874fa6dd3d3c8391c5bc03da5317daf626481b1f124ac` (0 de 60)

Antes, la 0.3.0 (beta), publicada el 31-12-2026 (tag `v0.3.0`, commit `0e94a82`; notas en `packaging/notas/0.3.0.md`):
el menú de la tele, la tarjeta sin ventanas, el volumen de 0 a 100 y las opciones de imagen. Escaneo de RecompLauncher: 0 de 74 motores. El fichero descargado
tiene el SHA-256 `d1614b4bfb31ba0ec51c29a30cb0063414c107c4d853509144ba00554b3da008`.

Antes, el mismo día, la 0.2.0 (beta) (tag `v0.2.0`, commit `0dff505`; notas en `packaging/notas/0.2.0.md`): vibración, salir
desde el menú, el vídeo del opening sin líneas, RVZ y GCZ, mensajes de `--prepare` en inglés o español (`docs/RUNTIME-NATIVO.md`, 17.39). El fichero
publicado, descargado de la página, tiene el SHA-256 apuntado: `7d73f496b90fad98d3b6a97b4ef32f80393aaf3d4873830840422f359e5eed3f`. #16, #22 y #5, cerradas;
reasignar botones sigue en el #23.

Antes, la 0.1.3 (alfa), del 28-12-2026 (tag `v0.1.3`; notas en `packaging/notas/0.1.3.md`): texturas HD (menú, casilla y ajustes de RecompLauncher) y efectos de
sonido que ya no cierran el juego. `disc.cpp` no se toca sin querer: va en `gatcha-dol`, y si su ejecutable cambia, actualizar recompila el
juego. Para comprobarlo, el `--prepare` de la versión anterior sobre los datos de la nueva tiene que decir `Already built` (desde la 0.3.0, «the game was
already set up»).

Antes, el mismo día, la 0.1.1 (`a6c35ae`): traductor más rápido (17.33; `tools/verifica` hay que pasarlo con cada cambio del
traductor), shaders en paralelo (17.31) y `prepare` en 7 min 29 s en la Deck. La 0.1.0, del 27-12, fue la primera con el
runtime nativo (17.30).

**Probado por el usuario en la Deck (31-12-2026):** la vibración en combate, al recibir daño, que es cuando la pide el juego; guardar desde STORY con un solo icono y sin
oscurecer el mapa; y el menú de la tele, que conserva los ajustes. En el menú vio que «Screen» volvía siempre a «Window»: corregido en la fase 4.

**La 0.2.0 en RecompLauncher (31-12-2026):** el usuario actualizó y creyó que seguía en la 0.1.3. No hubo fallo: los 255 ficheros eran los del paquete, y no hacía
falta recompilar. Esperaba el menú de la tele, que no iba en ella.

**Pruebas pendientes del usuario:**
- [x] en la Deck, las cuatro funciones del SDK sin reescribir (`docs/RUNTIME-NATIVO.md`, 17.40): combate, sonido, y que el mono se conserva al reiniciar.
      Preparada en `~/gatcha-force-dev/sdk040` (`prueba.sh`), con una copia de partida. El 31-12-2026 arrancó y llegó al combate de la demo sin errores en el registro.
      El 1-1-2027 el usuario la prueba y confirma que va bien y que el mono se conserva al reiniciar;
- [x] el modo mono, comparado con ModernGekko: los dos canales salen iguales en los dos (`docs/RUNTIME-NATIVO.md`, 17.40). No era un fallo;
- [x] comparar la imagen de Windows con la de la Deck, con su GPU real: casi idéntica (`docs/WINDOWS.md`, apartado 14);
- [ ] vibración con un mando real en el PC: OPTION, Controls, Vibration player 1 en On, y un combate;
- [x] la fase 4 en la Deck, «GF prueba 6 - Menu en la tele»: el usuario confirma el 31-12-2026 que va bien.

**Falta que el usuario confirme:**
- [ ] que un ajuste cambiado en la ficha de RecompLauncher se aplica en el juego, y que la casilla «Make HD textures» funciona (0.1.3);
- [ ] que no hay bajadas en un combate tan cargado como el de la 0.1.0 (17-20 ms por fotograma). `registros/` lo dice.

Para el catálogo de RecompLauncher (decidido el 30-12-2026: con la 0.2.0, no antes):
- [x] capturas del juego en marcha (nunca en el repo);
- [x] icono propio, en `packaging/icono/` (SVG, PNG e ICO): en el README, en la ventana y, en Windows, en el ejecutable. Va en la versión siguiente a la 0.3.0;
- [x] escaneo del mismo fichero publicado: la 0.2.0 y la 0.3.0, limpias (0 de 74);
- [ ] envío de la ficha (`docs/FICHA-RECOMPLAUNCHER.md`), desde la cuenta del usuario.

Más adelante, de sus Recomp Standards: AppImage compilada en un sistema más antiguo y release montada en CI.

**Ramas archivadas (31-12-2026):** son de la etapa de ModernGekko y no están integradas. Se borraron del remoto y quedan en etiquetas:
- `archive/fix-videos-sofdec`: el estudio de los vídeos Sofdec y sus herramientas (`tools/sofdec/`, `tools/sdkmap/cri.py`).
- `archive/perf-paired-single`: el camino rápido de `psq_l`/`psq_st` y sus pruebas (`tools/fpcheck/`).

**En curso, para después de la 0.2.0: rediseño del menú de ajustes (#2), en la rama `feat/menu-tv`** (sale de `runtime/m0`; commits y push ahí, sin
preguntar). El menú irá dentro de la tele del cuarto. Todo está en `docs/MENU-AJUSTES.md`, «Rediseño: el menú dentro de la tele».
- [x] Viabilidad (capa sobre la pantalla, no textura) y maqueta, aprobadas por el usuario el 30-12-2026. Maqueta: `build/maqueta-menu/`, fuera de git.
- [x] Fase 1, las ventanas de la tarjeta (30-12-2026): solo el icono del juego, y ventana si algo va mal. La tarjeta vacía no avisa. Probada en Windows
      y, por el usuario con el mando, en la Deck (`~/gatcha-force-dev/menu-tv`, un lanzador por caso, también en Steam).
- [ ] Sin probar de la fase 1:
  - [ ] TRADE y la ranura B.
- [x] Fase 2, el menú en la tele (30-12-2026): sustituye al menú de OPTION y al de ajustes. Probada en Windows con mando virtual.
- [ ] Sin probar de la fase 2:
  - [ ] que no hay parones de medio segundo con la sesión de Windows abierta (salieron con ella bloqueada, también fuera del menú);
  - [ ] los sonidos del menú y los cambios de volumen, de oído;
  - [ ] con un mando de verdad en el PC. En la Deck, probado por el usuario (`~/gatcha-force-dev/menu-tv/6-menu-tele.sh`).
- [x] Fase 3, sonido de 0 a 100 (31-12-2026), y Sound y Controls también en combate. Medida en Windows. Falta oírla.
- [x] Fase 4, imagen (31-12-2026): sincronía vertical, contador de FPS y efectos nuevos (esperar o no). También, en gris y con «Coming soon», lo que está en
      «Mejoras» y todavía no existe. Probada en Windows y, por el usuario, en la Deck.
- [x] Versión y commit a la vista (31-12-2026): en Extras, abajo a la derecha de ese canal, en el registro al arrancar, en los informes de fallo y en `--version`.
- [x] **0.3.0 (beta), publicada** el 31-12-2026. Probada en la Deck sobre una copia de una instalación 0.2.0 (`~/gatcha-force-dev/prueba-030`): recompila en 458 s,
      conserva la partida y las texturas HD, y el usuario la da por buena. Fue una sesión corta, de un minuto; cargó, cambió la vibración y guardó, sin fallos.
- [ ] La #4 sigue abierta por un criterio: poder volver desde los ajustes a las ventanas originales de la tarjeta. No está hecho.
- [x] **0.4.0 (beta), publicada** el 2-1-2027: Windows y Linux. Actualizar desde la 0.3.0 recompila el juego: 548 s en la Deck, con la partida y los ajustes idénticos y el juego a unos
      60 FPS (probado con el commit `a896654`; el publicado solo cambia el menú, que oculta la reasignación de botones, y no se ha probado en la Deck).
- [ ] **Siguiente versión, «Bring your own controller».** No se empieza hasta que salga la 0.4.0 y lo diga el usuario:
  - [ ] reasignar botones ([#23](https://github.com/Crosus97/gatcha-force/issues/23)): hecho el 31-12-2026 y desactivado en la 0.4.0 con `kButtonMapping`. Probado en Windows con mando virtual y teclado;
        sin probar, un mando de verdad, la Deck, los gatillos como botón nuevo y el ratón;
  - [ ] cualquier mando: Xbox, PlayStation, Switch, la Deck y genéricos;
  - [ ] iconos de los botones según el mando conectado, que cambien solos al cambiar de mando, dentro del juego, en los textos y en el HUD ([#8](https://github.com/Crosus97/gatcha-force/issues/8)).
- [ ] Después: fase 6, extras.

Para compilar en Windows, el clon `C:\dev\gatcha-force` ya está en `feat/menu-tv`; los commits se le llevan desde el clon de WSL. En el
portátil se prueba a 1280x800. No se borra `dist/`.

**Hecho el 27-12-2026:**

| Qué | Estado |
|---|---|
| Fotograma por trozos | Dibuja lo mismo que entero (17.25). `--espera-activa auto` por defecto en Linux |
| Tarjeta de memoria | Ranura A, un `.gci` por partida (17.26). Guarda y carga en Windows; en Linux (WSL) guarda. Importa `.gci` y `.raw` (17.30), y carga una partida de ModernGekko. En la Deck guarda y carga (28-12-2026) |
| Reloj del juego | Desbordaba a los 455 s. Corregido |
| Sonido mono y fecha de las partidas | Corregidos. La SRAM se guarda en `sram.bin` |
| Coma flotante por parejas | SSE2 en línea y FPRF aplazado, igual bit a bit (17.29) |
| Opening en la Deck | Suena bien de principio a fin, 0 fotogramas perdidos. Va justo: p95 del trabajo, 16,8 ms |
| Demo en la Deck | 59,8 FPS, 11,6 ms de trabajo por fotograma |

**Mando, OSD e informe de fallos:**
- [x] Mando físico en la Deck, en modo juego.
- [x] Teclado en el puerto 1 (17.27), probado en Windows.
- [x] OSD con F1 y registro por segundo en `registros/` (17.28). Select + R1, probado en la Deck con la 0.1.2.
- [ ] Mando físico en el PC: sin probar.
- [x] Vibración: hecha el 30-12-2026 (17.39). Sentida por el usuario en la Deck, al recibir daño.
- [x] Informe de fallos en `fallos/` (17.30), probado en Windows (parada) y en Linux (caída).
- [ ] Build de pruebas: sin empezar.

**Lo siguiente, en este orden:**
1. **Textos (#3): escalador hecho y medido en la Deck, sin coste apreciable** (`docs/RUNTIME-NATIVO.md`, 17.34). «Fuente moderna»: investigada, sin implementar
   (`docs/ANALISIS.md`, «Fuente moderna»). Tipografía elegida: Lilita One; será una opción del menú (#2).
2. **Menú de ajustes (#2)** (`docs/MENU-AJUSTES.md`): fases 1 y 2 publicadas en la 0.1.2 (17.36 y 17.37). Sigue la fase 3,
   la fuente moderna.
3. 16:9 (planteamiento en el #1) y build de pruebas.

**Bloque pedido por el usuario el 28-12-2026: investigar y proponer, sin implementar.** Va antes que la fase 3 del menú. Todo se genera
desde la ISO del jugador: ni packs de texturas, ni modelos, ni traducciones de terceros. Resultados del 28-12-2026 en
`docs/ANALISIS.md` («Texturas: inventario y ampliación», «Miniaturas de los borgs» y «Textos del juego y traducción»):
- [x] Texturas: inventario (2421), escaladores comparados en el juego, licencias y regla automática. El usuario eligió Real-CUGAN. Propuesta:
      Real-CUGAN para lo dibujado y PBRify SPANV4 para cielos y grano, generadas una vez y guardadas, con exportar e importar.
- [x] Texturas: decidida la mezcla (Real-CUGAN y PBRify SPANV4), con «Solo PBRify» en el menú. Probado con la biblioteca ncnn, de una en una y
      comprobando cada salida: 1484 de 1484. Licencias y entrenamiento en `packaging/THIRD-PARTY.md`.
- [x] Texturas: medidas en la Deck (unos 2 min la mezcla, sin comprimir) y elegido el compresor (bc7enc).
- [x] Texturas: plan aprobado el 28-12-2026 (`docs/TEXTURAS-HD.md`, 6 fases), con parada tras la fase 3, antes de tocar el menú.
- [x] Texturas, fases 1 y 2: `gatcha-texturas` las saca del disco y las genera; probado en Windows y en Linux.
- [x] Texturas, fase 3: se cargan en el juego. En la Deck, 59,8 FPS con ellas y sin ellas, y 36 MB a x4.
- [x] Texturas, fase 4: menú, probado en Windows y en la Deck, y RecompLauncher, que solo se puede probar con una release.
- [x] Texturas, fase 6: publicada en la 0.1.3 (`packaging/notas/0.1.3.md`).
- [ ] Texturas, fase 5, exportar e importar: aplazada por el usuario (28-12-2026). La Deck las genera en unos 2 minutos.
- [x] Miniaturas: comparados cuatro borgs. La postura original no sale de ninguna animación probada. Decidido: escalador de IA en las 160. Rehacerlas desde el
      modelo 3D queda para más adelante.
- [x] Traducción: cuadros medidos y tres modelos probados. Decidido: Firefox Translations con glosario.
      Probado el proceso completo, con los nombres y el género sacados de la ISO y la letra que se estrecha sola.

El encargo:
1. **Texturas HD.** Extraerlas de la ISO, ampliarlas en la máquina del jugador con un escalador de licencia libre (comparar uno
   clásico y uno de IA que funcione en la Deck por Vulkan) y guardarlas como pack en formato Dolphin que cargue aurora.
   Decir cuántas hay, cuánto tardaría en la Deck y en el PC y cuánto ocuparía. Capturas antes/después de escenarios y robots,
   señalando las que salgan mal (transparencias, bordes, costuras).
2. **Miniaturas de los borgs.** Dibujar el modelo 3D del combate a alta resolución, con la postura, el ángulo y la luz de la
   miniatura original (por ejemplo, en `prepare`). Averiguar cómo se colocaron, cuántas hay y si alguna lleva fondo o efectos
   que no están en el modelo. Comparar 3 o 4 borgs: original, con escalador y desde el modelo. Las originales son casi todas
   C8, de 72x96 a 184x320, y el escalador de textos no las toca.
3. **Traducción al español (#21), solo investigación.** Dónde están los textos, su codificación, cuánto hay, si cabe texto más
   largo en los cuadros y qué rótulos son imágenes. Evaluar un traductor automático sin conexión y de licencia libre en la
   máquina del jugador, con un glosario nuestro y sin repartir ninguna traducción. Iría con la tipografía moderna, que
   tiene tildes y ñ.

**Pendiente, sin orden:** los picos fijos de la demo (lecturas 4161, 4374 y 5313), las paradas que quedan la primera vez que
sale cada shader (#12; en la sesión de la 0.1.1, la peor de 0,28 s).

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

**Restos de pruebas en la Deck:**
- `~/gatcha-force-012/` y su acceso de Steam: borrados el 28-12-2026. Su partida era idéntica a la de la instalación.
- el acceso de Steam «Gatcha Force 0.1.1 (prueba).sh» y `~/gatcha-force-perfil/`: borrados el 28-12-2026. Su partida era anterior a la de
  la instalación.

Las copias de seguridad de `~/gatcha-force-copias/` se quedan: `20261227-193142-antes-de-0.1.0`,
`20261228-035057-accesos-steam`, `20261228-151331-accesos-steam`, `20261228-181308-accesos-steam` y `20261228-205710-accesos-steam` (listas de accesos de Steam),
`20261228-152721-antes-de-partida-0.1.2` (la de las 04:58, y la de la prueba, de las 15:25) y `20261228-040009-antes-de-partida-0355` (la partida del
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
  - `gatcha-medida-textos.sh`, la otra entrada de Steam, con su guion original;
  - `gatcha-medida-texturas.sh` y `hd/`: medida de las texturas HD. Sus paquetes x2 y x4, en `~/gatcha-force-dev/texturas-hd/`;
  - `gatcha-titulo.sh`, que no está en Steam, `lanza.sh` y `muestra.sh`;
  - `scripts-antes/`, los scripts sustituidos hoy, y los datos sueltos de las medidas del 26-12 y de hoy.
- Lo de ModernGekko (`data-*` y `states/`), como cuenta `docs/HISTORIAL.md`.

## Mejoras

Todas se construyen solo a partir de la ISO del jugador (regla de `CLAUDE.md`).

- [ ] Panorámico real: 16:10 en la Deck, 16:9 en TV y monitor ([#1](https://github.com/Crosus97/gatcha-force/issues/1)).
      Ajustar la cámara (HSD CObj) y recolocar el HUD en vez de estirarlo.
- [ ] Menú de ajustes ([#2](https://github.com/Crosus97/gatcha-force/issues/2)): hecho; falta la fuente moderna.
- [ ] Interfaz nítida ([#3](https://github.com/Crosus97/gatcha-force/issues/3)): textos, menús y HUD hechos. Después, otras
      texturas generadas desde la ISO.
- [ ] Guardado moderno, sin pantallas de tarjeta ([#4](https://github.com/Crosus97/gatcha-force/issues/4)): hecho en `feat/menu-tv`, sin publicar.
- [ ] Reasignar botones ([#23](https://github.com/Crosus97/gatcha-force/issues/23)) e iconos según el mando
      ([#8](https://github.com/Crosus97/gatcha-force/issues/8)). Atlas localizado: `docs/ANALISIS.md`, «Iconos de botones».
- [ ] Apuntado con giroscopio ([#10](https://github.com/Crosus97/gatcha-force/issues/10)).
- [ ] Más de 60 FPS interpolando las animaciones de HSD ([#11](https://github.com/Crosus97/gatcha-force/issues/11)).
- [ ] Shaders sin tirones la primera vez ([#12](https://github.com/Crosus97/gatcha-force/issues/12)): reducidos, no eliminados.
- [ ] Opciones gráficas ([#13](https://github.com/Crosus97/gatcha-force/issues/13)): resolución interna hecha; faltan MSAA,
      anisotrópico y filtros.
- [ ] Saltar logos y vídeos, cargas más rápidas ([#14](https://github.com/Crosus97/gatcha-force/issues/14)).
- [x] Aceptar RVZ y GCZ ([#16](https://github.com/Crosus97/gatcha-force/issues/16)).
- [ ] Logros con Recomp Achievements ([#18](https://github.com/Crosus97/gatcha-force/issues/18)).
- [x] Líneas del entrelazado en el opening ([#22](https://github.com/Crosus97/gatcha-force/issues/22)).
- [ ] Completar jugando la tabla de controles de `docs/ANALISIS.md`: Y, Z, L, R, stick C y el combate.

## Pendiente de decidir

- [ ] Multijugador en línea con rollback ([#20](https://github.com/Crosus97/gatcha-force/issues/20)): primero estudiar los modos
      multijugador y si la lógica es determinista.
- [ ] Traducción al español ([#21](https://github.com/Crosus97/gatcha-force/issues/21)): por investigar (bloque de arriba).
