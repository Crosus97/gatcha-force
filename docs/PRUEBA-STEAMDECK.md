# Prueba en la Steam Deck (modo escritorio)

Qué medimos: cuánto tarda `prepare`, los FPS y si se oye bien.

Necesitas `GatchaForce-<versión>-Linux-x64.tar.xz` y tu ISO de Gotcha Force (USA). Pásalos a
la Deck (por USB, red o como prefieras), por ejemplo a `~/Downloads`. Deja la Deck
enchufada: `prepare` tarda.

Todo se hace en **Konsole**.

## 1. Descomprimir y comprobar

```sh
cd ~/Downloads
tar -xJf GatchaForce-*-Linux-x64.tar.xz
cd gatcha-force
./check-system.sh
```

Si termina en `Todo carga`, sigue. Si dice `NO ARRANCA` o `FALTA`, para aquí y mándame
toda la salida.

## 2. Preparar (extrae el disco, recompila y compila el módulo)

Cambia la ruta del ISO por la tuya:

```sh
time ./gatcha-force --prepare "--game=$HOME/Downloads/Gotcha Force (USA).iso" --data ~/gatcha-data 2>&1 | tee ~/gatcha-prepare.log
```

Verás líneas `progress ...`. Al terminar, `time` imprime `real XmYs`: **apúntalo**.
Necesita algo más de 1 GB libre en `~/gatcha-data` mientras compila (al terminar quedan unos 850 MB).

Si se corta, vuelve a lanzar el mismo comando: empieza de cero. Cuando termina bien,
otra ejecución responde `Already built`.

## 3. Jugar

```sh
./gatcha-force --data ~/gatcha-data 2>&1 | tee ~/gatcha-play.log
```

- El título de la ventana muestra los FPS. Apunta los que ves en los logos y en la
  pantalla de título, y si bajan con el tiempo.
- Apunta si el audio suena bien o se entrecorta.
- Los mandos todavía no están configurados (fase 3), así que puede que no responda a los
  botones. Para esta prueba basta con la intro y la pantalla de título.
- Ciérralo con la ventana o con Ctrl+C en Konsole.

## 4. Qué mandarme

- La salida de `./check-system.sh`.
- El `real` de `time` y las últimas 20 líneas de `~/gatcha-prepare.log`.
- FPS y audio.
- Las últimas 30 líneas de `~/gatcha-play.log`.

Todo lo que escribe el juego queda en `~/gatcha-data`: `game/` es tu disco extraído, `build/`
el módulo compilado, `user/` la configuración y las partidas, y `cache/` la caché de shaders.
Para borrarlo todo: `rm -rf ~/gatcha-data`.
