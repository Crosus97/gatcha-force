# Estado de confirmación de las funciones del SDK que sustituye el runtime (docs/RUNTIME-NATIVO.md,
# sección 17.3). Junta las cuatro pruebas, todas sobre el DOL de Gotcha Force:
#   1 orden:    align.py (anclas en todo el DOL) u orden.py por los bloques de GG4E08-bloques.txt,
#               con tamaño idéntico o que difiere menos del 25 % (¹);
#   2 cadena:   la función referencia una cadena que la nombra (GG4E08-cadenas.txt, comprobado aquí);
#   3 hardware: toca registros o SPR de su propio bloque de hardware (tabla HW de abajo, con el
#               mapa de Dolphin como fuente), según hwregs.py;
#   4 firma:    la base de firmas de Dolphin (sigdb.py) da ese nombre en una sola dirección del DOL,
#               con el mismo tamaño y al menos 32 bytes (las funciones más cortas chocan).
# Estado: C = al menos dos pruebas distintas en la misma dirección y ninguna prueba en otra
# dirección; 1 = una sola prueba; N = ninguna; X = conflicto: pruebas en direcciones distintas, o
# una dirección que también tiene pruebas para otro nombre de la lista.
#
# Uso: python3 tools/sdkmap/confirma.py <main.dol> <GALE01_symbols.txt> <totaldb.dsy> [--md]
#   La lista de funciones es GG4E08-m0.txt. Sin --md imprime una línea por función y el resumen;
#   con --md, una tabla en Markdown para docs/SDK-GG4E08.md.
import os, re, sys, collections
from funcs import functions, load_dol
from hwregs import hwregs, sda_bases, s16
from orden import melee_functions, block
import sigdb

HERE = os.path.dirname(os.path.abspath(__file__))

# Prueba 3: nombre (expresión regular) → prefijos de registro de su bloque de hardware.
# Fuentes (lib/ModernGekko/vendor/dolphin/Source/Core/Core/): HW/VideoInterface.h (0xCC002000),
# HW/DVD/DVDInterface.cpp (0xCC006000), HW/SI/SI.cpp (0xCC006400), HW/EXI/EXI.cpp
# (0xCC006800), HW/AudioInterface.cpp (0xCC006C00), HW/DSP.cpp (0xCC005000: buzones 0x00-0x06,
# control 0x0A, ARAM 0x12-0x2A, DMA de audio 0x30-0x3A), HW/ProcessorInterface.h (0xCC003000),
# HW/MemoryInterface.cpp (0xCC004000), HW/CPU... VideoCommon/CommandProcessor.h (0xCC000000),
# VideoCommon/PixelEngine.h (0xCC001000), PowerPC/Gekko.h (SPR: TBL/TBU 268/269, HID0 1008,
# HID2 920).
HW = [
    (r'^(VI|__VI)', ('CC0020',)),
    (r'^(DVD|__DVD)|^__OSGetDIConfig$', ('CC0060',)),
    (r'^(SI|__SI)', ('CC0064',)),
    (r'^(EXI|__EXI)', ('CC0068',)),
    (r'^(AI|__AI)', ('CC006C', 'CC00503')),
    (r'^(AR|__AR)', ('CC00501', 'CC00502')),
    (r'^(DSP|__DSP)|^__OS(Init|Stop)AudioSystem$', ('CC00500',)),
    (r'^__OS(InterruptInit|MaskInterrupts|UnmaskInterrupts|DispatchInterrupt)$|^OSGetResetButtonState$|^OSGetResetCode$', ('CC0030',)),
    (r'^__OSInitMemoryProtection$', ('CC0040',)),
    (r'^(GX|__GX)(Init|SetCPUFifo|SetGPFifo|FifoInit|Abort)', ('CC0000', 'CC0030', 'CC0040')),
    (r'^(GX|__GX)(Poke|PEInit|DrawDone|WaitDrawDone|SetDraw)', ('CC0010',)),
    (r'^OSGet(Time|Tick)$', ('SPR268', 'SPR269')),
    (r'^(DCEnable|ICEnable|ICFlashInvalidate)$', ('SPR1008',)),
    (r'^LC', ('SPR920',)),
]

def strings_of(text, secs, r13, r2, f, size):
    def rd(addr, n):
        for a, b, t in secs:
            if a <= addr < a + len(b): return b[addr-a:addr-a+n]
        return b''
    val = {13: r13, 2: r2}; out = []
    for a in range(f, f + size, 4):
        w = text.get(a)
        if w is None: break
        op = w >> 26; rd_ = (w >> 21) & 31; ra = (w >> 16) & 31; imm = w & 0xFFFF; v = None
        if op == 15 and ra == 0: val[rd_] = imm << 16; continue
        if op == 14 and ra in val: v = (val[ra] + s16(imm)) & 0xFFFFFFFF; val[rd_] = v
        elif op == 24 and rd_ in val: v = val[rd_] | imm; val[ra] = v
        if v is not None:
            s = rd(v, 160).split(b'\0')[0]
            if len(s) >= 4: out.append(s.decode('latin1'))
    return out

