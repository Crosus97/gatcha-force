# Contexto para Claude Code

Gatcha Force es el nombre del proyecto: port nativo no oficial de Gotcha Force (GameCube,
`GG4E08`) a Linux x86_64 (Steam Deck) y Windows.

Objetivo: un **port nativo**, no recompilación más emulación.
- El código del juego se traduce con DolRecomp (C generado a partir de `main.dol`).
- Las funciones del SDK que hablan con el hardware (OS, DVD, PAD/SI, CARD, AI/DSP/AX, VI…) se
  reimplementan en nativo.
- Renderizador propio que traduce las órdenes GX a Vulkan/D3D12 (diseño en `docs/RUNTIME-NATIVO.md`).
- Mezclador de audio nativo.
- Sin emulación de hardware ni CoreTiming.

ModernGekko (núcleo de Dolphin con GPU, DSP, reloj e interrupciones emulados) es un andamio
temporal: sirve de referencia y para seguir probando durante la transición, y se retirará.
El runtime nativo se desarrolla en Windows y se valida en la Steam Deck; tiene que compilar en
los dos desde el principio.

## Reglas

- **Regla indiscutible: todo se tiene que poder hacer solo con la ISO de Gotcha Force del jugador.**
  El juego, sus datos y cualquier mejora (panorámico, interfaz, texturas, audio) se generan en la
  máquina del jugador a partir de su propia ISO `GG4E08`. No se depende de ningún otro dato de
  juego: ni BIOS o IPL de GameCube, ni ficheros de otros juegos o versiones, ni packs de texturas,
  audio o vídeo de terceros, ni nada descargado que derive del juego. Lo único que se puede
  descargar o incluir en la release son herramientas propias o de terceros con licencia libre, y
  recursos con licencia libre que no deriven de ningún juego ni de la consola (por ejemplo, una
  tipografía libre), con su licencia en la release. Todo lo que salga del juego se sigue
  generando solo a partir de la ISO del jugador.
  Una función que no se pueda construir a partir de la ISO no entra en el proyecto.

- El proyecto se llama Gatcha Force. El juego original se sigue llamando Gotcha Force
  en la documentación técnica (ID de disco, análisis).

- Nunca añadir al repo datos del juego: ISO, DOL, AFS, audio, texturas,
  ni código C generado a partir del DOL. `.gitignore` ya los excluye.
- El ISO va en `iso/`. Su hash de referencia está en `tools/verify-iso.sh`.
- `lib/DolRecomp` y `lib/ModernGekko` son submódulos de terceros. El código propio del
  port va fuera de `lib/`, y los cambios a upstream se documentan como parches.
- Responder en español.
- Cero inventos: cualquier afirmación sobre el binario debe salir de una prueba reproducible
  (comando y salida) o de una fuente citada.

## Documentos

- `docs/ANALISIS.md`: hechos verificados del disco y del ejecutable.
- `docs/ROADMAP.md`: fases y estado. Actualizarlo al cerrar tareas.
- `docs/HISTORIAL.md`: fases y estado anteriores a la 0.1.2, con las versiones sobre ModernGekko.
- `docs/RUNTIME-NATIVO.md`: diseño del runtime nativo (camino principal del proyecto).
- `docs/PLANTILLA-ModernGekko.md`: README original de la plantilla (dependencias, targets).
