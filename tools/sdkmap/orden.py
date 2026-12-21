# Prueba de orden por bloques (docs/RUNTIME-NATIVO.md, sección 17.3, prueba 1): alinea las
# funciones de Melee entre dos nombres (GALE01_symbols.txt: solo nombre, dirección y tamaño)
# con las del DOL de Gotcha Force en un rango, por parecido de tamaño, conservando el orden.
#
# Uso: python3 tools/sdkmap/orden.py <main.dol> <GALE01_symbols.txt> <primera> <última> <desde hex> <hasta hex>
#   → una línea por pareja: nombre y tamaño en Melee, dirección y tamaño en Gotcha Force, y
#     "=" (tamaño idéntico), "¹" (difiere menos del 25 %) o vacío (no cuenta como prueba).
#
# A diferencia de align.py, no busca anclas en todo el DOL: el bloque lo acota quien lo usa, entre
# funciones ya confirmadas, y tolera funciones que faltan en uno de los dos lados (el enlazador
# quita las que no se usan). Las funciones se cortan con funcs.functions(fine=True).
import re, sys
from funcs import functions

LINE = re.compile(r"^(\S+)\s*=\s*(\S+?):0x([0-9A-Fa-f]+);\s*//\s*(.*)$")

def melee_functions(symf):
    mel = []
    for l in open(symf):
        m = LINE.match(l.strip())
        if not m: continue
        name, sec, addr, attrs = m.groups()
        at = dict(a.split(':', 1) for a in attrs.split() if ':' in a)
        if at.get('type') == 'function' and sec in ('.text', '.init'):
            mel.append((int(addr, 16), int(at.get('size', '0'), 16), name))
    mel.sort()
    return mel

def nw(A, B, gap=-0.4):
    n, m = len(A), len(B)
    S = [[0.0] * (m + 1) for _ in range(n + 1)]; P = [[0] * (m + 1) for _ in range(n + 1)]
    for x in range(1, n + 1): S[x][0] = gap * x; P[x][0] = 1
    for y in range(1, m + 1): S[0][y] = gap * y; P[0][y] = 2
    for x in range(1, n + 1):
        for y in range(1, m + 1):
            a, b = A[x-1], B[y-1]; r = min(a, b) / max(a, b) if max(a, b) else 1.0
            sc = 1.2 if a == b else (r - 0.5) * 2
            S[x][y], P[x][y] = max((S[x-1][y-1] + sc, 0), (S[x-1][y] + gap, 1), (S[x][y-1] + gap, 2))
    out = []; x, y = n, m
    while x > 0 or y > 0:
        p = P[x][y]
        if p == 0: out.append((x-1, y-1)); x -= 1; y -= 1
        elif p == 1: out.append((x-1, None)); x -= 1
        else: out.append((None, y-1)); y -= 1
    return out[::-1]

def block(mel, fs, first, last, lo, hi):
    names = [n for _, _, n in mel]
    M = mel[names.index(first):names.index(last) + 1]
    G = [(a, s) for a, s in fs if lo <= a < hi]
    res = []
    for x, y in nw([s for _, s, _ in M], [s for _, s in G]):
        if x is None or y is None:
            res.append((M[x] if x is not None else None, G[y] if y is not None else None, ''))
            continue
        ms, gs = M[x][1], G[y][1]
        r = min(ms, gs) / max(ms, gs) if max(ms, gs) else 1.0
        res.append((M[x], G[y], '=' if ms == gs else ('¹' if r >= 0.75 else '')))
    return res

if __name__ == '__main__':
    dol, symf, first, last, lo, hi = sys.argv[1:7]
    fs, _ = functions(dol, fine=True)
    for m, g, how in block(melee_functions(symf), fs, first, last, int(lo, 16), int(hi, 16)):
        ml = '%-32s %5d' % (m[2], m[1]) if m else ' ' * 38
        gl = '%08X %5d' % g if g else ''
        print('%s | %-14s %s' % (ml, gl, how))
