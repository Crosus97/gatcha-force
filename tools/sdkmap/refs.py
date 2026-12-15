# Cadenas que referencia cada función (pares lis/addi u ori) y sus `bl`, para identificar
# funciones del DOL sin símbolos.
#
# Uso: python3 tools/sdkmap/refs.py <main.dol> <dirección hex> [<dirección hex> ...]
import sys, struct, bisect
from funcs import functions, load_dol
dol = sys.argv[1]
fs, text = functions(dol)
secs = load_dol(dol)
def rd(addr, n):
    for a, b, t in secs:
        if a <= addr < a + len(b): return b[addr-a:addr-a+n]
    return b''
def cstr(addr):
    s = rd(addr, 80).split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 3 and all(32 <= c < 127 for c in s) else None
starts = [a for a, _ in fs]; size = dict(fs)
for arg in sys.argv[2:]:
    f = int(arg, 16); end = f + size.get(f, 0)
    hi = {}; out = []
    for a in range(f, end, 4):
        w = text[a]; op = w >> 26; rd_ = (w >> 21) & 31; ra = (w >> 16) & 31; imm = w & 0xFFFF
        if op == 15 and ra == 0: hi[rd_] = imm << 16
        elif op in (14, 24) and ra in hi:
            v = (hi[ra] + (imm - 0x10000 if (op == 14 and imm & 0x8000) else imm)) & 0xFFFFFFFF
            s = cstr(v)
            if s: out.append(s)
        elif op == 18 and (w & 3) == 1:
            li = w & 0x03FFFFFC
            if li & 0x02000000: li -= 0x04000000
            out.append('bl %08X' % ((a + li) & 0xFFFFFFFF))
    print('== %08X (%d bytes)' % (f, size.get(f, 0)))
    for s in out: print('  ', s)
