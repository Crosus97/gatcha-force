# Contexto para Claude Code

Gatcha Force es el nombre del proyecto: port no oficial de Gotcha Force (GameCube, `GG4E08`) a Linux x86_64 (Steam Deck) y Windows
mediante recompilación estática: DolRecomp genera C a partir de `main.dol` y ModernGekko
es el runtime (núcleo derivado de Dolphin).

## Reglas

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
