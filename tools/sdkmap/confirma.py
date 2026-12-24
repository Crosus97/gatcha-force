# Estado de confirmación de las funciones del SDK que sustituye el runtime (docs/RUNTIME-NATIVO.md,
# sección 17.3). Junta las cuatro pruebas, todas sobre el DOL de Gotcha Force:
#   1 orden:    align.py (anclas en todo el DOL) u orden.py por los bloques de GG4E08-bloques.txt,
#               con tamaño idéntico o que difiere menos del 25 % (¹);
#   2 cadena:   la función referencia una cadena que la nombra (GG4E08-cadenas.txt, comprobado aquí);
#   3 hardware: toca registros o SPR de su propio bloque de hardware (tabla HW de abajo, con el
#               mapa de Dolphin como fuente), según hwregs.py;
#               Las funciones de caché cuentan aquí por sus instrucciones (tabla INS), y
#               OSInitAlarm por la excepción cuyo manejador instala (tabla EXC);
#   4 firma:    la base de firmas de Dolphin (sigdb.py) da ese nombre en una sola dirección del DOL,
#               con el mismo tamaño y al menos 32 bytes (las funciones más cortas chocan);
#   5 traza:    comportamiento observado en ModernGekko (tools/trazasdk, resultado en
#               GG4E08-traza.txt). Solo cuenta donde hay otra prueba en la misma dirección.
# Descartes (se anotan en la tabla, con el motivo), antes de dar el estado:
#   a) una prueba de orden de F en una dirección cuya cadena o traza la identifica como otra G;
#   b) una prueba de orden de F en una dirección, si F tiene en otra al menos dos pruebas y una
#      de ellas es cadena o traza;
#   c) una candidata que toca el bloque de su registro exacto pero no ese registro (tabla EXACT),
#      o a la que le faltan las instrucciones de su tabla INS.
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
    (r'^GXPokeDstAlpha$', ('CC001004',)),
    (r'^GXPokeDither$', ('CC001002',)),
    (r'^GXPokeZMode$', ('CC001000',)),
    (r'^GXClearGPMetric$', ('CC000004',)),
    (r'^(GX|__GX)(Poke|PEInit|DrawDone|WaitDrawDone|SetDraw)', ('CC0010',)),
    (r'^OSGet(Time|Tick)$', ('SPR268', 'SPR269')),
    (r'^(DCEnable|ICEnable|ICFlashInvalidate)$', ('SPR1008',)),
    (r'^LC', ('SPR920',)),
]

# Registro exacto: PE_DSTALPHACONF 0x04, PE_ALPHACONF 0x02 (dither = bit 2) y PE_ZCONF 0x00
# (VideoCommon/PixelEngine.h de Dolphin). Una candidata que escribe otro registro de PE se descarta.
# GXClearGPMetric: el registro de borrado de CP (CLEAR_REGISTER 0x04), cuyo bit 2 (valor 4) lleva en
# VideoCommon/CommandProcessor.h de Dolphin el comentario "set by GXClearGPMetric" (UCPClearReg).
EXACT = {'GXPokeDstAlpha': ('CC0010', 'CC001004'), 'GXPokeDither': ('CC0010', 'CC001002'),
         'GXPokeZMode': ('CC0010', 'CC001000'), 'GXClearGPMetric': ('CC0000', 'CC000004')}

# Funciones de caché: instrucciones que deben estar (y no estar) en el cuerpo. Nombres de las
# instrucciones del PowerPC (dcbst = Data Cache Block Store, dcbf = Flush, dcbi = Invalidate,
# icbi = Instruction Cache Block Invalidate); "NoSync" = la misma serie sin la llamada al sistema
# (sc) con la que termina DCFlushRange (80200630, estado C).
INS = {'DCStoreRange': ({'dcbst', 'sc'}, set()), 'DCFlushRangeNoSync': ({'dcbf'}, {'sc'}),
       'DCFlushRange': ({'dcbf', 'sc'}, set()), 'DCInvalidateRange': ({'dcbi'}, {'sc'}),
       'ICInvalidateRange': ({'icbi'}, set())}
