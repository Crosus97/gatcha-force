# Medidas del runtime nativo en la Deck

Se copian a `~/gatcha-force-dev/runtime` en la Deck, junto a `gatcha-runtime`, `font_ansi.bin` y la ISO.
Resultados: `docs/RUNTIME-NATIVO.md`, 17.22 a 17.24.

- `gatcha-medida.sh`: tres pasadas de 110 s de la misma demo (durmiendo, espera automática, y espera
  automática con el fotograma entero). Se añade a Steam con `steamos-add-to-steam` y se lanza en modo juego.
  Al acabar deja `juego.fin`; los datos quedan en `g0`, `gA` y `gE` (`.csv`, `.txt`, `.log`).
- `lanza.sh NOMBRE SEGUNDOS [opciones]`: una pasada desde SSH en la sesión gráfica abierta. Se lanza con
  `systemd-run --user --collect`, para que no dependa de la conexión. `EXE` elige otro ejecutable.
- `muestra.sh FICHERO SEGUNDOS`: cada segundo, frecuencia mayor de CPU, potencia, GPU y temperatura.
- `resumen.py CSV...`: resumen del combate; se ejecuta en el PC.
- `ciclos.c`: mod de ModernGekko que cuenta ciclos e instrucciones por fotograma. Necesita un módulo
  traducido con `--entry-hooks` y la línea `8021379C PADRead` (17.23).

Antes de medir, comprueba que no hay nada más corriendo y que la preferencia de energía es `balance_performance`.
