#!/bin/bash
# Prueba de las funciones del SDK sin reescribir (docs/RUNTIME-NATIVO.md, 17.40): la versión de desarrollo con sus propios datos.
# No usa la instalación del jugador ni sus partidas.
cd "$HOME/gatcha-force-dev/sdk040" || exit 1
RECOMPLAUNCHER_MODE=bigpicture exec gatcha-force/gatcha-force --data "$PWD/data"
