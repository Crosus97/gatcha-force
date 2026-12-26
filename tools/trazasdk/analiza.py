#!/usr/bin/env python3
"""Prueba dinámica (5) de docs/RUNTIME-NATIVO.md, 17.3: lee la traza de ModernGekko que deja el
mod de tools/trazasdk y comprueba, función por función, un comportamiento propio de su firma.

Firmas y estructuras: cabeceras del SDK de aurora (MIT), lib/aurora/include/dolphin/
(dvd.h: DVDOpen, DVDReadAsyncPrio, DVDGetCommandBlockStatus, DVDInquiryAsync, DVDFileInfo con startAddr en 0x30 y
length en 0x34; os/OSAlarm.h: OSAlarm con handler en 0x00 y tag en 0x04; os/OSInterrupt.h:
__OSSetInterruptHandler devuelve el manejador anterior, __OS_INTERRUPT_PI_RSW = 22; os.h:
__OSLockSramEx/__OSUnlockSramEx). Contenido de los ficheros: la ISO del jugador.

Solo escribe una línea para los criterios que se cumplen en todas las llamadas observadas. La
traza sola no confirma nada: confirma.py la cuenta solo donde hay otra prueba en la misma dirección.
Que una función no aparezca en la traza no significa que no se llame (el JIT de ModernGekko puede
seguir un bl sin pasar por el gancho).

Uso: python3 tools/trazasdk/analiza.py <traza.txt> <iso> [--resumen]
  → líneas "NOMBRE DIRECCIÓN criterio" para tools/sdkmap/GG4E08-traza.txt; con --resumen,
    además, el recuento de llamadas por dirección en stderr.
"""
import collections
import struct
import sys

HASH_BYTES = 0x10000


def fnv(data):
    h = 0xcbf29ce484222325
    for b in data:
        h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


class Ev:
    __slots__ = ('seq', 'ms', 'dir', 'lr', 'sp', 'a', 'ret', 'ret4', 'rms', 'mem', 'buf')

    def __init__(self, seq):
        self.seq = seq; self.ms = 0.0; self.dir = 0; self.lr = 0; self.sp = 0; self.a = []
        self.ret = None; self.ret4 = None; self.rms = None; self.mem = {}; self.buf = []


def parse(path):
    ev = {}; counts = {}
    for line in open(path):
        p = line.split()
        if not p or p[0] == '#':
            continue
        if p[0] == 'E':
            e = Ev(int(p[1])); e.ms = float(p[2]); e.dir = int(p[3], 16); e.lr = int(p[4], 16)
            e.sp = int(p[5], 16); e.a = [int(x, 16) for x in p[6:14]]; ev[e.seq] = e
        elif p[0] == 'R' and int(p[1]) in ev:
            e = ev[int(p[1])]; e.rms = float(p[2]); e.ret = int(p[4], 16); e.ret4 = int(p[5], 16)
        elif p[0] == 'M' and int(p[1]) in ev:
            ev[int(p[1])].mem[p[2]] = bytes.fromhex(p[4])
        elif p[0] == 'B' and int(p[1]) in ev:
            ev[int(p[1])].buf.append((float(p[2]), int(p[4]), int(p[5], 16)))
        elif p[0] == 'N':
            counts[int(p[1], 16)] = int(p[2])
    return [ev[k] for k in sorted(ev)], counts


class Iso:
    def __init__(self, path):
        self.f = open(path, 'rb')
        boot = self.read(0, 0x440)
        assert boot[:6] == b'GG4E08', 'no es la ISO de GG4E08'
        fst_off, fst_size = struct.unpack('>II', boot[0x424:0x42C])
        fst = self.read(fst_off, fst_size)
        n = struct.unpack('>I', fst[8:12])[0]
        names = fst[n * 12:]
        self.files = {}
        for i in range(1, n):
            flags_name, off, size = struct.unpack('>III', fst[i * 12:i * 12 + 12])
            if flags_name >> 24 == 0:
                no = flags_name & 0xFFFFFF
                self.files[names[no:names.index(b'\0', no)].decode('latin1')] = (off, size)

    def read(self, off, n):
        self.f.seek(off); return self.f.read(n)


