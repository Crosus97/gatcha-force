# Registros de hardware que toca cada función del DOL (segunda prueba para localizar funciones
# del SDK: docs/RUNTIME-NATIVO.md, sección 17.3).
#
# Uso: python3 tools/sdkmap/hwregs.py <main.dol> [<desde hex> <hasta hex>]
#   → una línea por función que toca hardware: dirección, tamaño, accesos "registro:instrucción".
#   Las funciones se cortan con funcs.functions(fine=True).
#
# Método (heurístico, sin flujo de control: recorre cada función en línea recta):
# - una base de hardware es un valor 0xCC00xxxx (registros), 0xCC008000 (FIFO de GX) o
#   0xC800xxxx (EFB) en un registro de la CPU, cargado con lis/addi/ori;
# - también sigue los punteros globales a registros en .sdata/.sbss (como __VIRegs o los que
#   guarda GXInit): una palabra de datos inicializada con una base, o un `stw` con base a una
#   dirección relativa a r13, convierte esa dirección en puntero de hardware, y un `lwz` desde
#   ella da la base. Se itera hasta que no aparecen punteros nuevos;
# - un acceso es una carga o un almacenamiento de forma D con base de hardware.
# - también los registros especiales: mfspr, mftb y mtspr dan "SPR<n>" con el número de la
#   arquitectura (DEC = 22, TBL/TBU = 268/269, HID2 = 920, WPAR = 921, DMAU/DMAL = 922/923:
#   lib/ModernGekko/vendor/dolphin/Source/Core/Core/PowerPC/Gekko.h).
# r13 se lee de __start (lis/ori r13). No ve accesos indexados (forma X) ni bases pasadas entre
# funciones como argumento: es una prueba positiva, no una lista completa.
import struct, sys
from funcs import functions, load_dol

LDST = {32: 'lwz', 33: 'lwzu', 34: 'lbz', 35: 'lbzu', 36: 'stw', 37: 'stwu', 38: 'stb', 39: 'stbu',
        40: 'lhz', 41: 'lhzu', 42: 'lha', 43: 'lhau', 44: 'sth', 45: 'sthu', 48: 'lfs', 50: 'lfd',
        52: 'stfs', 54: 'stfd'}

def is_hw(v):
    return (v >> 16) in (0xCC00, 0xC800)

def s16(x):
    return x - 0x10000 if x & 0x8000 else x

def sda_bases(text):
    # __start: lis r13,hi / ori r13,r13,lo (y lo mismo para r2)
    regs = {}
    for a in sorted(text):
        if a >= 0x80004000: break
        w = text[a]; op = w >> 26; rd = (w >> 21) & 31; ra = (w >> 16) & 31; imm = w & 0xFFFF
        if op == 15 and ra == 0 and rd in (2, 13): regs[rd] = imm << 16
        elif op == 24 and rd == ra and rd in (2, 13) and rd in regs: regs[rd] |= imm
    return regs.get(13), regs.get(2)

def scan(fs, text, ptrs, r13, r2):
    res = {}; new = {}
    for f, size in fs:
        val = {}
        if r13 is not None: val[13] = r13
        if r2 is not None: val[2] = r2
        acc = set()
        for a in range(f, f + size, 4):
            w = text.get(a)
            if w is None: break
            op = w >> 26; rd = (w >> 21) & 31; ra = (w >> 16) & 31; imm = w & 0xFFFF
            if op == 15:                                   # lis / addis
                if ra == 0: val[rd] = imm << 16
                elif ra in val: val[rd] = (val[ra] + (imm << 16)) & 0xFFFFFFFF
                else: val.pop(rd, None)
                continue
            if op == 14:                                   # addi / li
                if ra == 0: val[rd] = s16(imm) & 0xFFFFFFFF
                elif ra in val: val[rd] = (val[ra] + s16(imm)) & 0xFFFFFFFF
                else: val.pop(rd, None)
                continue
            if op == 24:                                   # ori rA, rS, imm
                if rd in val: val[ra] = val[rd] | imm
                else: val.pop(ra, None)
                continue
            if op in LDST and ra in val:
                ea = (val[ra] + s16(imm)) & 0xFFFFFFFF
                name = LDST[op]
                if is_hw(val[ra]) or is_hw(ea):
                    acc.add(('%08X' % ea, name))
                    if name.startswith('l'): val.pop(rd, None)
                    continue
                if name == 'lwz' and ea in ptrs:           # carga de un puntero de hardware
                    val[rd] = ptrs[ea]; continue
                if name == 'stw' and rd in val and is_hw(val[rd]) and ea not in ptrs:
                    new[ea] = val[rd]
                if name.startswith('l'): val.pop(rd, None)
                continue
            if op == 31 and ((w >> 1) & 0x3FF) in (339, 371, 467):   # mfspr, mftb, mtspr
                spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
                if spr not in (1, 8, 9):                   # XER, LR y CTR no son hardware
                    acc.add(('SPR%d' % spr, {339: 'mfspr', 371: 'mftb', 467: 'mtspr'}[(w >> 1) & 0x3FF]))
                if (w >> 1) & 0x3FF != 467: val.pop(rd, None)
                continue
            # cualquier otra instrucción que escriba rD lo invalida (aproximación: ops con rD)
            if op in (7, 10, 11, 12, 13, 16, 17, 18, 19, 20, 21, 28, 29, 31, 59, 63) or op in LDST:
                if op == 31:
                    xo = (w >> 1) & 0x3FF
                    if xo == 444 and rd == (w >> 11) & 31:  # mr rA, rS
                        if rd in val: val[ra] = val[rd]
                        else: val.pop(ra, None)
                        continue
                    val.pop(ra if xo in (24, 28, 60, 124, 284, 316, 412, 444, 476, 536, 792, 824, 922, 954, 986, 26) else rd, None)
                elif op in (20, 21, 28, 29):               # rlwimi/rlwinm/andi./andis.: destino rA
                    val.pop(ra, None)
                elif op in (7, 12, 13):
                    val.pop(rd, None)
                elif op == 18 and (w & 1):                 # bl: r3-r12 indefinidos
                    for r in range(3, 13): val.pop(r, None)
        if acc: res[f] = acc
    return res, new

def hwregs(path):
    secs = load_dol(path)
    fs, text = functions(path, fine=True)
    r13, r2 = sda_bases(text)
    ptrs = {}
    for a, b, t in secs:
        if not t:
            for i in range(0, len(b) - 3, 4):
                v = struct.unpack('>I', b[i:i+4])[0]
                if is_hw(v): ptrs[a + i] = v
    while True:
        res, new = scan(fs, text, ptrs, r13, r2)
        if not new: return res, dict(fs), ptrs
        ptrs.update(new)

if __name__ == '__main__':
    res, size, ptrs = hwregs(sys.argv[1])
    lo = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0
    hi = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0xFFFFFFFF
    for f in sorted(res):
        if lo <= f < hi:
            print('%08X %5d %s' % (f, size[f], ' '.join('%s:%s' % r for r in sorted(res[f]))))
