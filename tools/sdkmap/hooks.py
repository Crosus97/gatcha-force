#!/usr/bin/env python3
"""Lista de puntos de entrada del runtime nativo (runtime/sdk/GG4E08-hooks.txt).

Lee la tabla de docs/SDK-GG4E08.md (la que genera confirma.py --md) y escribe una línea por
función en estado C (dos pruebas en la misma dirección): `DIRECCIÓN NOMBRE PASO`.
Las de estado 1, N o X no entran (regla de docs/RUNTIME-NATIVO.md, 17.3).

Además añade las sustituciones fuera del SDK aprobadas una a una en 17.2 (APROBADAS).

Uso: python3 tools/sdkmap/hooks.py docs/SDK-GG4E08.md > runtime/sdk/GG4E08-hooks.txt
"""
import re
import sys

# Funciones de fuera del SDK aprobadas en docs/RUNTIME-NATIVO.md, 17.2: accesos a registros de la CPU y pantalla.
APROBADAS = [
    ("802A9654", "OSGetTime_CRI", 4,
     "copia de OSGetTime dentro de CRI; se sustituye por el OSGetTime nativo (aprobado el 21-12-2026)"),
    ("801AF0F4", "CardWindowOptions", 10, "opciones de los avisos de la tarjeta (docs/MENU-AJUSTES.md, fase 1)"),
    ("801B2080", "CardWindowCreate", 10, "ventana de los avisos de la tarjeta (docs/MENU-AJUSTES.md, fase 1)"),
    ("801B27A0", "CardWindowReady", 10, "si esa ventana ya se ha abierto (docs/MENU-AJUSTES.md, fase 1)"),
    ("800FF618", "OptionStep", 10, "menú de OPTION, sustituido por el nuestro (docs/MENU-AJUSTES.md, fase 2)"),
]

FILA = re.compile(r"^\|\s*(\d+)\s*\|\s*`([^`]+)`\s*\|\s*([0-9A-F]{8})\s*\|\s*(C|1|N|X)\s*\|")


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    filas = []
    for linea in open(sys.argv[1], encoding="utf-8"):
        m = FILA.match(linea)
        if m and m.group(4) == "C":
            filas.append((m.group(3), m.group(2), int(m.group(1)), None))
    for addr, name, paso, motivo in APROBADAS:
        filas.append((addr, name, paso, motivo))
    direcciones = [f[0] for f in filas]
    if len(set(direcciones)) != len(direcciones):
        raise SystemExit("dirección repetida en la lista de ganchos")
    print("# Puntos de entrada del runtime nativo para GG4E08 (docs/RUNTIME-NATIVO.md, 17).")
    print("# Generado por tools/sdkmap/hooks.py desde docs/SDK-GG4E08.md: solo estado C,")
    print("# más las sustituciones aprobadas en 17.2. No editar a mano.")
    print("# DIRECCIÓN NOMBRE PASO")
    for addr, name, paso, motivo in sorted(filas):
        print(f"{addr} {name} {paso}" + (f"  # {motivo}" if motivo else ""))


if __name__ == "__main__":
    main()
