# Texturas HD: plan de implementación

Aprobado por el usuario el 28/12/2026. **Hechas las fases 1 a 3; la 4, en pruebas.** Investigación y medidas: `docs/ANALISIS.md`, «Texturas: inventario y
ampliación». Prototipo: `build/prototipos/texturas-hd/` (fuera de git).

## Qué tendrá el jugador

- En el menú y en RecompLauncher: **Texturas HD** (No, por defecto; Sí) y **Modelo** (Mezcla, por defecto; Solo PBRify).
- «Generar texturas HD»: una sola vez, a partir de su ISO, con progreso, cancelable, y sigue donde se quedó.
- Exportar e importar, para generarlas en el PC y copiarlas a la Deck. La release no lleva texturas.

## Cuánto tarda y cuánto ocupa (1484 texturas)

| | Portátil (T600) | Deck |
|---|---|---|
| Mezcla, muestra de 148 (dos pasadas en la Deck) | 6,3 s | 12,2 y 11,8 s |
| Solo PBRify, misma muestra | 4,0 s | 6,5 y 6,3 s |
| Mezcla, todo | 67 s (medido) | unos 2 min (estimado: la muestra tiene 1 de cada 10,6 texels) |
| Solo PBRify, todo | 48 s (medido) | algo más de 1 min (estimado) |
| Compresión BC7 con mipmaps, x4 (estimada) | 1 min con 8 hilos | 1,5 min con 8 hilos |
| Compresión BC7 con mipmaps, x2 (estimada) | 15 s | 22 s |

- **En la Deck, entre 2 y 4 minutos en total.** No hace falta un modelo rápido: `animevideov3` queda fuera.
- Todas las salidas de la Deck pasaron la comprobación (148 de 148 en cada modo). Medido con batería, al 19 %.
- En disco, con mipmaps (calculado): unos 795 MB a x4 y 200 MB a x2.

## Decisiones técnicas

- **Programa aparte, `gatcha-texturas`**, como `gatcha-dol`. Si falla la tarjeta gráfica o la biblioteca, el juego sigue. Lo lanzan el
  menú y `gatcha-force --texturas-hd`, y escribe su progreso línea a línea.
- **ncnn como biblioteca, enlazada estática**, con Vulkan. Una textura cada vez.
- **Compresor: bc7enc** (richgel999/bc7enc_rdo; MIT o dominio público), en el procesador, con 16 particiones. Con la muestra: RMS mediana 1,02 y
  p95 3,69; 9,1 Mpx/s en la Deck y 13,4 en el portátil (WSL), con 8 hilos. Con 64 particiones tarda un 28 % más en la Deck y no mejora (1,01).
  La vía rápida (sin particiones) baja a 1,50 y 4,82.
- **Formato:** DDS BC7 con mipmaps y nombres de Dolphin, que aurora ya lee (`load_replacement_directory`).
- **Escala:** automática, x2 en la Deck y x4 con ventanas de más de 1080 líneas; se puede cambiar. Se genera siempre a x4 y se reduce.
- **Qué va con cada modelo**, y qué se deja como está: la regla automática de `ANALISIS.md`. Las 160 miniaturas de borgs entran como las demás.
- **Carpeta** `texturas-hd/` en los datos del jugador, con `manifiesto.txt`. Primera línea: versión de la receta, huella del disco y de los pesos, modelo y
  escala; después, una línea por textura con su huella (u `original`), y `fin`. Si la primera línea cambia, se rehace todo.

**Comprobación de cada textura** (la del prototipo): resultado sin error, tamaño exacto y valores finitos, con hasta 3 intentos; parecida a la
original al reducirla; escrita en un temporal, releída y comparada; y solo entonces, su nombre definitivo. Con DDS se
compara además lo descomprimido con lo generado. Lo que falle se queda con la original y se apunta en el manifiesto.

## Fases

Cada una se puede probar sola.

1. **Extraer en C++.** Pasar `tools/afs.py` y `tools/texturas.py` al programa. Prueba: las mismas 2421 texturas, nombre a nombre, que el
   inventario de Python, y píxel a píxel que el volcado de aurora en tres demos.
2. **Generar.** ncnn, los dos modelos, la regla, la corrección de color, bc7enc, el manifiesto y la reanudación. Pruebas: las 1484 en los dos
   modos, en Windows, WSL y la Deck; cortar a la mitad y seguir; disco lleno; fichero dañado a propósito; sin Vulkan.
