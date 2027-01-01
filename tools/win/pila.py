#!/usr/bin/env python3
"""Dice la función y la línea de cada punto de la pila de un informe de fallo de Windows (logs/FECHA_HORA/fallo.log).

Uso: python tools/win/pila.py <fallo.log> <simbolos> [--llvm CARPETA]
  <simbolos>  el .zip de dist/simbolos de esa misma versión, o la carpeta con los programas sin recortar
  --llvm      llvm-mingw/bin (por defecto, build/win-deps/llvm-mingw/bin)

Los símbolos los guarda tools/win/release.py. No se publican: llevan rutas del PC que compila.
"""
import argparse, re, subprocess, sys, tempfile, zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def main():
    sys.stdout.reconfigure(encoding="utf8")
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("informe", type=Path)
    p.add_argument("simbolos", type=Path)
    p.add_argument("--llvm", type=Path, default=REPO / "build/win-deps/llvm-mingw/bin")
    a = p.parse_args()
    texto = a.informe.read_text(encoding="utf8", errors="replace")
    version = texto.splitlines()[0]
    with tempfile.TemporaryDirectory() as tmp:
        carpeta = a.simbolos
        if carpeta.is_file():
            with zipfile.ZipFile(carpeta) as z:
                z.extractall(tmp)
            carpeta = Path(tmp)
        print(version)
        if (v := carpeta / "version.txt").exists():
            de = v.read_text(encoding="utf8").strip()
            if de not in version:
                print(f"OJO: los símbolos son de «{de}»: lo que sale abajo no vale")
        pila = texto.split("== Pila del programa", 1)
        if len(pila) < 2:
            sys.exit("El informe no lleva pila")
        for n, sitio in re.findall(r"(?m)^#(\d+) (\S.*?)\r?$", pila[1].split("\n== ", 1)[0]):
            m = re.fullmatch(r"(.+)\+0x([0-9A-F]+)", sitio)
            fichero = carpeta / m[1] if m else None
            if not fichero or not fichero.exists():
                print(f"#{n} {sitio}")
                continue
            # Salvo en el primero, la dirección es la de vuelta: la llamada está justo antes.
            donde = int(m[2], 16) - (n != "00")
            r = subprocess.run([str(a.llvm / "llvm-symbolizer"), f"--obj={fichero}", "--relative-address", "--inlines", "--basenames",
                                "--pretty-print", hex(donde)], capture_output=True, text=True, encoding="utf8", check=True)
            print(f"#{n} {m[1]}: " + r.stdout.strip().replace("\n", "\n     "))


if __name__ == "__main__":
    main()
