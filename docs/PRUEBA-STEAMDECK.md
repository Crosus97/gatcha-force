# Prueba en la Steam Deck (modo escritorio)

Qué medimos: cuánto tarda `prepare`, los FPS, si se oye bien y si el mando funciona.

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

## 3. Prueba de mandos (`--input-test`)

Antes de jugar, en Konsole:

```sh
./gatcha-force --input-test --data ~/gatcha-data 2>&1 | tee ~/gatcha-input.log
```

- Primero lista los mandos que ve, con su nombre (por ejemplo `SDL/0/Steam Deck`) y su tipo.
- Pulsa **todos** los botones, mueve los dos sticks en las cuatro direcciones y aprieta los
  gatillos poco a poco hasta el fondo. Cada uno imprime una línea con el control de GameCube
  que le toca. Los gatillos dan dos líneas: "pulsado" (L/R analógico) y "a fondo" (el clic
  digital, al 90 %).
- Para terminar: mantén **View (⧉) + L1** un segundo. Es la misma combinación que cierra el
  juego. También vale Ctrl+C.
- Si un botón no imprime nada, es que Steam se lo está quedando: apúntalo.

## 4. Jugar en Konsole

```sh
./gatcha-force --data ~/gatcha-data 2>&1 | tee ~/gatcha-play.log
```

- Las primeras líneas (`gatcha-force: ...`) dicen qué mando ha detectado y si ha creado el
  perfil. Quedan también en `~/gatcha-data/logs/gatcha-force.log`.
- El título de la ventana muestra los FPS. Apunta los que ves en los logos y en la
  pantalla de título, y si bajan con el tiempo.
- Apunta si el audio suena bien o se entrecorta.
- Mandos: A = A, B = B, X = X, Y = Y, START = START, R1 = Z, gatillos = L/R, stick izquierdo
  = stick, stick derecho = stick C, cruceta = cruceta.
- Comprueba la ventana LOAD con la tarjeta nueva: con la 0.0.2 solo se movía arriba y abajo y
  no aceptaba con A. Apunta si ahora acepta.
- Para salir: mantén **View (⧉) + L1** un segundo. Apunta si se cierra.

## 5. Jugar desde RecompLauncher

Instala la 0.0.4 desde RecompLauncher y juega una vez desde el escritorio y otra desde Big
Picture (modo juego).

- Escritorio: debería abrirse en ventana. Big Picture: en pantalla completa.
- En cada uno, apunta si el mando responde y si **View + L1** cierra el juego y vuelves al
  launcher.
- Manda `logs/gatcha-force.log` de la carpeta de datos (`{data}`) que RecompLauncher crea
  para el juego: el nombre del mando puede cambiar entre el escritorio y el modo juego.

## 6. Qué mandarme

- La salida de `./check-system.sh`.
- El `real` de `time` y las últimas 20 líneas de `~/gatcha-prepare.log`.
- `~/gatcha-input.log` entero.
- FPS, audio, la ventana LOAD y si View + L1 cierra el juego.
- Las últimas 30 líneas de `~/gatcha-play.log`.
- Los `gatcha-force.log` de las dos partidas desde RecompLauncher.

Todo lo que escribe el juego queda en `~/gatcha-data`: `game/` es tu disco extraído, `build/`
el módulo compilado, `user/` la configuración (el perfil del mando está en `user/Config/GCPadNew.ini`)
y las partidas, `logs/` el registro de `gatcha-force` y `cache/` la caché de shaders.
Para borrarlo todo: `rm -rf ~/gatcha-data`.
