# Inicios de función en un DOL sin símbolos (docs/RUNTIME-NATIVO.md, sección 2.1, paso 1):
# destinos de `bl`, punteros a código con prólogo `stwu r1` en las secciones de datos y
# prólogos justo después de un `blr`. El tamaño de cada función es la distancia al siguiente
# inicio.
#
# Uso: python3 tools/sdkmap/funcs.py <main.dol>   → número de funciones (11661 en GG4E08)
import struct, sys
def load_dol(p):
    d = open(p,'rb').read()
    offs = struct.unpack('>18I', d[0:72]); addrs = struct.unpack('>18I', d[72:144]); sizes = struct.unpack('>18I', d[144:216])
    secs = [(addrs[i], d[offs[i]:offs[i]+sizes[i]], i<7) for i in range(18) if sizes[i]]
    return secs
def words(secs):
    for a, b, text in secs:
        if text:
            for i in range(0, len(b), 4):
                yield a+i, struct.unpack('>I', b[i:i+4])[0]
def functions(path, fine=False):
    # fine=True (lo usan hwregs.py y zone.py; align.py no, para que su salida no cambie) corta
    # también tras un `blr` si lo siguiente es `mflr r0` o una dirección que el código carga con
    # lis/addi (manejadores instalados por puntero, como __OSDispatchInterrupt).
    secs = load_dol(path)
    text = dict(words(secs))
    starts = set()
    for a, w in text.items():
        if (w >> 26) == 18 and (w & 3) == 1:  # bl
            li = w & 0x03FFFFFC
            if li & 0x02000000: li -= 0x04000000
            t = (a + li) & 0xFFFFFFFF
            if t in text: starts.add(t)
    # pointer-referenced functions in data sections (vtables, callbacks)
    for a, b, t in secs:
        if not t:
            for i in range(0, len(b)-3, 4):
                v = struct.unpack('>I', b[i:i+4])[0]
                if v in text and (text[v] >> 16) == 0x9421: starts.add(v)  # stwu r1
    # prologue after blr
    prev = None
    for a in sorted(text):
        if prev is not None and text[prev] == 0x4E800020 and (text[a] >> 16) == 0x9421: starts.add(a)
        prev = a
    if fine:
        taken = set(); hi = {}
        for a in sorted(text):
            w = text[a]; op = w >> 26; rd = (w >> 21) & 31; ra = (w >> 16) & 31; imm = w & 0xFFFF
            if op == 15 and ra == 0: hi[rd] = imm << 16
            elif op in (14, 24) and ra in hi:
                v = (hi[ra] + ((imm - 0x10000) if (op == 14 and imm & 0x8000) else imm)) & 0xFFFFFFFF
                if v in text: taken.add(v)
        prev = None
        for a in sorted(text):
            if prev is not None and text[prev] == 0x4E800020 and (text[a] == 0x7C0802A6 or a in taken):
                starts.add(a)
            prev = a
    s = sorted(starts)
    ends = s[1:] + [max(text)+4]
    return [(x, e - x) for x, e in zip(s, ends)], text
if __name__ == '__main__':
    fs, _ = functions(sys.argv[1])
    print(len(fs))