XO31 = {54: 'dcbst', 86: 'dcbf', 470: 'dcbi', 982: 'icbi'}

# Vuelta de excepción (aprobado el 24-12-2026 para OSLoadContext): la función escribe SRR0 y SRR1
# (SPR 26 y 27, PowerPC/Gekko.h de Dolphin), termina en rfi, y cada valor que restaura sale de r3
# en su posición de OSContext (os/OSContext.h de aurora): GPR n en 4n (r0-r4 con lwz, el resto
# con lmw), CR 128, LR 132, CTR 136, XER 140, SRR0 408 y SRR1 412. r3 solo se pisa al final, con
# su propio valor (lwz r3,12(r3)). Cuenta como prueba de hardware.
RFI = {'OSLoadContext'}
CTX_SPR = {8: ('LR', 132), 9: ('CTR', 136), 1: ('XER', 140), 26: ('SRR0', 408), 27: ('SRR1', 412)}

def loads_context(text, f, size):
    """Lista de lo que no cuadra (vacía si la función restaura un OSContext desde r3).

    Sigue, en orden, la última escritura de cada registro: lwz/lmw desde r3 anotan la posición;
    cualquier otra escritura (lhz, mfmsr, rlwinm, addi) lo deja como "otro valor". Al llegar a rfi,
    cada GPR tiene que tener el de su posición, y cada mt* de CR, LR, CTR, XER, SRR0 y SRR1 tiene
    que haber usado un registro recién cargado de la suya."""
    val = {}; done = set(); bad = []; rfi = False
    for a in range(f, f + size, 4):
        w = text.get(a, 0)
        op = w >> 26; rd = (w >> 21) & 31; ra = (w >> 16) & 31; d = w & 0xFFFF
        d = d - 0x10000 if d & 0x8000 else d
        if w == 0x4C000064:
            rfi = True
            break
        if op == 32:                      # lwz rd, d(ra)
            val[rd] = (d,) if ra == 3 and val.get(3, (12,)) == (12,) else None
        elif op == 46:                    # lmw rd, d(ra): rd..r31
            for r in range(rd, 32):
                val[r] = (d + 4 * (r - rd),) if ra == 3 else None
        elif op in (14, 15, 40):          # addi, addis, lhz
            val[rd] = None
        elif op == 21:                    # rlwinm
            val[ra] = None
        elif op == 31:
            xo = (w >> 1) & 0x3FF
            if xo in (83, 339):           # mfmsr, mfspr
                val[rd] = None
            elif xo == 467:               # mtspr
                spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
                if spr in CTX_SPR:
                    name, off = CTX_SPR[spr]
                    if val.get(rd) != (off,):
                        bad.append('%s no sale de r3+%d' % (name, off))
                    done.add(name)
            elif xo == 144 and ((w >> 12) & 0xFF) == 0xFF:  # mtcr
                if val.get(rd) != (128,):
                    bad.append('CR no sale de r3+128')
                done.add('CR')
    if not rfi:
        bad.append('sin rfi')
    for name in ('CR', 'LR', 'CTR', 'XER', 'SRR0', 'SRR1'):
        if name not in done:
            bad.append('no restaura %s' % name)
    for r in range(32):
        if val.get(r) != (4 * r,):
            bad.append('r%d no sale de r3+%d' % (r, 4 * r))
    return bad

# Excepciones: la función instala el manejador de la excepción N del OS (aprobado el 21-12-2026
# para OSInitAlarm: __OS_EXCEPTION_DECREMENTER = 8, os/OSException.h de aurora). Cuenta como prueba
# de hardware: el decrementador es el temporizador de la CPU sobre el que van las alarmas. Se busca
# "li r3, N" seguido (a menos de 8 instrucciones) de un bl a una función corta que guarda r4 en la
# tabla de excepciones del OS: lwz de un puntero relativo a r13, stw r4 y blr.
EXC = {'OSInitAlarm': 8}

