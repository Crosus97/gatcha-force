# Librerías de CRI en el DOL (docs/ANALISIS.md, "Vídeos Sofdec").
#
# Uso: python3 tools/sdkmap/cri.py <main.dol> [versiones | funcs <desde hex> <hasta hex>]
#
# versiones (por defecto): cada cadena con "Ver." de las secciones de datos y quién la
#   referencia: funciones que la cargan con lis/addi (u ori) y punteros a ella en datos.
#   Las de CRI ("CRI MPV/GC Ver.1.840 ...") marcan dónde está cada librería.
# funcs: cada función del rango con su tamaño y las cadenas que carga con lis/addi.
#   Ojo: muchas funciones de CRI cargan sus cadenas de otra forma y salen sin ninguna.
import bisect
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from funcs import functions, load_dol

dol = sys.argv[1]
mode = sys.argv[2] if len(sys.argv) > 2 else 'versiones'
fs, text = functions(dol)
secs = load_dol(dol)


def rd(addr, n):
    for a, b, t in secs:
        if a <= addr < a + len(b):
            return b[addr - a:addr - a + n]
    return b''


def cstr(addr):
    s = rd(addr, 100).split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 3 and all(32 <= c < 127 for c in s) else None


def loads(f, sz):
    """Direcciones que la función forma con lis + addi/ori."""
    hi = {}
    for a in range(f, f + sz, 4):
        w = text[a]
        op = w >> 26
        r = (w >> 21) & 31
        ra = (w >> 16) & 31
        imm = w & 0xFFFF
        if op == 15 and ra == 0:
            hi[r] = imm << 16
        elif op in (14, 24) and ra in hi:
            yield (hi[ra] + (imm - 0x10000 if (op == 14 and imm & 0x8000) else imm)) & 0xFFFFFFFF


if mode == 'versiones':
    found = set()
    for a, b, t in secs:
        if t:
            continue
        i = b.find(b'Ver.')
        while i != -1:
            s = b.rfind(b'\0', 0, i) + 1
            e = b.find(b'\0', i)
            found.add((a + s, b[s:e].decode('latin1').strip()))
            i = b.find(b'Ver.', e)
    refs = {x: [] for x, _ in found}
    for f, sz in fs:
        for v in loads(f, sz):
            if v in refs:
                refs[v].append('código %08X' % f)
    for a, b, t in secs:
        if t:
            continue
        for i in range(0, len(b) - 3, 4):
            v = struct.unpack('>I', b[i:i + 4])[0]
            if v in refs:
                refs[v].append('puntero en %08X' % (a + i))
    for x, s in sorted(found):
        print('%08X  %-55s %s' % (x, s[:55], ', '.join(refs[x])))
elif mode == 'funcs':
    lo, hi_ = int(sys.argv[3], 16), int(sys.argv[4], 16)
    starts = [a for a, _ in fs]
    for f, sz in fs[bisect.bisect_left(starts, lo):]:
        if f >= hi_:
            break
        strs = [s for s in (cstr(v) for v in loads(f, sz)) if s]
        print('%08X %6d %s' % (f, sz, ' | '.join(strs)[:160]))
