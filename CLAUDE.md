# Contexto para Claude Code

Gatcha Force es el nombre del proyecto: port no oficial de Gotcha Force (GameCube, `GG4E08`) a Linux x86_64 (Steam Deck) y Windows
mediante recompilación estática: DolRecomp genera C a partir de `main.dol` y ModernGekko
es el runtime (núcleo derivado de Dolphin).

## Reglas

- **Regla indiscutible: todo se tiene que poder hacer solo con la ISO de Gotcha Force del jugador.**
  El juego, sus datos y cualquier mejora (panorámico, interfaz, texturas, audio) se generan en la
  máquina del jugador a partir de su propia ISO `GG4E08`. No se depende de ningún otro dato de
  juego: ni BIOS o IPL de GameCube, ni ficheros de otros juegos o versiones, ni packs de texturas,
  audio o vídeo de terceros, ni nada descargado que derive del juego. Lo único que se puede
  descargar o incluir en la release son herramientas propias o de terceros con licencia libre.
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
- `docs/PLANTILLA-ModernGekko.md`: README original de la plantilla (dependencias, targets).