def sets_exception(text, f, size, n):
    def setter(t):
        body = [text.get(t + 4 * i) for i in range(8)]
        if None in body: return False
        lwz_r13 = any(w >> 26 == 32 and (w >> 16) & 31 == 13 for w in body)
        stw_r4 = any(w >> 26 == 36 and (w >> 21) & 31 == 4 for w in body)
        return lwz_r13 and stw_r4 and 0x4E800020 in body
    li = None
    for a in range(f, f + size, 4):
        w = text.get(a)
        if w is None: break
        if w >> 26 == 14 and (w >> 21) & 31 == 3 and (w >> 16) & 31 == 0 and w & 0xFFFF == n:
            li = a
        elif li is not None and w >> 26 == 18 and w & 3 == 1 and a - li <= 32:
            t = (a + ((w & 0x3FFFFFC) ^ 0x2000000) - 0x2000000) & 0xFFFFFFFF
            if setter(t): return True
    return False

# Codificación de la fuente (aprobado el 24-12-2026 para OSGetFontEncode): la función lee solo el
# bit 1 de CC00206E (UVIDTVStatus.ntsc_j, HW/VideoInterface.h de Dolphin), y solo en la rama en que
# el modo de TV de 0x800000CC es 0 (NTSC); guarda 0 o 1 en una media palabra relativa a r13 y
# devuelve ese valor (0 y 1 = OS_FONT_ENCODE_ANSI y OS_FONT_ENCODE_SJIS, os/OSFont.h de aurora).
# Cuenta como prueba de hardware.
FONT = {'OSGetFontEncode'}

def font_encode(text, f, size):
    """Lista de lo que no cuadra (vacía si cumple las cuatro condiciones)."""
    ins = [(a, text.get(a, 0)) for a in range(f, f + size, 4)]
    def simm(w):
        d = w & 0xFFFF
        return d - 0x10000 if d & 0x8000 else d
    lis = {}; bad = []
    tv_reg = None; tv_cmp = None; tv_beq = None; vi_lis = None; vi_read = None; bit = False
    stores = {}; li = {}; cache = None; ret = False
    for i, (a, w) in enumerate(ins):
        op = w >> 26; rd = (w >> 21) & 31; ra = (w >> 16) & 31
        if op == 15 and ra == 0:                                   # lis
            lis[rd] = (w & 0xFFFF) << 16
            if lis[rd] == 0xCC000000: vi_lis = a
            continue
        if op == 32 and ra in lis and lis[ra] + simm(w) == 0x800000CC:
            tv_reg = rd                                            # lwz rd, 0x800000CC
        elif op == 11 and ra == tv_reg and simm(w) == 0:           # cmpwi tv, 0
            tv_cmp = a
        elif op == 16 and tv_cmp is not None and tv_beq is None and ((w >> 21) & 31) == 12 \
                and ((w >> 16) & 31) == 2:                         # beq
            tv_beq = (a, a + (simm(w) & ~3))
        elif op == 40 and ra in lis:                               # lhz
            ea = (lis[ra] + simm(w)) & 0xFFFFFFFF
            if ea >> 24 == 0xCC:
                if ea != 0xCC00206E: bad.append('lee %08X' % ea)
                vi_read = (a, rd)
        elif op == 21 and vi_read and ((w >> 21) & 31) == vi_read[1] and w & 1:
            mb = (w >> 6) & 31; me = (w >> 1) & 31; sh = (w >> 11) & 31
            bit = sh == 0 and mb == 30 and me == 30                # rlwinm. r, r, 0, 30, 30 (bit 1)
        elif op == 14 and ra == 0:                                 # li
            li.setdefault(rd, set()).add(simm(w))                  # una por camino, hasta el sth
        elif op == 44 and ra == 13:                                # sth rd, D(r13)
            stores.setdefault(simm(w), set()).update(li.pop(rd, {None}))
        elif op == 40 and ra == 13 and rd == 3 and i + 1 < len(ins) and ins[i + 1][1] == 0x4E800020:
            cache = simm(w); ret = True                            # lhz r3, D(r13); blr
    if not vi_read: bad.append('no lee CC00206E')
    elif not bit: bad.append('no se queda solo con el bit 1')
    if tv_beq is None: bad.append('no compara 0x800000CC con 0')
    elif vi_read and not (tv_beq[1] <= vi_read[0] and tv_beq[1] == vi_lis):
        bad.append('la lectura de VI no depende de NTSC')
    elif vi_read:
        # entre el beq y la lectura solo puede haber saltos más allá de la lectura
        for a, w in ins:
            if tv_beq[0] < a < tv_beq[1]:
                op = w >> 26
                tgt = a + ((w & 0x3FFFFFC) ^ 0x2000000) - 0x2000000 if op == 18 else a + (simm(w) & ~3)
                if op not in (16, 18) or tgt <= vi_read[0]:
                    bad.append('rama no NTSC llega a la lectura de VI')
    if not ret: bad.append('no devuelve una media palabra de r13')
    elif stores.get(cache) != {0, 1}:
        bad.append('no guarda 0 y 1 en r13%+d (guarda %s)' % (cache, stores))
    return bad

