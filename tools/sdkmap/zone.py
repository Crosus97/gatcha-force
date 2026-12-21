# Todo lo que sirve de prueba para las funciones de un rango del DOL, en una línea por función
# (docs/RUNTIME-NATIVO.md, sección 17.3).
#
# Uso: python3 tools/sdkmap/zone.py <main.dol> <align.json> <desde hex> <hasta hex> [<nombres.txt>]
#   align.json: la salida de align.py. nombres.txt (opcional): líneas "DIRECCIÓN nombre" con las
#   funciones ya identificadas por otras pruebas; tienen prioridad sobre align.json.
#   → por función: dirección, tamaño, nombre (A = align.py, ¹ = tamaño no idéntico, N = nombres),
#     registros de hardware (hwregs.py), cadenas (lis/addi u ori, y relativas a r13 y r2) y
#     llamadas `bl` con el nombre del destino si se conoce.
import json, sys, bisect
from funcs import functions, load_dol
from hwregs import hwregs, sda_bases, s16

dol, alignf, lo, hi = sys.argv[1], sys.argv[2], int(sys.argv[3], 16), int(sys.argv[4], 16)
secs = load_dol(dol)
fs, text = functions(dol, fine=True)
size = dict(fs)
hw, _, _ = hwregs(dol)
r13, r2 = sda_bases(text)
names = {}
for e in json.load(open(alignf)):
    names[int(e['gf'], 16)] = e['name'] + ('' if e['how'] in ('idéntica', 'igual') else '¹') + ' [A]'
if len(sys.argv) > 5:
    for line in open(sys.argv[5]):
        p = line.split()
        if len(p) >= 2 and not line.startswith('#'): names[int(p[0], 16)] = p[1] + ' [N]'

def rd(addr, n):
    for a, b, t in secs:
        if a <= addr < a + len(b): return b[addr-a:addr-a+n]
    return b''

def cstr(addr):
    s = rd(addr, 120).split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 4 and all(32 <= c < 127 or c in (9, 10) for c in s) else None

for f, sz in fs:
    if not lo <= f < hi: continue
    val = {13: r13, 2: r2}; strs = []; calls = []
    for a in range(f, f + sz, 4):
        w = text.get(a)
        if w is None: break
        op = w >> 26; rd_ = (w >> 21) & 31; ra = (w >> 16) & 31; imm = w & 0xFFFF
        v = None
        if op == 15 and ra == 0: val[rd_] = imm << 16; continue
        if op == 14 and ra in val: v = (val[ra] + s16(imm)) & 0xFFFFFFFF; val[rd_] = v
        elif op == 24 and rd_ in val: v = val[rd_] | imm; val[ra] = v
        elif op == 18 and (w & 3) == 1:
            li = w & 0x03FFFFFC
            if li & 0x02000000: li -= 0x04000000
            t = (a + li) & 0xFFFFFFFF
            calls.append(names.get(t, '%08X' % t).replace(' [A]', '').replace(' [N]', ''))
            continue
        if v is not None:
            s = cstr(v)
            if s: strs.append(s.replace('\n', '\\n').replace('\t', ' ')[:90])
    regs = ' '.join(sorted({r if r.startswith('SPR') else r for r, _ in hw.get(f, ())}))
    print('%08X %5d %-34s | %s | %s | %s' % (
        f, sz, names.get(f, ''), regs, ' || '.join(dict.fromkeys(strs)),
        ' '.join(dict.fromkeys(calls))))
