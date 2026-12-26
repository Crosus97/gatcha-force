# trazasdk: prueba dinámica del mapa del SDK

Herramienta de desarrollo para la prueba 5 (traza) de `docs/RUNTIME-NATIVO.md`, 17.3 y 17.9.
Es un mod de ModernGekko: se carga con `--mods`, solo anota llamadas y no cambia nada del juego
ni del submódulo `lib/ModernGekko` (usa sus cabeceras públicas, `include/moderngekko/mod_abi.h`).
No entra en ninguna release. Las trazas se quedan en `build/trazas/`, fuera del repo.

- `direcciones.txt`: direcciones que se trazan (el nombre es solo una etiqueta).
- `mod.c`: el mod (formato de la traza en su cabecera).
- `analiza.py`: comprueba la traza y escribe las pruebas que se cumplen.

## Uso (Linux o WSL, en el PC)

Hace falta ModernGekko compilado (`make moderngekko`), el módulo del juego (`make recompile`) y
los ficheros extraídos de la ISO del jugador (`make extract`).

```sh
cmake -S tools/trazasdk -B build/trazas/mod -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/trazas/mod

GATCHA_TRAZA=$PWD/build/trazas/traza.txt timeout 120 lib/ModernGekko/build/moderngekko-run \
    --game extracted/Gotcha-Force-USA --module "$(cat build/modules/GG4E08/active-module.txt)" \
    --user-dir build/trazas/user --graphics Null --audio "No Audio Output" \
    --mods build/trazas/mod/mods

{ head -2 tools/sdkmap/GG4E08-traza.txt
  python3 tools/trazasdk/analiza.py build/trazas/traza.txt "iso/Gotcha Force (USA).iso"; } \
    > build/trazas/GG4E08-traza.txt && mv build/trazas/GG4E08-traza.txt tools/sdkmap/
```

En 120 s el juego pasa la intro y llega al menú. Después se vuelve a generar
`docs/SDK-GG4E08.md` con `tools/sdkmap/confirma.py --md` y la lista de ganchos con
`tools/sdkmap/hooks.py`.

## Cosas que conviene saber

- En las direcciones con gancho, ModernGekko ejecuta el trozo de código en modo de respaldo
  (intérprete o JIT de Dolphin), y puede volver a pasar por la misma dirección dentro de una sola
  llamada. El mod solo cuenta la primera vez (misma pila y misma vuelta).
- El JIT puede seguir un `bl` sin pasar por el gancho: que una dirección no aparezca no prueba que
  no se llame.
- Las internas de AX se reconocen por las llamadas que hacen a funciones confirmadas (la dirección de
  vuelta cae dentro de ellas), y sus frecuencias se miden contra los retrazados, no con el reloj del PC.
- ModernGekko monta el disco desde `extracted/` con su propia disposición: `DVDFileInfo.startAddr`
  no es el desplazamiento de la ISO. `analiza.py` compara los datos leídos con el fichero que se
  abrió con ese `startAddr`.