# Lectura de la ROM del IPL (aprobado el 24-12-2026 para __OSReadROM): la función usa solo las
# funciones de EXI confirmadas, sobre el canal 0 y el dispositivo 1 (ROM/RTC/SRAM): EXILock(0,1),
# EXISelect(0,1), EXIImm de 4 bytes de escritura con la orden = desplazamiento (r5) << 6 (dirección
# de la ROM = (orden >> 6) & 0x1FFFFFF, ROM_BASE 0 y ROM_SIZE 0x200000 en HW/EXI/EXI_DeviceIPL.h de
# Dolphin) y EXIDma de lectura de r4 bytes en r3. Cuenta como prueba de hardware.
ROMREAD = {'__OSReadROM'}
EXI_FN = {0x80208914: 'EXILock', 0x80208154: 'EXISelect', 0x802075EC: 'EXIImm', 0x802078E8: 'EXIDma',
          0x802079D4: 'EXISync', 0x80208280: 'EXIDeselect', 0x80208A08: 'EXIUnlock',
          0x80200604: 'DCInvalidateRange'}

def reads_rom(text, f, size):
    """Lista de lo que no cuadra (vacía si lee la ROM como se describe arriba)."""
    def simm(w):
        d = w & 0xFFFF
        return d - 0x10000 if d & 0x8000 else d
    reg = {3: 'buf', 4: 'len', 5: 'off'}  # qué hay en cada registro
    regs = {}; stack = {}; calls = []; bad = []
    for a in range(f, f + size, 4):
        w = text.get(a, 0); op = w >> 26; rd = (w >> 21) & 31; ra = (w >> 16) & 31
        if op == 14 and ra == 0:   regs[rd] = ('li', simm(w))                     # li
        elif op == 14:             regs[rd] = ('sp', simm(w)) if ra == 1 else regs.get(ra) if simm(w) == 0 else None
        elif op == 21:             # rlwinm
            sh = (w >> 11) & 31; mb = (w >> 6) & 31; me = (w >> 1) & 31
            regs[ra] = ('off<<6',) if regs.get(rd) == ('arg', 'off') and sh == 6 and mb == 0 and me == 25 else None
        elif op == 36 and ra == 1: stack[simm(w)] = regs.get(rd)                  # stw r, d(r1)
        elif op == 31 and ((w >> 1) & 0x3FF) == 444 and rd == ((w >> 11) & 31):  # mr
            regs[ra] = regs.get(rd)
        elif op == 31 and ((w >> 1) & 0x3FF) in (26, 444):  # cntlzw, or: otro valor
            regs[ra] = None
        elif op == 32:             regs[rd] = None                                # lwz
        elif op == 18 and w & 3 == 1:
            t = (a + ((w & 0x3FFFFFC) ^ 0x2000000) - 0x2000000) & 0xFFFFFFFF
            calls.append((EXI_FN.get(t, '%08X' % t), [regs.get(r) for r in range(3, 8)]))
            regs = {k: v for k, v in regs.items() if k >= 14}
        # los argumentos se guardan en registros no volátiles al entrar
        if op == 14 and ra in reg and simm(w) == 0 and a < f + 40:
            regs[rd] = ('arg', reg[ra])
    names = [c[0] for c in calls]
    for n in names:
        if n not in EXI_FN.values():
            bad.append('llama a %s' % n)
    def find(n):
        return next((args for c, args in calls if c == n), None)
    lk, sel, imm, dma = find('EXILock'), find('EXISelect'), find('EXIImm'), find('EXIDma')
    if not lk or lk[:2] != [('li', 0), ('li', 1)]: bad.append('EXILock no es (0, 1)')
    if not sel or sel[:2] != [('li', 0), ('li', 1)]: bad.append('EXISelect no es (0, 1)')
    if not imm or imm[0] != ('li', 0) or imm[2] != ('li', 4) or imm[3] != ('li', 1) or imm[1] is None \
            or imm[1][0] != 'sp' or stack.get(imm[1][1]) != ('off<<6',):
        bad.append('EXIImm no escribe 4 bytes con desplazamiento << 6 en el canal 0')
    if not dma or dma[0] != ('li', 0) or dma[1] != ('arg', 'buf') or dma[2] != ('arg', 'len') or dma[3] != ('li', 0):
        bad.append('EXIDma no lee r4 bytes en r3 por el canal 0')
    if names and [n for n in names if n in ('EXILock', 'EXISelect', 'EXIImm', 'EXIDma')] != \
            ['EXILock', 'EXISelect', 'EXIImm', 'EXIDma']:
        bad.append('orden de llamadas %s' % ' '.join(names))
    return bad