def be32(b, o):
    return struct.unpack('>I', b[o:o + 4])[0]


def cstr(b):
    return b.split(b'\0')[0].decode('latin1')


def code(a):
    return 0x80003100 <= a < 0x80400000


def hash_ector(data):
    """HashEctor de Dolphin (Common/Hash.cpp): con él nombra los microcódigos del DSP."""
    crc = 0
    for b in data:
        crc ^= b
        crc = ((crc << 3) | (crc >> 29)) & 0xFFFFFFFF
    return crc


def dol_read(iso, addr, n):
    off = be32(iso.read(0x420, 4), 0)  # posición de main.dol en el disco (boot.bin 0x420)
    h = iso.read(off, 0xD8)
    for i in range(18):
        o, a, s = be32(h, i * 4), be32(h, 0x48 + i * 4), be32(h, 0x90 + i * 4)
        if s and a <= addr and addr + n <= a + s:
            return iso.read(off + o + addr - a, n)
    return b''


def main():
    trace, iso_path = sys.argv[1], sys.argv[2]
    evs, counts = parse(trace)
    iso = Iso(iso_path)
    by = collections.defaultdict(list)
    for e in evs:
        by[e.dir].append(e)
    out = []

    def ok(name, addr, why):
        out.append('%s %08X %s' % (name, addr, why))

    # DVDOpen(const char*, DVDFileInfo*): la ruta es un fichero de la FST, devuelve TRUE y deja en
    # DVDFileInfo.length el tamaño de ese fichero. ModernGekko monta el disco desde extracted/ con
    # su propia disposición, así que startAddr no es el de la ISO: solo se exige que cada fichero
    # tenga siempre el mismo startAddr y que no lo comparta con otro.
    A = 0x8020D1EC; calls = by[A]; good = 0; start_of = {}; name_of = {}
    for e in calls:
        name = cstr(e.mem.get('r3', b'')).lstrip('/')
        fi = e.mem.get('Re4')
        if name in iso.files and e.ret == 1 and fi and be32(fi, 0x34) == iso.files[name][1]:
            st = be32(fi, 0x30)
            if start_of.setdefault(name, st) == st and name_of.setdefault(st, name) == name:
                good += 1
    if calls and good == len(calls):
        ok('DVDOpen', A, 'traza: %d llamadas; cada ruta es un fichero de la FST, devuelve TRUE y '
           'DVDFileInfo.length (0x34) = tamaño del fichero; startAddr (0x30) fijo por fichero' % good)

    # DVDReadAsyncPrio(fi, addr, len, offset, callback, prio): devuelve TRUE al momento y el búfer
    # acaba con los bytes del fichero abierto con ese DVDFileInfo (por startAddr), desde offset;
    # los datos llegan después de volver.
    A = 0x8020D4FC; calls = by[A]; good = late = 0; reads = []
    for e in calls:
        fi = e.mem.get('r3')
        if not fi or e.ret != 1 or not code(e.a[4]):
            continue
        name = name_of.get(be32(fi, 0x30))
        if name is None:
            continue
        foff, flen = iso.files[name]
        n = min(e.a[2], HASH_BYTES)
        want = fnv(iso.read(foff + e.a[3], n)) if e.a[3] + e.a[2] <= flen else None
        hit = next((t for t, _, h in e.buf if h == want), None)
        if want is not None and hit is not None:
            good += 1
            late += hit > e.rms
            reads.append((e, hit))
    if calls and good == len(calls) and late:
        ok('DVDReadAsyncPrio', A, 'traza: %d lecturas; devuelve TRUE, el 5.º argumento es código y '
           'el búfer acaba con los bytes de ese fichero de la ISO desde offset (%d llegan '
           'después de volver)' % (good, late))

    # DVDGetCommandBlockStatus(block): el bloque es el DVDFileInfo de una lectura asíncrona y
    # devuelve su campo state (DVDCommandBlock 0x0C; DVD_STATE_END 0, DVD_STATE_BUSY 1, dvd.h).
    A = 0x8020F7D0; calls = by[A]; read_fis = {r.a[0] for r, _ in reads}; good = 0
    states = collections.Counter()
    for e in calls:
        b = e.mem.get('r3')
        if b and e.a[0] in read_fis and e.ret == be32(b, 0x0C):
            good += 1
            states[e.ret] += 1
    if calls and good == len(calls) and len(states) > 1:
        ok('DVDGetCommandBlockStatus', A, 'traza: %d llamadas sobre el DVDFileInfo de una lectura '
           'asíncrona; devuelve su campo state (0x0C): %s' % (good, ', '.join(
               '%d×%d' % (n, st) for st, n in sorted(states.items()))))

    # DVDInquiryAsync(block, info, callback): devuelve TRUE y deja el bloque con la orden
    # DVD_COMMAND_INQUIRY (14, dvd.h), 32 bytes (sizeof(DVDDriveInfo)), addr = info y callback
    # (DVDCommandBlock: command 0x08, length 0x14, addr 0x18, callback 0x28).
    A = 0x8020F6BC; calls = by[A]; good = 0
    for e in calls:
        b = e.mem.get('Re3')
        if (b and e.ret == 1 and code(e.a[2]) and be32(b, 0x08) == 14 and be32(b, 0x14) == 32
                and be32(b, 0x18) == e.a[1] and be32(b, 0x28) == e.a[2]):
            good += 1
    if calls and good == len(calls):
        ok('DVDInquiryAsync', A, 'traza: %d llamada%s (desde %08X); devuelve TRUE y deja el bloque '
           'con la orden 14 (DVD_COMMAND_INQUIRY), 32 bytes, addr = info y el callback recibido' % (
               good, '' if good == 1 else 's', calls[0].lr - 4))

    # GXSetDrawDoneCallback(cb) y GXDrawDone(): la primera devuelve el callback anterior y el que
    # registra se ejecuta después exactamente una vez dentro de cada GXDrawDone (que espera al fin
    # de dibujo). El callback del juego se traza aparte (8025479C, direcciones.txt).
    S, D, CB = 0x80227454, 0x802271C0, 0x8025479C
    sets = by[S]; dds = [e for e in by[D] if e.rms is not None]; cbs = by[CB]
    prev = 0; good = 0
    for e in sets:
        good += code(e.a[0]) and e.ret == prev
        prev = e.a[0]
    if sets and good == len(sets) and cbs and all(e.a[0] == CB for e in sets[-1:]):
        hi = max(e.rms for e in dds) if dds else 0
        inside = [c for c in cbs if c.ms <= hi]
        per = [sum(1 for c in inside if e.ms <= c.ms <= e.rms) for e in dds]
        if dds and inside and all(n == 1 for n in per) and all(any(e.ms <= c.ms <= e.rms for e in dds) for c in inside):
            lrs = sorted({'%08X' % c.lr for c in inside})
            ok('GXSetDrawDoneCallback', S, 'traza: %d llamada%s; devuelve el callback anterior y el que '
               'registra (%08X) se ejecuta una vez dentro de cada GXDrawDone (%d de %d, desde %s)' % (
                   len(sets), '' if len(sets) == 1 else 's', CB, len(dds), len(dds), ', '.join(lrs)))
            ok('GXDrawDone', D, 'traza: %d llamadas; en cada una se ejecuta una vez el callback de fin de '
               'dibujo registrado con GXSetDrawDoneCallback (%08X): vuelve tras el fin de dibujo' % (len(dds), CB))

    # VISetPreRetraceCallback(cb): devuelve el anterior, y el callback que registra se ejecuta a
    # unos 60 por segundo (el retrazado vertical de NTSC). El del juego se traza aparte (80254320).
    S, CB = 0x802108F8, 0x80254320
    sets = by[S]; cbs = by[CB]
    prev = 0; good = 0
    for e in sets:
        good += code(e.a[0]) and e.ret == prev
        prev = e.a[0]
    if sets and good == len(sets) and sets[-1].a[0] == CB and len(cbs) > 100:
        # Con el reloj del PC: los últimos 200 intervalos, porque durante la carga la ejecución con
        # ganchos va por debajo del tiempo real.
        t = [c.ms for c in cbs][-201:]
        rate = (len(t) - 1) / (t[-1] - t[0]) * 1000.0
        if 59.0 <= rate <= 61.0:
            ok('VISetPreRetraceCallback', S, 'traza: %d llamada%s; devuelve el callback anterior y el que '
               'registra (%08X) se ejecuta %.2f veces por segundo (retrazado), desde %s' % (
                   len(sets), '' if len(sets) == 1 else 's', CB, rate,
                   ', '.join(sorted({'%08X' % c.lr for c in cbs}))))

    # __OSReadROM(buf, len, offset): lee la ROM del IPL. Todas las llamadas devuelven TRUE, son de
    # como mucho 256 bytes y, juntas, cubren seguido lo que pide ReadFont (80202B44): 0x3000 bytes
    # desde 0x1FCF00 (fuente ANSI, 80202B98-80202BA8) o 0x4D000 desde 0x1AFF00 (SJIS,
    # 80202B7C-80202B90); son las posiciones de las dos fuentes en EXI_DeviceIPL.cpp:129-130 de
    # Dolphin.
    A = 0x8020562C; calls = [e for e in by[A] if e.rms is not None]
    if calls and all(e.ret == 1 and 0 < e.a[1] <= 256 for e in calls):
        pos = None; seguidas = True; ini = calls[0].a[2]
        for e in calls:
            seguidas &= pos is None or e.a[2] == pos
            pos = e.a[2] + e.a[1]
        if seguidas and (ini, pos) in ((0x1FCF00, 0x1FFF00), (0x1AFF00, 0x1FCF00)):
            ok('__OSReadROM', A, 'traza: %d llamadas desde %s; trozos de hasta 256 bytes seguidos de '
               '%06X a %06X (fuente %s de la ROM del IPL) y todas devuelven TRUE' % (
                   len(calls), ', '.join(sorted({'%08X' % (e.lr - 4) for e in calls})), ini, pos - 1,
                   'ANSI' if ini == 0x1FCF00 else 'SJIS'))

    # DVDInit: no se llama a DVDOpen ni a ninguna lectura antes de la primera llamada.
    A = 0x8020D798
    if by[A]:
        first = by[A][0].seq
        dvd = [e for d in (0x8020D1EC, 0x8020D4FC, 0x8020D5EC, 0x8020F7D0) for e in by[d]]
        if dvd and all(e.seq > first for e in dvd):
            ok('DVDInit', A, 'traza: primera llamada (desde %08X) antes de toda DVDOpen, lectura o '
               'consulta de estado' % by[A][0].lr)

    # __OSSetInterruptHandler(interrupt, handler): devuelve el manejador anterior de esa
    # interrupción; la del botón de reset (22) recibe __OSResetSWInterruptHandler (80204BA0).
    A = 0x80203800; calls = by[A]; last = {}; good = 0; rsw = False
    for e in calls:
        i, h = e.a[0], e.a[1]
        if i < 32 and (h == 0 or code(h)) and e.ret == last.get(i, 0):
            good += 1
        last[i] = h
        rsw |= i == 22 and h == 0x80204BA0
    if calls and good == len(calls):
        ok('__OSSetInterruptHandler', A, 'traza: %d llamadas; cada una devuelve el manejador '
           'anterior de esa interrupción%s' % (good, '; la 22 (__OS_INTERRUPT_PI_RSW) recibe '
           '80204BA0, __OSResetSWInterruptHandler por orden' if rsw else ''))

    # __OSUnlockSramEx(BOOL commit): cada llamada cierra un __OSLockSramEx (8020523C, estado C)
    # que devolvió puntero, sin otro desbloqueo en medio; devuelve TRUE.
    A = 0x802055F8; calls = by[A]
    seq = sorted([(e.seq, 'L', e) for e in by[0x8020523C]] + [(e.seq, 'U', e) for e in calls])
    open_ = False; good = 0
    for _, k, e in seq:
        if k == 'L':
            open_ = e.ret not in (None, 0)
        else:
            good += open_ and e.a[0] in (0, 1) and e.ret == 1
            open_ = False
    if calls and good == len(calls):
        ok('__OSUnlockSramEx', A, 'traza: %d llamadas, cada una tras un __OSLockSramEx que '
           'devolvió la SRAM, con commit 0/1, y devuelve TRUE' % good)

    # OSCreateAlarm(OSAlarm*): deja handler (0x00) y tag (0x04) a 0, y el mismo puntero llega
    # luego a OSSetAlarm (801FF888, estado C).
    A = 0x801FF628; calls = by[A]; good = paired = 0
    sets = by[0x801FF888]
    for e in calls:
        al = e.mem.get('Re3')
        if al and be32(al, 0) == 0 and be32(al, 4) == 0:
            good += 1
            paired += any(s.a[0] == e.a[0] and s.seq > e.seq for s in sets)
    if calls and good == len(calls) and paired:
        ok('OSCreateAlarm', A, 'traza: %d llamadas dejan handler y tag a 0; %d de esas alarmas '
           'llegan después a OSSetAlarm' % (good, paired))

    # SISetCommand(chan, command): canal 0-3 y la orden de sondeo del mando de GameCube
    # (0x40 = CMD_DIRECT en SI_DeviceGCController.h de Dolphin).
    A = 0x8020A0D8; calls = by[A]
    if calls and all(e.a[0] < 4 and e.a[1] >> 16 == 0x40 for e in calls):
        ok('SISetCommand', A, 'traza: %d llamadas con canal 0-3 y orden 0x%06X (0x40 = CMD_DIRECT '
           'del mando de GameCube en Dolphin)' % (len(calls), calls[0].a[1]))

    # u32 PADRead(PADStatus status[4]) (pad.h: PADStatus de 12 bytes, err en 0x0A): cada canal
    # queda con un error de PAD (0, -1, -2 o -3) y, si no es 0, con sus 10 primeros bytes a 0. El
    # resultado es una máscara de canales con motor (PAD_CHAN0_BIT >> canal), solo de canales con
    # mando. ModernGekko tiene un mando estándar en el puerto 0 y nada en los otros tres.
    A = 0x8021379C; calls = [e for e in by[A] if e.rms is not None]; good = 0; leidas = 0
    for e in calls:
        st = e.mem.get('Re3')
        if not st or e.ret & 0x0FFFFFFF:
            continue
        errs = [struct.unpack('b', st[c * 12 + 10:c * 12 + 11])[0] for c in range(4)]
        good += (all(x in (0, -1, -2, -3) for x in errs)
                 and all(x == 0 or st[c * 12:c * 12 + 10] == bytes(10) for c, x in enumerate(errs))
                 and all(errs[c] in (0, -3) for c in range(4) if e.ret & (0x80000000 >> c)))
        leidas += errs == [0, -1, -1, -1] and e.ret == 0x80000000
    if calls and good == len(calls) and leidas > len(calls) // 2:
        ok('PADRead', A, 'traza: %d llamadas desde %s; deja un PADStatus por canal con su error de PAD y '
           'devuelve la máscara de canales con motor; en %d, mando en el puerto 0 (err 0, máscara '
           '80000000) y ninguno en los demás (err -1)' % (
               len(calls), ', '.join(sorted({'%08X' % (e.lr - 4) for e in calls})), leidas))

    # ---- AX ----
    # El gancho de una función a la que se llega con un bl que sigue el JIT no salta, así que las
    # internas de AX se reconocen por las llamadas que hacen a funciones ya confirmadas (estado C):
    # la dirección de vuelta (lr) cae dentro del cuerpo de la función.
    def desde(dirs, ini, fin):
        return sorted((e for d in dirs for e in by[d] if ini < e.lr <= fin), key=lambda e: e.seq)

    REG, INITDMA, ADDTASK, MAIL = 0x802145F0, 0x80214634, 0x8021C744, 0x8021C664

    # Veces por segundo en tiempo del juego: totales de toda la ejecución frente a los retrazados
    # (80254320, uno por campo, 59,94 Hz en NTSC). No depende de lo rápido que vaya el PC.
    def por_segundo(total):
        return total / counts[0x80254320] * 60000 / 1001 if counts.get(0x80254320) else 0.0

    # __AXOutInitDSP(): su DSPAddTask lleva en iram_mmem_addr (DSPTaskInfo 0x0C) y iram_length (0x10)
    # el microcódigo de AX; el hash de esos bytes del DOL es el que Dolphin conoce como AX.
    A = 0x802180DC; tasks = desde([ADDTASK], A, 0x802181A8); ucode = 0
    if len(tasks) == 1 and tasks[0].mem.get('r3'):
        t = tasks[0].mem['r3']; ua, ul = be32(t, 0x0C), be32(t, 0x10)
        ucode = hash_ector(dol_read(iso, ua, ul))
        if ucode == 0xE2136399:
            ok('__AXOutInitDSP', A, 'traza: su única DSPAddTask (desde %08X) carga el microcódigo de '
               '%08X (0x%X bytes), HashEctor %08X: AX en UCodes.cpp de Dolphin' % (
                   tasks[0].lr - 4, ua, ul, ucode))

    # __AXOutInit(): registra el callback de AI y prepara el DMA con un bloque de 640 bytes (5 ms a
    # 32 kHz en estéreo de 16 bits). Su AIStartDMA (80218530) no se puede ver: el JIT sigue ese bl.
    A = 0x802181A8; FIN = 0x80218548
    r, d = (desde([x], A, FIN) for x in (REG, INITDMA))
    if (len(r) == len(d) == 1 and code(r[0].a[0]) and d[0].a[1] == 640
            and r[0].seq < d[0].seq):
        ok('__AXOutInit', A, 'traza: registra el callback de AI %08X (desde %08X), prepara el DMA '
           'con %d bytes (desde %08X), en ese orden y una sola vez' % (
               r[0].a[0], r[0].lr - 4, d[0].a[1], d[0].lr - 4))

    # AXInit(): una sola llamada, y todo el arranque de AX (las dos de arriba) ocurre dentro de ella.
    A = 0x80216D98; calls = by[A]
    if len(calls) == 1 and calls[0].rms is not None and ucode == 0xE2136399 and r and d:
        e = calls[0]
        if all(e.ms <= x.ms <= e.rms for x in (tasks[0], r[0], d[0])):
            ok('AXInit', A, 'traza: 1 llamada (desde %08X); el arranque completo de AX (microcódigo, '
               'callback de AI y DMA) ocurre entre su entrada y su vuelta' % (e.lr - 4))

    # __AXOutNewFrame(): cada vez envía al DSP dos correos, 0xBABE0180 (lista de órdenes de 0x180
    # palabras; MAIL_CMDLIST en AX.h de Dolphin) y la dirección de la lista, unas 200 por segundo.
    A = 0x80217DD8; NF = 0x80217F90; m = desde([MAIL], A, NF)
    m = m[:len(m) // 2 * 2]; pares = list(zip(m[::2], m[1::2]))
    if len(pares) > 100 and all(x.a[0] == 0xBABE0180 and x.lr == 0x80217E24 and y.lr == 0x80217E38
                                and 0x80000000 <= y.a[0] < 0x81800000 for x, y in pares):
        hz = por_segundo(counts[MAIL] / 2)
        if 195 <= hz <= 205:
            ok('__AXOutNewFrame', A, 'traza: %d veces, dos correos al DSP: BABE0180 (lista de órdenes de '
               'AX) y su dirección (%s), %.1f veces por segundo de juego' % (
                   len(pares), ', '.join('%08X' % v for v in sorted({y.a[0] for _, y in pares})), hz))

    # AXRegisterCallback(cb): el callback que recibe se ejecuta después desde __AXOutNewFrame, una vez
    # por ciclo de AX.
    A = 0x80218548; calls = by[A]; CB = 0x800EF390; cbs = by[CB]
    if (len(calls) == 1 and calls[0].a[0] == CB and len(cbs) > 100
            and all(c.lr == 0x80217E84 and c.seq > calls[0].seq for c in cbs)):
        hz = por_segundo(counts[CB])
        if 195 <= hz <= 205:
            ok('AXRegisterCallback', A, 'traza: 1 llamada con %08X, que después se ejecuta %.1f veces por '
               'segundo de juego desde 80217E80 (__AXOutNewFrame)' % (CB, hz))

    print('\n'.join(out))
    if '--resumen' in sys.argv:
        for a in sorted(counts):
            print('%08X %d' % (a, counts[a]), file=sys.stderr)


if __name__ == '__main__':
    main()
