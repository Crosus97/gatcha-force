# SPDX-License-Identifier: GPL-2.0-or-later
# checksum() está adaptada de Dolphin: Source/Core/Core/PowerPC/SignatureDB/SignatureDB.cpp, ComputeCodeChecksum.
# Copyright 2008 Dolphin Emulator Project
#
# Firmas de Dolphin: busca las funciones del DOL en la base de firmas de Dolphin (totaldb.dsy),
# como hace su "Apply signature file" (docs/RUNTIME-NATIVO.md, sección 17.3, prueba 4).
#
# Uso: python3 tools/sdkmap/sigdb.py <main.dol> <totaldb.dsy> [<desde hex> <hasta hex>]
#   totaldb.dsy está en lib/ModernGekko/vendor/dolphin/Data/Sys/ (Dolphin, GPL-2.0-or-later).
#   Es una herramienta de desarrollo: ni la base ni su salida van en una release.
#   → por función con firma conocida: dirección, tamaño en el DOL, nombre y tamaño en la base.
#
# Formato y suma (Dolphin, Source/Core/Core/PowerPC/SignatureDB/): DSYSignatureDB.cpp lee
# u32 número de entradas y, por entrada, u32 suma, u32 tamaño y char nombre[128], en el orden de
# bytes de la máquina que lo escribió (little-endian). SignatureDB.cpp, ComputeCodeChecksum:
# por instrucción se queda con el opcode y algunos campos (no los operandos que cambian entre
# compilaciones) y hace sum = rotl(sum, 17) ^ (op | op2 | op3). Las funciones se cortan con
# funcs.functions(fine=True); una firma solo cuenta si coinciden la suma y el tamaño.
import struct, sys
from funcs import functions

def load_dsy(path):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 0)[0]
    db = {}
    for i in range(n):
        s, size = struct.unpack_from('<II', d, 4 + i * 136)
        name = d[4 + i * 136 + 8: 4 + i * 136 + 136].split(b'\0')[0].decode('latin1')
        db[s] = (name, size)
    return db

def checksum(text, start, size):
    s = 0
    for a in range(start, start + size, 4):
        w = text[a]
        op = w & 0xFC000000; aux = op >> 26; op2 = op3 = 0
        if aux == 4:
            op2 = w & 0x3F
            if op2 in (0, 8, 16, 21, 22): op3 = w & 0x7C0
        elif aux in (7, 8, 10, 11, 12, 13, 14, 15):
            op2 = w & 0x03FF0000
        elif aux in (19, 31, 63):
            op2 = w & 0x7FF
        elif aux == 59:
            op2 = w & 0x3F
            if op2 < 16: op3 = w & 0x7C0
        elif 32 <= aux < 56:
            op2 = w & 0x03FF0000
        s = ((s << 17) & 0xFFFE0000) | ((s >> 15) & 0x0001FFFF)
        s ^= op | op2 | op3
    return s

def matches(dol, dsy):
    fs, text = functions(dol, fine=True)
    db = load_dsy(dsy)
    out = {}
    for f, size in fs:
        if any(a not in text for a in range(f, f + size, 4)): continue
        hit = db.get(checksum(text, f, size))
        if hit and hit[1] == size: out[f] = (size, hit[0])
    return out

if __name__ == '__main__':
    lo = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0
    hi = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0xFFFFFFFF
    m = matches(sys.argv[1], sys.argv[2])
    for f in sorted(m):
        if lo <= f < hi: print('%08X %5d %s' % (f, m[f][0], m[f][1]))
