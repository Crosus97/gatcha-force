# Menú de ajustes (#2): plan

Fecha: 28/12/2026. **Plan aprobado por el usuario. Fases 1 y 2 hechas** (`docs/RUNTIME-NATIVO.md`, 17.36 y 17.37); el menú, probado en la Deck. Issue: https://github.com/Crosus97/gatcha-force/issues/2.
El issue se escribió para ModernGekko; este plan es para el runtime nativo.

## Qué se podrá ajustar

| Ajuste | Valores (por defecto, en negrita) | Cuándo se aplica | Qué falta |
|---|---|---|---|
| Letra de los textos | **Original nítida** (escalador), Moderna (Lilita One), Original sin mejorar | Al momento | La moderna (fase 3) |
| Ampliación de textos (avanzado) | **Automática**, x2, x3, x4 | Al momento | Nada: es `--escalado-textos` |
| Resolución interna | **La de la ventana**, x1 a x4 de 640x480 | Al momento | Conectar `VISetFrameBufferScale` (probado, `docs/ANALISIS.md`) |
| Pantalla completa | **Sí** en la Deck; en Windows, **no** | Al momento | Conectarlo |
| Datos de rendimiento | **No**, Sí | Al momento | Nada: ya existe (F1, Select + R1) |

**Texturas HD** (hecho el 28-12-2026; `docs/TEXTURAS-HD.md`, fase 4):

| Ajuste | Valores (por defecto, en negrita) |
|---|---|
| Texturas HD | **No**, Sí. Si no están generadas, ofrece «Generar texturas HD» |
| Modelo de las texturas HD | **Mezcla** (Real-CUGAN y PBRify), Solo PBRify. Cambiarlo obliga a generarlas otra vez |

**Salir del juego** (hecho el 30-12-2026): última fila, con confirmación (`docs/RUNTIME-NATIVO.md`, 17.39).

