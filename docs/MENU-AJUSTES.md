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
(#4). El menú no enseña un ajuste hasta que funciona.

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

## Rediseño: el menú dentro de la tele (propuesta, 30-12-2026)

Rama `feat/menu-tv`. Sin programar: pendiente de que el usuario apruebe la maqueta. Sustituye al menú de la fase 2 y al OPTION del juego.

**Comprobado en Windows** (`tools/win/captura.ps1`, semilla 0x1234, guion `600:UP,660:A,1300:START,1450:RIGHT,1520:UP,1590:A,1760:UP,1820:A`):
- Al elegir OPTION, el juego ya lleva la cámara hasta la tele en unos 40 fotogramas (1592-1632) y dibuja su menú dentro de la pantalla.
- Con el menú abierto la cámara no se mueve: entre los fotogramas 1900 y 2400, 0 de 774 píxeles del marco cambian.
- La pantalla es una malla de 17 vértices con color por vértice, sin textura ni coordenadas de textura. Sale de leer las órdenes GX y los vértices de los
  fotogramas 1639 y 1960; en los dos ocupa la misma caja, x 87,9-556,8 e y 44,9-432,0 de 640x480.

**Decisión propuesta: capa, no textura.** No hay textura que sustituir. El menú se dibuja con ImGui sobre las cuatro esquinas de la pantalla, con su
perspectiva, y a la resolución de la ventana. El mismo dibujo sirve para el recuadro del combate.

**OPTION en el ejecutable** (desensamblado de 800FF618-800FFB8C):

| Qué | Dónde |
|---|---|
| Estado de OPTION | puntero en r13-31852; byte 0, fase; byte 1, subfase |
| Lee el mando y cambia las opciones | 800FF698 |
| Ajustes | puntero en r13-31828: +43 estéreo o mono, +44 BGM, +45 SFX, +46 VOICE (0-4), +48 vibración, un bit por jugador |
| Ganancia de cada nivel | tabla en 80319FFC, 3 canales por 5 niveles: 0,6, 0,7, 0,8, 0,9 y 1,0. Por eso el mínimo no es silencio |

**Idioma:** el menú, en inglés, que es la base (usuario, 30-12-2026). El español, más adelante.

**Orden** (el usuario pidió empezar por la tarjeta):
1. Ventanas de la tarjeta: siempre hay tarjeta, así que fuera «No Memory Card found», también en el arranque; cargar y guardar, con un icono. Los errores
   de verdad (no se puede escribir, partida dañada) se siguen enseñando.
2. Menú en la tele: capa, encendido y apagado, canales, ayuda, y OPTION sustituido.
3. Sonido: volumen de 0 a 100 de música, efectos y voces.
4. Imagen: sincronía vertical, contador de FPS y efectos nuevos (esperar o no).
5. Controles: dos asignaciones por acción, mando y teclado o ratón, y vibración.
6. Extras: créditos, restaurar todo y salir.
7. Recuadro en combate y repaso a 1280x800.

**Sin averiguar:** el código de las ventanas de la tarjeta, qué hace cada botón en combate (`docs/ANALISIS.md`, «Controles del juego») y si VOICE baja solo las voces.
