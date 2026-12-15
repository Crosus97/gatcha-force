# Uso: python3 tools/sdkmap/align.py <main.dol> <GALE01_symbols.txt> <salida.json>
#
# GALE01_symbols.txt es el symbols.txt de la decompilación de Melee (en Melee Unlocked:
# port/recomp/GALE01_symbols.txt). Solo se usa en desarrollo y no entra en el repo
# (docs/RUNTIME-NATIVO.md, sección 15, decisión 4). Imprime "<anclas> <emparejadas>"
# (253 438 en GG4E08) y escribe la lista: nombre, dirección y tamaño en Melee y en Gotcha Force,
# y cómo se emparejó. Método: docs/RUNTIME-NATIVO.md, sección 2.1.
#
# Localiza funciones del SDK y de HSD de Melee (GALE01_symbols.txt: nombre, dirección y tamaño)
# en el DOL de Gotcha Force. Sin bytes de Melee: solo tamaños y orden de enlace.
import re, sys, json
from funcs import functions
dol, symf, outf = sys.argv[1:4]
LINE = re.compile(r"^(\S+)\s*=\s*(\S+?):0x([0-9A-Fa-f]+);\s*//\s*(.*)$")
mel = []
for line in open(symf, encoding='utf-8', errors='replace'):
    m = LINE.match(line.strip())
    if not m: continue
    name, sec, addr, attrs = m.groups()
    attr = dict(a.split(':',1) for a in attrs.split() if ':' in a)
    if attr.get('type') == 'function' and sec in ('.text','.init'):
        mel.append((int(addr,16), int(attr.get('size','0'),16), name))
mel.sort()
mel = [x for x in mel if x[0] >= 0x80322000]      # runtime, SDK, HSD, MSL, TRK de Melee
gf, text = functions(dol)
gsz = [s for _, s in gf]; msz = [s for _, s, _ in mel]
# 1) anclas: rachas >= 3 de tamaños idénticos, únicas en GF y con >= 400 bytes
K = 3; idx = {}
for i in range(len(gsz)-K+1): idx.setdefault(tuple(gsz[i:i+K]), []).append(i)
def runlen(j, i):
    n = 0
    while j+n < len(msz) and i+n < len(gsz) and msz[j+n] == gsz[i+n]: n += 1
    return n
anch = {}
j = 0
while j < len(msz)-K+1:
    hits = idx.get(tuple(msz[j:j+K]), [])
    runs = sorted(((runlen(j, i), i) for i in hits), reverse=True)
    if runs and sum(msz[j:j+runs[0][0]]) >= 400 and (len(runs) == 1 or runs[1][0] < 3):
        n, i = runs[0]
        for t in range(n): anch[j+t] = i+t
        j += n; continue
    j += 1
# 2) alineamiento entre anclas consecutivas que conservan el orden (mismo bloque de biblioteca)
def nw(A, B):
    # A, B: listas de tamaños; puntuación por parecido de tamaño, huecos permitidos
    n, m = len(A), len(B)
    G = -0.6
    S = [[0.0]*(m+1) for _ in range(n+1)]; P = [[0]*(m+1) for _ in range(n+1)]
    for x in range(1, n+1): S[x][0] = G*x; P[x][0] = 1
    for y in range(1, m+1): S[0][y] = G*y; P[0][y] = 2
    for x in range(1, n+1):
        for y in range(1, m+1):
            a, b = A[x-1], B[y-1]
            r = min(a, b) / max(a, b)
            sc = 1.0 if a == b else (r - 0.75) * 2   # >0 si difieren menos del 25 %
            opts = ((S[x-1][y-1] + sc, 0), (S[x-1][y] + G, 1), (S[x][y-1] + G, 2))
            S[x][y], P[x][y] = max(opts)
    pairs = []; x, y = n, m
    while x > 0 or y > 0:
        p = P[x][y]
        if p == 0: pairs.append((x-1, y-1)); x -= 1; y -= 1
        elif p == 1: x -= 1
        else: y -= 1
    return pairs[::-1]
res = {j: (anch[j], 'idéntica') for j in anch}
ks = sorted(anch)
for a, b in zip(ks, ks[1:]):
    da, db = b - a, anch[b] - anch[a]
    if da <= 1 or db <= 0 or da > 80 or db > 80 or abs(da - db) > max(4, da // 3): continue
    A = msz[a+1:b]; B = gsz[anch[a]+1:anch[b]]
    for x, y in nw(A, B):
        r = min(A[x], B[y]) / max(A[x], B[y])
        if r >= 0.75: res[a+1+x] = (anch[a]+1+y, 'igual' if A[x] == B[y] else 'orden+tamaño')
out = [{'name': mel[j][2], 'melee': '%08X' % mel[j][0], 'msize': mel[j][1],
        'gf': '%08X' % gf[i][0], 'gsize': gf[i][1], 'how': how} for j, (i, how) in sorted(res.items())]
json.dump(out, open(outf, 'w'), indent=0, ensure_ascii=False)
print(len(anch), len(out))
