#!/bin/bash
# Prueba del menú de texturas HD (docs/TEXTURAS-HD.md, fase 4): la versión de desarrollo con sus propios datos.
# No usa la instalación del jugador ni sus partidas.
cd "$HOME/gatcha-force-dev/hd4" || exit 1
RECOMPLAUNCHER_MODE=bigpicture exec gatcha-force/gatcha-force --data "$PWD/data"
