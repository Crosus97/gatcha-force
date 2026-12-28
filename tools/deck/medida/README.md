# Medidas del runtime nativo en la Deck

Se copian a `~/gatcha-force-dev/runtime` en la Deck, junto a `gatcha-runtime`, `font_ansi.bin` y la ISO.
Resultados: `docs/RUNTIME-NATIVO.md`, 17.22 a 17.24.

- `gatcha-medida.sh`: el vídeo del opening (150 s) y la demo de combate (110 s), solos. Se añade a Steam con
  `steamos-add-to-steam` y se lanza en modo juego. Al acabar deja `juego.fin`; los datos quedan en `v` y `d`
  (`.csv`, `.txt`, `.log`). Hasta el 27-12-2026 hacía tres pasadas de la demo (`g0`, `gA` y `gE`).
- `gatcha-medida-textos.sh`: la demo cuatro veces, sin y con `--escalado-textos` (17.34). Se lanza igual, unos 8 min.
- `gatcha-medida-texturas.sh`: la demo cuatro veces, sin texturas HD, a x2, a x4 y sin ellas. Usa `hd/gatcha-hd`, copia
  del runtime que se prueba, y los paquetes de `~/gatcha-force-dev/texturas-hd/`. Unos 8 min.
- `gatcha-titulo.sh`: prueba de oído del título, con el estado de la salida de audio.
- `lanza.sh NOMBRE SEGUNDOS [opciones]`: una pasada desde SSH en la sesión gráfica abierta. Se lanza con
  `systemd-run --user --collect`, para que no dependa de la conexión. `EXE` elige otro ejecutable.
- `muestra.sh FICHERO SEGUNDOS`: cada segundo, frecuencia mayor de CPU, potencia, GPU, temperatura y memoria.
- `resumen.py CSV...`: resumen del combate; se ejecuta en el PC.
- `ciclos.c`: mod de ModernGekko que cuenta ciclos e instrucciones por fotograma. Necesita un módulo
  traducido con `--entry-hooks` y la línea `8021379C PADRead` (17.23).

Antes de medir, comprueba que no hay nada más corriendo y que la preferencia de energía es `balance_performance`.