Más adelante, cada uno con su issue: formato de imagen (#1), mandos e iconos (#5) y guardado moderno
(#4). Lo que está en el ROADMAP y todavía no existe sale en gris, con «Coming soon» (usuario, 31-12-2026).

Fuera, y por qué:
- **Límite de FPS:** falta entender antes el código de cámara y de dibujo (#11).
- **Volumen de música y efectos (#17, cerrado):** el OPTION del juego ya tiene BGM, SFX y VOICE por separado, y
  funcionan en el runtime (`docs/RUNTIME-NATIVO.md`, 17.35).
- **Saltar los logos:** cambia el arranque del juego; se estudia aparte.

## Dónde se guardan

- Un solo fichero, `{data}/config/ajustes.ini`, que leen y escriben el runtime y RecompLauncher (`config` y `settings` de
  `recomplauncher.json`, que admite INI). Sin `--datos`, en la carpeta de datos del usuario.
- El runtime lo lee al arrancar y lo escribe al cambiar algo, en un temporal que luego sustituye al bueno. Conserva las
  claves que no conoce. Un valor que no vale se ignora, se avisa en el registro y se usa el de por defecto.
- Una opción de la línea de órdenes manda sobre el fichero y no se guarda.
- Con guion o semilla (pruebas y medidas) no se lee, para que los resultados se puedan repetir.

## Dentro del juego

- **Abrir y cerrar:** Select (View en la Deck), al soltarlo y solo si no se ha pulsado otro botón mientras tanto; así
  Select + R1 sigue siendo los datos de rendimiento y no abre el menú. En el PC, también Esc o F2. B también cierra.
- **Manejo:** cruceta o stick para moverse y cambiar, A para aceptar. También teclado. El juego no ve esas pulsaciones,
  y al cerrar no recibe el botón hasta que se suelta.
- **El juego se para** con el menú abierto. Es lo delicado: hay que parar a la vez el hilo del juego, su reloj y el
  sonido, y seguir sin salto de tiempo. Se para al cerrar un fotograma (17.37).
- **Imagen:** el último fotograma con el menú encima, como ya hace el aviso de los shaders (`aurora/0001`). Un cambio de
  letra se ve al cerrar el menú, porque no se puede volver a dibujar un fotograma ya hecho; el menú lo avisa.
- Se dibuja con ImGui, que ya está en el runtime, con letra grande para la pantalla de la Deck. Textos en español o en
  inglés según el sistema.

## Fuente moderna: Lilita One

Elegida por el usuario el 28/12/2026 (comparación en `docs/ANALISIS.md`, «Fuente moderna»). Nunca es el valor por defecto.

- **Mensajes y diálogos:** al cargar una hoja de 24x24, se dibuja cada letra con Lilita One a la escala de la
  ampliación, con la misma celda, línea base y centro, estrechada a x0,7 y con su borde negro.
- Qué letra va en cada celda se lee de la tabla que acompaña a cada hoja **en la ISO del jugador** (entradas 483 y
  2851-2856). En el repo no se guarda.
- **Cifras del combate:** las tres filas de la textura IA4 de vida, munición y energía.
- Lo que no tenga dibujo en la tipografía, los rótulos ya dibujados y los nombres siguen con el escalador.
- La tipografía va sin modificar en la release (28 KB, tiene tildes, «ñ», «¿» y «¡»), con su `OFL.txt` en `licenses/`.
  Se dibuja con stb_truetype, que ya usa `gatcha-fontgen`.
- Fila para `packaging/THIRD-PARTY.md`, que se añade al entrar en la release: Lilita One, Juan Montoreano, SIL OFL 1.1,
  https://github.com/google/fonts/tree/main/ofl/lilitaone.

## Fases

Cada fase se puede publicar sola.

1. **Fichero de ajustes y RecompLauncher.** Lectura y escritura, y los ajustes que ya funcionan en `recomplauncher.json`.
   Pruebas: fichero que falta, roto o con claves desconocidas; cambio en el lanzador que llega al juego.
2. **Menú dentro del juego.** Primero la pausa, sola. Pruebas: 100 pausas en la demo sin cortes de sonido y con el mismo
   resultado que sin pausas (misma semilla); pausa en vídeo, combate y guardado; Windows y Deck.
3. **Fuente moderna.** Pruebas: las mismas capturas de la investigación, todas las hojas (2852 y 2855 no se han visto en
   pantalla) y el cambio de letra en marcha.
4. **Los demás ajustes**, según se cierren sus issues.

## Riesgos

- **Pausar mientras se guarda.** Si la pausa puede dejar una partida a medias, el menú espera a que acabe.
- **Select ya lo usa alguien.** En el mando de GameCube no existe, así que el juego no lo ve; falta comprobar los mandos
  que ya tengan algo asignado ahí.
- **Memoria al cambiar de ampliación.** Las texturas de antes y las nuevas conviven un rato; se mide en la Deck a x4.

## Rediseño: el menú dentro de la tele (aprobado el 30-12-2026)

Rama `feat/menu-tv`, que sale de `runtime/m0` (787adb0). El usuario ha aprobado la maqueta. **Hechas la fase 1 y la 2: el menú ya está en la tele.** Sustituye al menú de la fase 2 y al OPTION del juego.

**Comprobado en Windows** (`tools/win/captura.ps1`, semilla 0x1234, guion `600:UP,660:A,1300:START,1450:RIGHT,1520:UP,1590:A,1760:UP,1820:A`):
- Al elegir OPTION, el juego ya lleva la cámara hasta la tele en unos 40 fotogramas (1592-1632) y dibuja su menú dentro de la pantalla.
- Con el menú abierto la cámara no se mueve: entre los fotogramas 1900 y 2400, 0 de 774 píxeles del marco cambian.
- La pantalla es una malla de 17 vértices con color por vértice, sin textura ni coordenadas de textura. Sale de leer las órdenes GX y los vértices de los
  fotogramas 1639 y 1960; en los dos ocupa la misma caja, x 87,9-556,8 e y 44,9-432,0 de 640x480.

**Decidido: capa, no textura.** No hay textura que sustituir. El menú se dibuja con ImGui sobre las cuatro esquinas de la pantalla, con su
perspectiva, y a la resolución de la ventana. El mismo dibujo sirve para el recuadro del combate.

**OPTION en el ejecutable** (desensamblado de 800FF618-800FFB8C):

| Qué | Dónde |
|---|---|
| Estado de OPTION | puntero en r13-31852; byte 0, fase; byte 1, subfase |
| Lee el mando y cambia las opciones | 800FF698 |
| Ajustes | puntero en r13-31828: +43 estéreo o mono, +44 BGM, +45 SFX, +46 VOICE (0-4), +48 vibración, un bit por jugador |
| Ganancia de cada nivel | tabla en 80319FFC, 3 canales por 5 niveles: 0,6, 0,7, 0,8, 0,9 y 1,0. Por eso el mínimo no es silencio |

**Idioma:** el menú, en inglés, que es la base (usuario, 30-12-2026). El español, más adelante.

**Maqueta:** `build/maqueta-menu/maqueta.html`, en el clon de WSL (no está en git: lleva capturas del juego). Flechas, Q y E para el canal, T para mando o
teclado, I para el idioma, Esc para apagar. Capturas a 1280x800 en `1-imagen.png` a `8-tarjeta.png`; la 6 y la 7 (nieve y encendido) no se han repasado.
- Pantalla de la tele en la maqueta: x 259, y 80, 771x636. En el juego es algo mayor (x 231-1057, y 58-738 a 1280x800): la imagen es de 640x448, no 4:3, y
  la maqueta la había estirado. La proporción es la misma, así que el diseño no cambia.
- Colores: etiquetas `#25d03b`, la elegida `#4dff5f`, valores `#e8cd18`, barra `#283f70`, pestañas `#1d2a45`, ayuda `#25c9e8` sobre negro. El cursor
  es el tornillo amarillo de OPTION.
- Canales: Picture, Sound, Controls y Extras. Los nombres de los botones de combate son provisionales.

**Decisiones del usuario (30-12-2026):**
- El menú, en inglés, que es la base.
- Primero, las ventanas de la tarjeta. «Checking the Memory Card» fuera, y también cargar, guardar y sus avisos de que ha ido bien: solo un icono, el del propio juego.
- Si algo va mal, sí sale una ventana, con Lilita One.
- Siempre hay tarjeta. Las pruebas, con una copia de una partida, nunca sin ella.

**Tiempos dados** (trabajo de Claude, sin la prueba en la Deck): tarjeta, 30-40 min; menú en la tele, 40-50; sonido e imagen, 25-35; controles, 30-40;
extras, combate y repaso, 20-30.

**Orden** (el usuario pidió empezar por la tarjeta):
1. **Hecho.** Ventanas de la tarjeta: siempre hay tarjeta, así que fuera «No Memory Card found», también en el arranque; cargar y guardar, con el icono del juego. Los errores
   de verdad (no se puede escribir, partida dañada) se siguen enseñando.
2. **Hecho.** Menú en la tele: capa, encendido y apagado, canales, ayuda, y OPTION sustituido.
3. **Hecho.** Sonido: volumen de 0 a 100 de música, efectos y voces.
4. **Hecho.** Imagen: sincronía vertical, contador de FPS y efectos nuevos (esperar o no).
5. Controles: dos asignaciones por acción, mando y teclado o ratón, y vibración.
6. Extras: créditos, restaurar todo y salir.
7. Recuadro en combate y repaso a 1280x800.

**Sin averiguar:** qué hace cada botón en combate (`docs/ANALISIS.md`, «Controles del juego»).

### Fase 4: imagen y lo que vendrá (hecha el 31-12-2026)

| Fila | Valores | `ajustes.ini`, `[Pantalla]` | Cómo |
|---|---|---|---|
| Graphics API (solo Windows) | **Automatic**, Direct3D 12, Vulkan | `graficos` | La que intenta primero aurora; cambia al volver a abrir el juego |
| V-sync | **On**, Off | `sincronia` | `aurora_enable_vsync` |
| FPS counter | **Off**, On, Full details | `fps` y `rendimiento` | El contador, arriba a la izquierda; «Full details» son los datos de F1 y Select + R1 |
| New effects | **Wait**, Don't wait | `esperar_efectos` | `AuroraSetDrawsBlocking`: sin esperar, aurora no dibuja lo que usa un shader nuevo hasta que está listo |

- **Coming soon:** en gris, se pueden recorrer para leer la ayuda, pero no cambian. Salen de «Mejoras» del ROADMAP (#1, #2, #8, #10, #11, #13, #14, #18, #21 y
  #23). Para Sound no hay nada apuntado.
- **Windows notice**, en Extras y solo en Windows: vuelve a enseñar el aviso del primer arranque (`docs/WINDOWS.md`, apartado 16).
- **Listas largas:** Picture tiene 14 filas (15 en Windows) y caben 10; se desplaza, con una barra a la derecha.
- **Screen volvía a «Window» en la Deck** (visto por el usuario). El valor se leía de la ventana en cada vuelta, y en el modo juego la ventana nunca dice que está
  completa: diez veces `Pantalla/completa = si` en su registro. Ahora manda lo elegido y solo cambia si el sistema avisa. En el modo juego
  (`GAMESCOPE_WAYLAND_DISPLAY`) sale fijo en «Fullscreen», en gris, porque allí los juegos siempre llenan la pantalla.

**Probado en Windows**, con mando virtual: los cuatro canales, pantalla completa y ventana ida y vuelta, y restaurar. Efectos nuevos, con la caché de shaders
vacía, dos veces el mismo combate a la vez:

| | Avisos de más de 25 ms esperando | Suma | La peor |
|---|---|---|---|
| Wait | 26 | 3307 ms | 760 ms |
| Don't wait | 0 | 0 | 0 |

Sin esperar, en la captura tomada con el combate recién cargado faltaban el cielo y casi todo el escenario; cuatro segundos después, y en las siguientes, no
faltaba nada. Jugando, las dos van a 60 FPS.

**Sin probar:** la Deck; ver a ojo los cortes sin sincronía.

### Fase 3: sonido de 0 a 100 (hecha el 31-12-2026)

**Cómo.** El juego multiplica el volumen por un factor que saca de una tabla con el nivel de la partida, de 0 a 4: 0,6, 0,7, 0,8, 0,9 y 1. Las tablas están en la RAM,
así que se cambian los cinco valores por el nuestro, sin ganchos nuevos ni volver a preparar el juego (`runtime/src/sdk/option.cpp`):

| Tabla | De qué | Quién la mira |
|---|---|---|
| 80319FFC, dos de 5 | Voces, canales 0 y 1 | 800E99C8, 800E9B60, 800E9C78 y 800E9F60 |
| 8031A024 | Música, canal 2, y el vídeo del opening | Las mismas, y 801B737C |
| 8031B430 | Efectos | 800EFB3C, 800EFC04 y 800EFCB8, al empezar cada sonido |

- Lo que ya suena por un canal (803CD218, 68 bytes cada uno) cambia al momento: su volumen (+12), sus dos topes (+16 y +20) y su fundido (+28) se
  multiplican por la misma proporción, y 800E95A4 lo aplica. Un efecto que ya ha empezado, y el vídeo del opening, no cambian hasta el siguiente.
- El porcentaje es de amplitud: 60 suena como el nivel más bajo del original y 100, como el más alto. A 0, silencio.
- Se guardan en `ajustes.ini`: `[Sonido] salida` (`estereo` o `mono`), `musica`, `efectos` y `voces` (de 0 a 100), y `[Controles] vibracion1` a `vibracion4`
  (`si` o `no`). Mandan sobre la partida, y se comprueban una vez por fotograma por si se carga otra. Lo que no está en el fichero sale de la partida.
- Por eso Sound y Controls ya salen fuera de OPTION, también en combate. Con el juego parado, el cambio se oye al volver.

**Medido** (Windows, `--volcado-audio`, misma semilla y mismo guion; amplitud media de cada 2 s):

| Prueba | Resultado |
|---|---|
| Música a 100 frente al original al máximo, en el menú principal | De 0,99 a 1,01 veces |
| Música a 50 frente a 100 | De 0,50 a 0,51 veces |
| Música a 0 | Ni una muestra distinta de cero |
| Mono | Los dos canales, idénticos |
| Combate con la música a 0: solo efectos, solo voces, y todo a 0 | Cada uno suena sin el otro; todo a 0, silencio. VOICE baja solo las voces |
| En combate, música de 100 a 75 desde el menú | Lo que sonaba baja a 0,77 veces |
| En OPTION, música de 0 a 100 manteniendo la cruceta | Vuelve entera |
| En combate, encender la vibración | El mando virtual recibe los golpes siguientes |
| Restaurar todo | Todo a como venía, también en `ajustes.ini` |

También se ha corregido un salto doble en el menú: si la ventana se quedaba parada con la cruceta pulsada, ese tiempo contaba como mantenerla.

**Sin probar:** de oído; con un mando de verdad.

### Fase 2: el menú en la tele (hecha el 30-12-2026)

**OPTION, sustituido** (`runtime/src/sdk/option.cpp`, hilo del juego). Un gancho nuevo, 800FF618, que el juego llama en cada fotograma de OPTION; obliga a
recompilar el módulo. El juego sigue llevando la cámara a la tele, y cargando y guardando la partida al entrar y al salir.

| Fase (byte 0) | El original | Ahora |
|---|---|---|
| 0 | 800FF664: enseña su lista (+40 y +44 del objeto a 1) | No la enseña, y enciende nuestro menú |
| 1 | 800FF698: lee el mando y cambia los ajustes | Hace lo que pide el menú, con las mismas llamadas: 802057D0, 800F0F38 y 8026E0E0 para estéreo o mono, 800E9C78 para la música, 8010D880 para la muestra de vibración |
| 1, subfase 1 | Créditos (800FFABC) | Los mismos, con nuestro menú apagado. Al salir con B se vuelve a encender en Extras |
| 2 | 800FFA04: termina | Igual, cuando el menú ha acabado de apagarse |

**El menú** (`runtime/src/menu.cpp`, hilo principal; `option_ui.hpp`, lo que se pasan los dos hilos):
- En OPTION, el juego sigue en marcha detrás: suenan la música y los efectos de sus menús. Solo se para para generar texturas o salir.
- En cualquier otro sitio se abre con Select, Esc o F2, como antes, con el juego parado. Es el mismo dibujo, algo más pequeño y con un marco de tele. Desde la
  fase 3 tiene los mismos cuatro canales; en Extras, solo salir: los créditos y restaurarlo todo necesitan OPTION.
- Canales con L1 y R1 (también L2 y R2), y Q y E en el teclado. L1 no es ningún botón del juego: solo lo ve el menú.
- Encendido y apagado, 0,3 s; nieve al cambiar de canal, 0,2 s; líneas de barrido y viñeta.
- Restaurar y salir piden A dos veces.
- Todo en inglés. El menú en español de la 0.1.2 ya no está; volverá con la traducción.

**Lo que enseña** (al acabar la fase 4; en cursiva, en gris y con «Coming soon»):

| Canal | Filas |
|---|---|
| Picture | Pantalla, resolución interna, sincronía vertical, contador de FPS, efectos nuevos, texturas HD, modelo, generar, nitidez de los textos, *panorámico, fuente moderna, bordes suaves, más de 60 FPS*, restaurar |
| Sound | Estéreo o mono; música, efectos y voces de 0 a 100; restaurar |
| Controls | Vibración de cada jugador, reasignar botones (fase 5), *iconos de botones, giroscopio*, restaurar |
| Extras | Créditos del juego, *idioma, logros, saltar la introducción*, restaurar todo, salir |

**Probado en Windows a 1280x800** (30-12-2026), con un mando virtual de SDL y copias de una partida:

| Prueba | Resultado |
|---|---|
| Entrar en OPTION | Encendido, sin que llegue a verse el menú original |
| Mono, efectos, voces y vibración; salir, cerrar y volver a abrir | La partida los conserva. Al poner la vibración, el mando recibe la muestra |
| Créditos | Salen dentro de la tele, y B devuelve a Extras |
| Restaurar todo | Vuelve todo a como venía, también en `ajustes.ini` las claves de imagen |
| Generar texturas desde la tele | El juego se para, sale el progreso, se cancela y ofrece seguir |
| Salir de Gatcha Force desde la tele | Se cierra bien |
| Menú en combate | Con su marco y el juego parado. Al cerrarlo sigue |

`gatcha-prueba-ajustes` cubre los canales y pasa en Windows y en Linux (WSL), donde también compila todo y pasan `gatcha-prueba-tarjeta` y
`gatcha-prueba-video`. El reloj de `--prueba-mando` ya no corre si la ventana se queda parada.

**Sin probar:** el sonido del menú y de los cambios de volumen, de oído; un mando de verdad; la Deck. Las pruebas se hicieron con la sesión de Windows
bloqueada, y la ventana se paraba medio segundo de vez en cuando, también fuera del menú. Hay que ver que no pasa con la sesión abierta.

### Fase 1: ventanas de la tarjeta (hecha el 30-12-2026)

Sale de leer el desensamblado (`build/dis.txt`), y está confirmado con el juego en marcha: `--traza-tarjeta` apunta cada cambio de S. Antes del cambio,
el arranque pasaba por los mensajes 0, 2 y 5, y guardar por 0, 3 y 7, con +4 a 240, +6 a 30 y la ventana con +324, +332 y +340. Los scripts que se han usado están en
`build/maqueta-menu/herramientas/` (fuera de git; llevan rutas de una carpeta temporal que habrá que cambiar).

| Qué | Dónde |
|---|---|
| Estado de la tarjeta, S | 803D4978: +0 fase, +1 a +3 subfases, +4 espera del aviso final (240 fotogramas o un botón), +6 espera previa (30), +172 resultado (1 bien, -1 mal), +180 ventana, +192 mandos, +196 texto variable, +204 número de mensaje, +205 indicadores, +208 opción, +209 a +211 estado, parpadeo y cursor |
| Crea la ventana | 801B2080(tipo, líneas, puntero al mensaje). Todas las llamadas salen del módulo de la tarjeta. Llama a 801B1FD8, que también usa la pregunta de escaneo progresivo (80040154 y 80040460) |
| ¿Está abierta? | 801B27A0(ventana): byte +324 distinto de 0. Quien llama descuenta la espera justo después |
| Pregunta con opciones | 801AF0F4(S, opción, x, y, tabla, colores): lee el mando, dibuja las opciones y devuelve `0x80 + opción` al decidir. Solo la llama este módulo |
| Tabla de opciones | 8038096C, 8 bytes por entrada: indicadores (1, en vertical; 2, cualquier mando; 4, dar la vuelta al llegar al final; ninguna entrada lo usa), número de opciones, opción al cancelar, 0 y puntero a los números de texto. `FF` es el texto variable, byte S+196 de la lista en r13-23500 |
| Aceptar y cancelar | 8008B810 es aceptar y 8008B908 cancelar: la segunda pone la opción de cancelar de la tabla |
| Fondo oscuro en la historia | Lo pone el menú del mapa, no la tarjeta: +44 del objeto de la historia (puntero en r13-21068). A 1 oscurece y a 0 aclara, en 5 fotogramas (801A746C-801A74BC) |

**Mensajes** (`afs_data.afs`, entrada 2851, primera pieza; se saca con `tools/afs.py ISO extrae CARPETA 2851`, en una carpeta fuera del repo):
- Se quitan: 0 comprobando, 1 y 2 cargando, 3 guardando, 4 y 5 cargado, 7 guardado, 14 y 15 formateando y formateado, 17 y 18 borrando y borrado, y 10 no hay partida.
- Se quedan, en nuestra ventana: 6 no se ha podido cargar, 8 no se ha podido guardar, 9 y 13 sin tarjeta, 11 no es una tarjeta, 12 sin
  espacio, 19 no se ha podido borrar, 20 partida dañada, 21 y 22 tarjeta sin formato, 23 y 24 tarjeta inservible, 25 partida cambiada, 26 no es la
  tarjeta original.
- Opciones: 27 a 42. El 43, el 44 y el 45 son del escaneo progresivo y no se tocan.

**Cómo está hecho** (`runtime/src/sdk/cardui.cpp`, hilo del juego; `runtime/src/card_ui.cpp`, dibujo):
1. Tres ganchos nuevos en `tools/sdkmap/hooks.py`: 801B2080, 801B27A0 y 801AF0F4. Obligan a recompilar el módulo, también en la Deck al actualizar.
2. 801B2080 no crea la ventana. Devuelve la dirección de S, así que no hace falta RAM libre: quien llama solo lee de ella la altura (+332 y +340) y se la
   pasa a 801AF0F4, que ya no la usa. La de tipo 0 es el rótulo LOAD o SAVE, y tampoco se crea.
3. 801B27A0, con un mensaje de los que se quitan, pone +4 y +6 a 1, para no esperar. Con otra ventana hace lo mismo que la original.
4. 801AF0F4 repite la lógica del juego (mando, sonidos y valor devuelto) sin dibujar. Los primeros 15 fotogramas no atiende al mando, para que nadie
   cierre un error sin verlo, y la opción elegida parpadea 10 fotogramas en vez de 60. No ofrece «MANAGE MEMORY CARD», que lleva al menú de la consola
   (8002A84C).
5. No hay icono nuestro. El juego ya dibuja el suyo, una tarjeta arriba a la derecha, mientras lee o escribe; el de la maqueta salía a la vez y se quitó
   tras la prueba en la Deck. Al guardar desde la historia, +44 del objeto de la historia se pone a 0, para que el mapa no se quede oscuro.
6. Tarjeta sin partida (10): no es un error, y no se avisa (decidido por el usuario el 30-12-2026). Solo sale de 801AFF14; 801AF0F4 devuelve
   directamente la opción 0, seguir sin cargar, y el juego pone el resultado -1 como si se hubiera elegido.
7. Los avisos llevan texto nuestro, en inglés, con Lilita One. «REPLACE», «INSERT» y «RETRY» se llaman «Try again».

**Errores que antes no se veían:**
- **No se puede escribir la partida.** El juego escribe en la tarjeta en memoria y daba el guardado por bueno aunque fallara el fichero. Ahora, antes del
  mensaje 7 se comprueba; si ha fallado, pasa a su «no se ha podido guardar» (8), que dice la carpeta y deja reintentar. Tampoco se insiste ya en cada
  vuelta, que además impedía abrir el menú: se reintenta con la siguiente escritura y al cerrar.
- **No se puede usar la carpeta al arrancar.** El mensaje 13 dice cuál es, y «Try again» vuelve a abrirla.

**Probado en Windows a 1280x800** (30-12-2026), con copias de una partida:

| Prueba | Resultado |
|---|---|
| Arranque | De 5 segundos y medio a 38 fotogramas de comprobar y cargar, sin ventanas |
| Guardar y cargar desde OPTION y EDIT FORCE | Solo el icono del juego. La partida se carga en el ejecutable nuevo y en el anterior |
| Partida dañada | Aviso; «Delete» la aparta en `borradas/` y el juego sigue. Con un mando virtual de SDL |
| Tarjeta vacía | Sin avisos al arrancar ni al entrar en OPTION y EDIT FORCE. Al salir se guarda la primera partida |
| No se puede escribir la partida | Aviso con la carpeta. Quitado el obstáculo, «Try again» guarda |
| Carpeta que no se puede usar, y `--sin-tarjeta` | Aviso 13 |
| Pregunta del escaneo progresivo | Sale igual que antes. Solo se ve forzando `VIGetDTVStatus` a 1: en el port no aparece |
| Guardar desde la historia, SAVE y SAVE AND QUIT | El mapa se aclara al empezar a guardar. Si falla, el aviso oscurece lo de detrás |

`gatcha-prueba-tarjeta` cubre el fallo de escritura y el reintento. En Linux (WSL) compila, arranca con la tarjeta vacía sin avisos, y pasan
`gatcha-prueba-tarjeta`, `gatcha-prueba-ajustes` y `gatcha-prueba-video`.

**Probado por el usuario en la Deck, en modo juego, con su mando** (30-12-2026): con partida, tarjeta vacía, partida dañada y fallo al guardar. De ahí
salen los dos cambios del punto 5, que solo están probados en Windows.

**Sin probar:** los avisos de TRADE y de la ranura B. El formateo (14 y 15) conserva su espera de 4 segundos al terminar, pero no
debería salir: la tarjeta siempre está formateada.

### Fase 5, reasignar botones (31-12-2026, #23)

**Desactivada en la 0.4.0** (`kButtonMapping` en `runtime/src/menu.hpp`): sale en gris, como «Coming soon». Irá en la siguiente versión, con «Bring your own controller».

Controls, «Button mapping»: ocho acciones con dos botones cada una, para el mando y para teclado y ratón (L1 y R1 cambian de uno a otro). A, y luego
el botón nuevo; Y quita el marcado; «Reset these buttons» restaura los de ese aparato y «Reset this tab», los de los dos.
- **Dónde se guarda:** en `config/input.json`, con los perfiles de aurora. Cada mando recuerda los suyos. Solo jugador 1.
- **No se puede quedar uno atascado:** el menú de ajustes lee el mando y el teclado en crudo (`pad_bindings::raw_pad`), así que se maneja siempre igual. Un
  botón que ya usa otra acción se intercambia; si eso dejara a la otra sin ninguno, no se cambia. Ninguna acción se queda vacía. No se pueden asignar la
  cruceta, las teclas de mover, F1, F2 ni el botón Guide; View y Esc dejan lo que había, y a los 6 segundos se deja solo.
- **L y R:** el gatillo analógico va con su botón. Si R pasa a L1, R2 deja de contar.
- Código: `button_map.*` (las reglas, sin SDL; pruebas en `tools/ajustes/prueba.cpp`), `pad_bindings.*` (aurora) y la página en `menu.cpp`.

Probado en Windows a 1280×800 con mando virtual y teclas enviadas a la ventana: asignar, intercambiar, borrar, dejarlo, esperar, botón no permitido,
restaurar, y que al reabrir el juego obedece (con A y X cambiados, STORY se abre con X y no con A). Sin probar: un mando de verdad, los gatillos como
botón nuevo (el mando virtual no los pulsa), el ratón y la Deck.
