# axprueba: prueba muestra a muestra del mezclador de AX

Comprueba que `runtime/src/ax/mixer.cpp` da lo mismo que ModernGekko (Dolphin), que aquí solo sirve
de referencia. Herramienta de desarrollo: no entra en ninguna release. Las grabaciones salen de la
ISO del jugador y se quedan en `build/axprueba/`, fuera del repo.

- `graba.c`: mod de ModernGekko. En cada ciclo de AX graba lo que la mezcla va a leer (canales, voces,
  envolvente, tabla del compresor, copias a ARAM) y lo que ha escrito (audio, envolvente y voces).
- `compara.cpp`: pasa esas entradas por el mezclador del runtime y compara las salidas.
- `lecturas.py`: compara las lecturas de disco de `run.log` con las que imprime `gatcha-runtime`.
- `sonido.cpp`: compara `salida.s16` con lo que el runtime envía a la tarjeta (`--volcado-audio`).
- `prueba.sh`: compila las dos cosas, graba sin ventana y compara. Una ejecución cada vez.

```sh
tools/axprueba/prueba.sh demo 0x1234 5400           # título, menú y demo de combate
tools/axprueba/prueba.sh forzada 0x5A71 3600 forzar  # activa lo que el juego no usa
gzip -dc build/axprueba/demo/grabacion.gz | build/axprueba/compara   # repetir solo la comparación
```

Otro recorrido: `AXP_GUION="lectura:botones,..."` (botones de `PADStatus` en hexadecimal).

Argumentos: nombre, semilla del azar del juego y lecturas del mando (60 por segundo de juego). Hace
falta ModernGekko compilado (`make moderngekko`), el módulo (`make recompile`) y los ficheros
extraídos (`make extract`). `compara` sale con 0 solo si no hay nada distinto ni sin hacer, y deja el
audio mezclado en `salida.s16` (32 kHz, estéreo, 16 bits big-endian, derecha primero).
