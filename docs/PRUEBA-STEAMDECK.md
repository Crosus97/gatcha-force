# Prueba de una release en la Steam Deck

Para la 0.1.0 y siguientes, con el runtime nativo. Deja la Deck enchufada: `prepare` compila el juego.

## Prueba corta de la 0.2.0, antes de publicarla

Unos 15 minutos. Copia `GatchaForce-0.2.0-Linux-x64.tar.xz` a la Deck y, en modo escritorio, en Konsole:

```sh
mkdir -p ~/gatcha-force-020 && tar -xJf GatchaForce-0.2.0-Linux-x64.tar.xz -C ~/gatcha-force-020 && cd ~/gatcha-force-020/gatcha-force
./check-system.sh
./gatcha-force --prepare "--game=<tu ISO>" --data ~/gatcha-force-020/datos
./gatcha-force --data ~/gatcha-force-020/datos
```

Va en una carpeta aparte: no toca la instalación de RecompLauncher ni sus partidas.

- [ ] `check-system.sh` acaba en «Todo carga».
- [ ] `--prepare` termina, y sus mensajes salen en tu idioma. Apunta cuánto tarda.
- [ ] El vídeo del opening (al empezar STORY): sin líneas en los movimientos, sin tirones y con el sonido seguido.
- [ ] OPTION → RUMBLE → 1P en ON: la Deck vibra al activarlo. Después, en un combate, vibra con los golpes fuertes que recibes, no con los que das.
- [ ] Con View abierto, la vibración se para. Al cerrar el menú, el juego sigue bien.
- [ ] Guardar. Después, View → Salir del juego → A → A: se cierra solo. Al volver a abrir, la partida carga.
- [ ] Un combate con Select + R1: sigue a 60 FPS.
- [ ] Si se puede, abrirlo también en modo juego y repetir la vibración: con Steam Input el mando llega por otro camino.

Después se puede borrar `~/gatcha-force-020`. Lo de dentro de RecompLauncher (actualizar sin recompilar, ajustes de la ficha, casilla de
texturas HD, copia verificada) solo se puede probar con la versión ya publicada.

## Con RecompLauncher

1. Actualiza Gatcha Force y deja que prepare el juego. Apunta cuánto tarda.
2. No muevas ni borres la ISO: el juego la lee al jugar.
3. Juega desde el escritorio (ventana) y desde Big Picture o el modo juego (pantalla completa).

## A mano, en Konsole

```sh
tar -xJf GatchaForce-*-Linux-x64.tar.xz && cd gatcha-force
./check-system.sh        # tiene que acabar en "Todo carga"
time ./gatcha-force --prepare "--game=<tu ISO>" --data ~/gatcha-data
./gatcha-force --data ~/gatcha-data
```

Otra ejecución de `--prepare` responde que ya estaba preparado (hasta la 0.2.0, `Already built`).

## Qué mirar

- El vídeo del opening: si suena seguido y sin tirones.
- Un combate con **Select + R1** (datos en pantalla): FPS y peor fotograma.
- Guardar, cerrar, volver a abrir y cargar.
- Los tirones la primera vez que sale cada efecto son conocidos (#12); los que se repiten, no.

## Qué mandar

De la carpeta de datos (`{data}` en RecompLauncher):

| Fichero | Qué es |
|---|---|
| `logs/FECHA_HORA/fallo.log` | Informe, si el juego se ha cerrado solo |
| `logs/FECHA_HORA/juego.log` | Salida de la sesión. Se guardan las 20 últimas |
| `logs/FECHA_HORA/rendimiento.csv` | Rendimiento, una línea por segundo |

Hasta la 0.3.0: `fallos/`, `logs/juego.log` y `registros/`.

Las partidas están en `user/GC/USA/Card A`, un `.gci` por partida.
