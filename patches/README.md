# Parches sobre los submódulos

`lib/ModernGekko` y `lib/DolRecomp` son de terceros. Los cambios que necesita Gatcha Force
van aquí como parches, y `make moderngekko` los aplica sobre el submódulo antes de compilar
(si ya están aplicados, no hace nada; si no encajan, falla).

| Parche | Qué cambia | Por qué |
|---|---|---|
| `ModernGekko/0001-exit-hotkey.patch` | `src/runtime/dolphin_runtime.cpp`: un hilo lee el atajo `General/Exit` de `Hotkeys.ini` y para el juego cuando lleva 1 s pulsado, con la misma compuerta de foco que la entrada del juego. | Los `Platform` de NoGUI solo atienden el teclado: sin esto, con el mando no se puede salir (issue #5). Candidato a proponer upstream. |

Para rehacer un parche: cambia el submódulo y luego
`git -C lib/ModernGekko diff -- <fichero> > patches/ModernGekko/<nombre>.patch`.