def main():
    dol, symf, dsy = sys.argv[1:4]
    md = '--md' in sys.argv
    fs, text = functions(dol, fine=True)
    size = dict(fs)
    secs = load_dol(dol)
    r13, r2 = sda_bases(text)
    hw, _, _ = hwregs(dol)
    mel = melee_functions(symf)

    targets = []
    for l in open(os.path.join(HERE, 'GG4E08-m0.txt')):
        if l.strip() and not l.startswith('#'):
            paso, name = l.split()
            targets.append((int(paso), name))
    want = {n for _, n in targets}

    proofs = collections.defaultdict(lambda: collections.defaultdict(set))  # name → addr → {prueba}
    detail = collections.defaultdict(lambda: collections.defaultdict(list))

    # 1. orden: align.py (se recalcula aquí con la misma función, sin fichero intermedio)
    import json, subprocess, tempfile
    with tempfile.NamedTemporaryFile(suffix='.json') as tf:
        subprocess.run([sys.executable, os.path.join(HERE, 'align.py'), dol, symf, tf.name],
                       check=True, stdout=subprocess.DEVNULL)
        for e in json.load(open(tf.name)):
            if e['name'] in want:
                a = int(e['gf'], 16)
                # align.py corta las funciones sin el modo fino: solo cuenta si el inicio coincide
                if a in size:
                    how = '=' if e['how'] in ('idéntica', 'igual') else '¹'
                    proofs[e['name']][a].add(1)
                    detail[e['name']][a].append('orden (align.py%s)' % ('' if how == '=' else ' ¹'))
    # 1. orden: bloques
    for l in open(os.path.join(HERE, 'GG4E08-bloques.txt')):
        if not l.strip() or l.startswith('#'): continue
        first, last, lo, hi = l.split()
        for m, g, how in block(mel, fs, first, last, int(lo, 16), int(hi, 16)):
            if m and g and how and m[2] in want:
                proofs[m[2]][g[0]].add(1)
                tag = 'orden (bloque %s…%s%s)' % (first, last, '' if how == '=' else ' ¹')
                if not any(t.startswith('orden') for t in detail[m[2]][g[0]]):
                    detail[m[2]][g[0]].append(tag)
    # 2. cadenas
    for l in open(os.path.join(HERE, 'GG4E08-cadenas.txt')):
        if not l.strip() or l.startswith('#'): continue
        name, addr, frag = l.rstrip('\n').split(' ', 2)
        a = int(addr, 16)
        if a in size and any(frag in s for s in strings_of(text, secs, r13, r2, a, size[a])):
            proofs[name][a].add(2); detail[name][a].append('cadena "%s"' % frag)
        else:
            print('AVISO: %s %s no referencia "%s"' % (name, addr, frag), file=sys.stderr)
    # 4. firmas
    sig = sigdb.matches(dol, dsy)
    byname = collections.defaultdict(list)
    for a, (sz, full) in sig.items():
        byname[re.split(r'[\t (]', full.strip())[0]].append((a, sz))
    for name in want:
        hits = byname.get(name, [])
        if len(hits) == 1 and hits[0][1] >= 32:
            a = hits[0][0]; proofs[name][a].add(4); detail[name][a].append('firma de Dolphin')
    # 3. hardware, solo en direcciones que ya tienen otra prueba
    for name in want:
        rule = next((pre for rx, pre in HW if re.search(rx, name)), None)
        if not rule: continue
        for a in list(proofs[name]):
            regs = sorted({r for r, _ in hw.get(a, ()) if r.startswith(rule)})
            if regs:
                proofs[name][a].add(3)
                detail[name][a].append('registros %s' % ' '.join(regs[:4]) + (' …' if len(regs) > 4 else ''))

    # una dirección reclamada por dos nombres es un conflicto para los dos
    owners = collections.defaultdict(set)
    for name in want:
        for a in proofs.get(name, {}): owners[a].add(name)
    rows = []; count = collections.Counter()
    for paso, name in targets:
        cand = proofs.get(name, {})
        shared = sorted({o for a in cand for o in owners[a]} - {name})
        if not cand: st, addr, why = 'N', '—', ''
        elif len(cand) > 1 or shared:
            st = 'X'; addr = ' / '.join('%08X' % a for a in sorted(cand))
            why = '; '.join('%08X: %s' % (a, ', '.join(detail[name][a])) for a in sorted(cand))
            if shared: why += '; misma dirección que %s' % ', '.join(shared)
        else:
            a = next(iter(cand)); addr = '%08X' % a
            st = 'C' if len(cand[a]) >= 2 else '1'; why = ', '.join(detail[name][a])
        count[st] += 1
        rows.append((paso, name, addr, st, why))
    if md:
        print('| Paso | Función | Dirección | Estado | Pruebas |')
        print('|---|---|---|---|---|')
        for paso, name, addr, st, why in rows:
            print('| %d | `%s` | %s | %s | %s |' % (paso, name, addr, st, why))
    else:
        for paso, name, addr, st, why in rows:
            print('%d %-28s %-19s %s  %s' % (paso, name, addr, st, why))
    print('\nTotal %d: C %d, 1 %d, N %d, X %d' % (len(rows), count['C'], count['1'], count['N'], count['X']),
          file=sys.stderr if md else sys.stdout)

if __name__ == '__main__':
    main()