3. **Cargar en el juego.** `--texturas-hd`, y activar o quitar en marcha. Pruebas: capturas de las tres demos; memoria y tiempos por fotograma
   en la Deck con y sin ellas, que no debe perder los 60; y si se ve el cambio de la original a la HD al cargar.
4. **Menú y RecompLauncher.** Los dos ajustes, generar con progreso, y los avisos de espacio y de batería. Con el juego parado mientras genera.
5. **Exportar e importar.** Un fichero con el manifiesto; al importar se comprueban la ISO y cada textura.
6. **Release.** Pesos y licencias en `THIRD-PARTY.md`, símbolos fuera del ejecutable de Linux, tamaño de la descarga y prueba en la Deck desde una instalación limpia.

## Riesgos

- **Memoria en la Deck.** aurora guarda hasta 4 GB de texturas de reemplazo (`kReplacementCacheBudgetBytes`); habrá que bajarlo ahí.
- **Tirones al cargar.** aurora las carga en otros hilos con un límite por fotograma; se mide en la fase 3.
- **Texturas que el juego modifica en memoria.** Su huella cambia y se vería la original. En las tres demos no ha pasado.

## Resultados

### Fase 1: extraer (`runtime/src/texturas/extract.cpp`)

- Las mismas 2421 texturas que el inventario de Python: nombres, píxeles, bordes y tipos. Con lo que dibujan las demos (aurora), 214 de 215
  iguales píxel a píxel; la otra es nuestra fuente del sistema.
- 1484 para ampliar, 906 de textos y 31 máscaras. 1,6 s en Windows y 1,0 s en WSL, con el mismo resultado byte a byte.

### Fase 2: generar (`runtime/src/texturas/generate.cpp`)

`gatcha-texturas genera <disco> <carpeta> [--modelo mezcla|pbrify] [--escala 2|4]`. ncnn 20261020 estática, solo con las capas que usan los
modelos (`runtime/cmake/Ncnn.cmake`): el programa ocupa 5,4 MB en Windows y los pesos (`runtime/modelos/`), 3,7 MB. Usa el Vulkan del sistema.
La conversión de PBRify se repite con `tools/texturas-hd/convierte_pbrify.py` y da los mismos pesos.

| Portátil (T600), las 1484, con compresión y comprobación | Tiempo | En disco |
|---|---|---|
| Mezcla, x4 | 59,3 s | 795,0 MB |
| Solo PBRify, x4 | 47,6 s | |

- **Frente al prototipo** (mezcla, sin comprimir): RMS mediana 0,23, p95 0,71 y máximo 1,39 sobre 255.
- **Ninguna rechazada** en los dos modos ni a x2 (199,5 MB). Los 4452 DDS tienen el tamaño exacto.
- **Fallos probados:** un fichero dañado y otro borrado (rehace solo esos dos), manifiesto cortado, cancelar y seguir, sin sitio al empezar, disco
  que se llena a mitad (avisa; al repetir, sigue), sin gráfica con Vulkan y sin modelos. Los de cancelar y disco, en WSL con llvmpipe.
- La huella de los pesos es la misma en Windows y en Linux (`.gitattributes`): un paquete hecho en el PC vale en la Deck.

### Fase 3: cargar en el juego (`runtime/src/texturas/pack.cpp`)

`--texturas-hd <carpeta>`, `--memoria-texturas <MB>` (512 por defecto) y, para pruebas, `--prueba-texturas N` (las quita y las pone cada N fotogramas).

- Tres demos (semillas 0x1234, 0x2222 y 0x3333) a x4 en Windows: de 82 a 94 texturas y de 31 a 35 MB por combate, sin ficheros con error.
- Ponerlas o quitarlas en marcha: 13 y 1 ms. Al quitarlas vuelve la imagen original.
- Con un límite menor que lo que usa la escena (15 MB), aurora las descarta y carga sin parar (10.572 veces): el límite tiene que ir holgado.
- **Fluidez en el portátil** (demo 0x1234, x4, resolución x2): 59,5 FPS con ellas y 59,4 y 59,5 sin ellas; trabajo de dibujo, 0,27 ms frente a 0,28.
- **Cuánto tarda en aparecer cada textura:** 7 ms de media y 19 como mucho, uno o dos fotogramas; mientras, se ve la original o una reducida.
  La primera vez que se juega, con los shaders sin compilar, hasta 831 ms: coincide con la parada que ya hacen los shaders, con la imagen quieta.
