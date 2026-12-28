# Texturas HD: plan de implementación

Fecha: 28/12/2026. **Pendiente de aprobar por el usuario; nada implementado.** Investigación y medidas: `docs/ANALISIS.md`, «Texturas: inventario y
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
- **Carpeta** `texturas-hd/` en los datos del jugador, con `manifiesto.json`: huella de la ISO, de los pesos y versión de la regla, modelo, escala y
  la lista de texturas con su estado. Si no coincide, no se carga y se ofrece rehacerlas.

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
6. **Release.** Pesos y licencias en `THIRD-PARTY.md`, tamaño de la descarga y prueba en la Deck desde una instalación limpia.

## Riesgos

- **Memoria en la Deck.** aurora guarda hasta 4 GB de texturas de reemplazo (`kReplacementCacheBudgetBytes`); habrá que bajarlo ahí.
- **Tirones al cargar.** aurora las carga en otros hilos con un límite por fotograma; se mide en la fase 3.
- **Texturas que el juego modifica en memoria.** Su huella cambia y se vería la original. En las tres demos no ha pasado.
- **Compilar ncnn** en Windows y en la release de Linux: tamaño y dependencias, sin medir. Es lo primero de la fase 2.
- **Conversión de PBRify a ncnn:** hecha con pnnx. Hay que dejarla repetible y con su huella en `tools/deps.json`.