def instructions(text, f, size):
    out = set()
    for a in range(f, f + size, 4):
        w = text.get(a)
        if w is None: break
        if w >> 26 == 17: out.add('sc')
        elif w >> 26 == 31 and (w >> 1) & 0x3FF in XO31: out.add(XO31[(w >> 1) & 0x3FF])
    return out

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
    # 5. traza (comportamiento en ModernGekko); cuenta solo con otra prueba en la misma dirección
    trace = os.path.join(HERE, 'GG4E08-traza.txt')
    for l in open(trace):
        if not l.strip() or l.startswith('#'): continue
        name, addr, why = l.rstrip('\n').split(' ', 2)
        if name in want:
            a = int(addr, 16); proofs[name][a].add(5); detail[name][a].append(why)

    dropped = collections.defaultdict(list)  # name → motivos de descarte
    def drop(name, a, why):
        if a in proofs[name]:
            del proofs[name][a]
            dropped[name].append('%08X descartada: %s' % (a, why))
    # a) orden de F donde una cadena o una traza identifica otra función
    ident = collections.defaultdict(set)
    for name in want:
        for a, ps in proofs[name].items():
            if ps & {2, 5}: ident[a].add(name)
    for name in want:
        for a, ps in list(proofs[name].items()):
            others = ident[a] - {name}
            if ps == {1} and others:
                drop(name, a, 'su %s la identifica como %s' % (
                    'traza' if any(5 in proofs[o].get(a, ()) for o in others) else 'cadena',
                    ', '.join(sorted(others))))
    # b) orden de F lejos de una dirección donde F tiene dos pruebas, una de ellas cadena o traza
    for name in want:
        strong = [a for a, ps in proofs[name].items() if len(ps - {5}) >= 1 and len(ps) >= 2 and ps & {2, 5}]
        if len(strong) == 1:
            for a, ps in list(proofs[name].items()):
                if a != strong[0] and ps == {1}:
                    drop(name, a, 'solo orden; %08X tiene cadena o traza y otra prueba' % strong[0])
    # 3. hardware, solo en direcciones que ya tienen otra prueba; c) descartes por registro exacto
    # e instrucciones
    for name in want:
        rule = next((pre for rx, pre in HW if re.search(rx, name)), None)
        if name in EXACT:
            blk, reg = EXACT[name]
            for a in list(proofs[name]):
                regs = {r for r, _ in hw.get(a, ())}
                touched = sorted(r for r in regs if r.startswith(blk))
                if touched and reg not in regs:
                    drop(name, a, 'escribe %s, no %s' % (' '.join(touched), reg))
        if name in INS:
            need, avoid = INS[name]
            for a in list(proofs[name]):
                ins = instructions(text, a, size[a])
                if need <= ins and not (avoid & ins):
                    proofs[name][a].add(3)
                    detail[name][a].append('instrucciones %s' % ' '.join(sorted(need)) +
                                           (' sin %s' % ' '.join(sorted(avoid)) if avoid else ''))
                else:
                    drop(name, a, 'instrucciones %s, se esperaba %s%s' % (
                        ' '.join(sorted(ins)) or 'ninguna de caché', ' '.join(sorted(need)),
                        ' sin ' + ' '.join(sorted(avoid)) if avoid else ''))
        if name in RFI:
            for a in list(proofs[name]):
                bad = loads_context(text, a, size[a])
                if not bad:
                    proofs[name][a].add(3)
                    detail[name][a].append('escribe SRR0 y SRR1 y termina en rfi, con GPR, CR, LR, CTR, '
                                           'XER, SRR0 y SRR1 cargados de r3 en las posiciones de OSContext')
                else:
                    print('AVISO: %s %08X no restaura un OSContext: %s' % (name, a, '; '.join(bad)), file=sys.stderr)
        if name in ROMREAD:
            for a in list(proofs[name]):
                bad = reads_rom(text, a, size[a])
                if not bad:
                    proofs[name][a].add(3)
                    detail[name][a].append('lee la ROM del IPL: EXILock y EXISelect (0, 1), EXIImm de 4 bytes '
                                           'con desplazamiento << 6 y EXIDma de r4 bytes en r3')
                else:
                    print('AVISO: %s %08X: %s' % (name, a, '; '.join(bad)), file=sys.stderr)
        if name in FONT:
            for a in list(proofs[name]):
                bad = font_encode(text, a, size[a])
                if not bad:
                    proofs[name][a].add(3)
                    detail[name][a].append('lee solo el bit 1 (ntsc_j) de CC00206E si 0x800000CC es NTSC, '
                                           'guarda 0 o 1 en r13 y lo devuelve')
                else:
                    print('AVISO: %s %08X: %s' % (name, a, '; '.join(bad)), file=sys.stderr)
        if name in EXC:
            for a in list(proofs[name]):
                if sets_exception(text, a, size[a], EXC[name]):
                    proofs[name][a].add(3)
                    detail[name][a].append('instala el manejador de la excepción %d' % EXC[name])
        if not rule: continue
        for a in list(proofs[name]):
            regs = sorted({r for r, _ in hw.get(a, ()) if r.startswith(rule)})
            if regs:
                proofs[name][a].add(3)
                detail[name][a].append('registros %s' % ' '.join(regs[:4]) + (' …' if len(regs) > 4 else ''))
    # la traza sola no confirma: sin otra prueba en esa dirección, no cuenta
    for name in want:
        for a, ps in list(proofs[name].items()):
            if ps == {5}:
                del proofs[name][a]
                dropped[name].append('%08X: traza sin otra prueba, no cuenta' % a)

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
        if dropped[name]:
            why += ' (' + '; '.join(dropped[name]) + ')' if why else '(' + '; '.join(dropped[name]) + ')'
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