- **En la Deck** (28-12-2026, modo juego, `tools/deck/medida/gatcha-medida-texturas.sh`; demo 0x1234, lecturas 4400-5389):

| Pasada | FPS | Trabajo medio y p95 | Fotogramas de más de 20 ms | Texturas en memoria | VRAM de toda la consola, máxima |
|---|---|---|---|---|---|
| Sin texturas HD, primera | 59,6 | 9,66 y 10,87 ms | 2 | – | 1123 MB |
| x2 | 59,8 | 9,73 y 10,93 ms | 1 | 98, 9,1 MB | 953 MB |
| x4 | 59,8 | 9,58 y 10,84 ms | 1 | 98, 36,4 MB | 989 MB |
| Sin texturas HD, última | 59,8 | 9,55 y 10,75 ms | 1 | – | 933 MB |

  - El fotograma lento (67 ms) sale en las cuatro pasadas: no es de las texturas. El usuario las vio mejor y sin tirones.
  - Cada textura aparece en 4 ms de media (x2) y 5 (x4), y 26 como mucho. Potencia: 6,8 y 6,9 W, igual que sin ellas.
  - La memoria del proceso (RSS) no vale: `muestra.sh` lo buscaba por un nombre que el juego cambia.
  - Generarlas en la Deck, con batería: 147,5 s a x4 (795 MB) y 122,5 s a x2 (199,5 MB); las 1484 correctas.

### Fase 4: menú y RecompLauncher

- **Ajustes** (`ajustes.ini`): `Texturas/hd` (si, no), `Texturas/modelo` (mezcla, pbrify) y `Texturas/escala` (auto, 2, 4). El tamaño no está en el
  menú del juego, solo en RecompLauncher (opciones avanzadas). Automático: x4 en pantallas de más de 1080 líneas y x2 en las demás; en el juego, un
  paquete ya hecho vale con el tamaño que tenga.
- **Menú:** «Texturas HD», «Modelo de las texturas» y «Generar texturas HD». Genera con el juego parado, con porcentaje y barra; A o B cancelan y
  luego sigue donde se quedó. Al acabar, las pone. Avisa de batería, falta de espacio (cuánto), falta de Vulkan y otros fallos. Si falta
  `gatcha-texturas`, no enseña las filas.
- **El proceso** (`runtime/src/texturas/generator.cpp`): `gatcha-texturas` aparte; un fallo suyo no cierra el juego, y al cerrar la ventana se para.
- **RecompLauncher:** casilla «Make HD textures» en la instalación (`prepare.options`, desmarcada), con su progreso, y los tres ajustes. Si la
  generación falla, el juego queda instalado igual. Ya instalado, se generan desde el menú del juego: RecompLauncher no admite botones propios.
- **Suelto:** `gatcha-force --texturas-hd --iso <iso> --data <dir>`.
- **Probado en Windows** con el mando virtual: generar entero, cambiar de modelo, cancelar, seguir y cerrar la ventana a mitad.
- **Release de prueba en Linux** (`make release`, sin publicar): `gatcha-texturas` ocupa 8,8 MB y los modelos, 3,7. En WSL, sin gráfica: `--prepare
  --texturas-hd` deja el juego listo y dice por qué no hay texturas (código 0); suelto, sale con 1. En la Deck, `gatcha-force --texturas-hd` las
  genera (x2 automático, 195 MB) y las deja puestas en los ajustes.
- **El menú en la Deck, probado por el usuario** (28-12-2026, modo juego): se lee bien. Quitó y puso las texturas, cambió a «Solo PBRify» y las generó enteras
  desde el menú en 61,5 s (x2, con batería); después jugó, sin ficheros con error y con 9,2 MB en memoria. El proceso ocupaba 339 MB. No canceló a mitad:
  eso solo está probado en Windows y, sin el menú, en WSL.
- **Falta probar:** cancelar y seguir desde el menú en la Deck, y la casilla y los ajustes dentro de RecompLauncher (necesitan una release).
- **Para la release (fase 6):** hecho en la 0.1.3: licencias de glslang y de los modelos en `licenses/`, y `THIRD-PARTY.md` al día.
- **Instalación limpia de la 0.1.3** (WSL, desde el `.tar.xz`, con HOME vacío y rutas con espacios): sin la casilla y con ella, el juego queda listo (unos
  3 min 25 s). WSL no tiene gráfica con Vulkan: con la casilla lo avisa y sale con 0. En la Deck solo se ha probado generar, no el `prepare` entero con la casilla.
