#!/usr/bin/env python3
"""Compara las lecturas de disco del runtime con las de ModernGekko (misma demo, misma semilla).

Uso: lecturas.py <run.log de tools/axprueba/prueba.sh> <salida de gatcha-runtime>

Cada lectura es (fichero, desplazamiento, bytes, dirección). Compara la secuencia de cada fichero y
el orden global, hasta la última lectura del mando que tienen las dos ejecuciones.
"""
import collections
import re
import sys

L = re.compile(r'^\[dvd\] (\S+) \+0x([0-9A-F]+), (\d+) bytes a ([0-9A-F]{8}) \(lectura (\d+) del mando\)')


def lee(path):
    out = []
    for l in open(path, encoding='utf-8', errors='replace'):
        m = L.match(l)
        if m:
            out.append((m[1], int(m[2], 16), int(m[3]), m[4], int(m[5])))
    return out


def main():
    ref, our = lee(sys.argv[1]), lee(sys.argv[2])
    if not ref or not our:
        raise SystemExit('sin lecturas en uno de los registros')
    print('ModernGekko: %d lecturas (hasta la lectura %d del mando); runtime: %d (hasta la %d)' % (
        len(ref), ref[-1][4], len(our), our[-1][4]))
    mal = 0
    por = [collections.defaultdict(list) for _ in range(2)]
    for d, lst in zip(por, (ref, our)):
        for r in lst:
            d[r[0]].append(r)
    for f in sorted(set(por[0]) | set(por[1])):
        a, b = por[0][f], por[1][f]
        n = min(len(a), len(b))
        dif = next((i for i in range(n) if a[i][:4] != b[i][:4]), None)
        salto = max((abs(x[4] - y[4]) for x, y in zip(a, b)), default=0)
        # Lo que sobra en una solo vale si cae después del final de la otra.
        resto = [r for r in (a if len(a) > n else b)[n:]]
        # Las pantallas pueden ir desfasadas (el runtime pregunta por la tarjeta): se descuenta el
        # desfase de la última lectura común.
        d = b[n - 1][4] - a[n - 1][4] if n else 0
        fin = our[-1][4] - d if len(a) > n else ref[-1][4] + d
        falta = [r for r in resto if r[4] < fin - 30]
        ok = dif is None and not falta
        mal += not ok
        print('%-22s %4d y %4d  %s  (desfase máximo %d lecturas del mando)' % (
            f, len(a), len(b), 'iguales' if ok else 'DISTINTAS', salto))
        if dif is not None:
            print('    la %d: %s frente a %s' % (dif + 1, a[dif], b[dif]))
        if falta:
            print('    faltan %d desde %s' % (len(falta), falta[0]))
    n = min(len(ref), len(our))
    print('orden global: %d de %d en la misma posición' % (sum(x[:4] == y[:4] for x, y in zip(ref, our)), n))
    return mal != 0


if __name__ == '__main__':
    sys.exit(main())
