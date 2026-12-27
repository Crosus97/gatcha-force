# Prueba de una release en la Steam Deck

Para la 0.1.0 (alfa) y siguientes, con el runtime nativo. Deja la Deck enchufada: `prepare` compila el juego.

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

Otra ejecución de `--prepare` responde `Already built`.

## Qué mirar

- El vídeo del opening: si suena seguido y sin tirones.
- Un combate con **Select + R1** (datos en pantalla): FPS y peor fotograma.
- Guardar, cerrar, volver a abrir y cargar.
- Los tirones la primera vez que sale cada efecto son conocidos (#12); los que se repiten, no.

## Qué mandar

De la carpeta de datos (`{data}` en RecompLauncher):

| Fichero | Qué es |
|---|---|
| `fallos/fallo-FECHA.txt` | Informe, si el juego se ha cerrado solo |
| `logs/juego.log`, `logs/juego-anterior.log` | Salida de las dos últimas sesiones |
| `registros/registro-FECHA.csv` | Rendimiento, una línea por segundo |

Las partidas están en `user/GC/USA/Card A`, un `.gci` por partida.
