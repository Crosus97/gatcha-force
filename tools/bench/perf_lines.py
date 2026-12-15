# Perfil por líneas del módulo, pasos 2 y 3 (docs/ANALISIS.md, fase B, sección 6):
# IP de cada muestra → dirección virtual en el .so del módulo → línea del C con addr2line.
#
# Uso: python3 tools/bench/perf_lines.py <perf.data> <gGG4E08_recomp.so> <ips.txt> <dir> <etiqueta>
# - <ips.txt>: líneas "<muestras> <ip hex>" de las muestras del módulo en el hilo del juego.
#   Se obtiene en la Deck, junto al perf.data de deck-bench (fichero ips-module.txt).
# - <gGG4E08_recomp.so>: el mismo módulo que se perfiló, compilado con información de líneas
#   (variante o2g: -O2 -gline-tables-only).
# - Escribe <dir>/<etiqueta>-va.txt ("<muestras> <dirección>") y <dir>/<etiqueta>-lines.txt
#   (fichero:línea de cada dirección, en el mismo orden), que leen perf_cat.py y perf_attr.py.
#
# La base del módulo sale del registro MMAP2 del propio perf.data: no hace falta perf en el PC.
import os, struct, subprocess, sys

PERF_RECORD_MMAP, PERF_RECORD_MMAP2 = 1, 10


def mmaps(path, soname):
    """Mapeos (inicio, tamaño, desplazamiento en el fichero) de soname en perf.data."""
    d = open(path, 'rb').read()
    if d[:8] != b'PERFILE2':
        sys.exit('%s: no es un perf.data (PERFILE2)' % path)
    data_off, data_size = struct.unpack_from('<QQ', d, 40)
    out = []
    p, end = data_off, data_off + data_size
    while p + 8 <= end:
        typ, misc, size = struct.unpack_from('<IHH', d, p)
        if size == 0:
            break
        if typ == PERF_RECORD_MMAP2:
            _pid, _tid, start, length, pgoff = struct.unpack_from('<IIQQQ', d, p + 8)
            name = d[p + 8 + 32 + 24 + 8:p + size].split(b'\0')[0].decode(errors='replace')
        elif typ == PERF_RECORD_MMAP:
            _pid, _tid, start, length, pgoff = struct.unpack_from('<IIQQQ', d, p + 8)
            name = d[p + 8 + 32:p + size].split(b'\0')[0].decode(errors='replace')
        else:
            p += size
            continue
        if os.path.basename(name) == soname:
            out.append((start, length, pgoff))
        p += size
    return out


def load_segments(so):
    """Segmentos PT_LOAD del ELF: (desplazamiento en el fichero, dirección virtual, tamaño)."""
    d = open(so, 'rb').read()
    phoff, = struct.unpack_from('<Q', d, 32)
    phentsize, phnum = struct.unpack_from('<HH', d, 54)
    segs = []
    for i in range(phnum):
        typ, _flags, off, vaddr, _paddr, filesz = struct.unpack_from('<IIQQQQ', d, phoff + i * phentsize)
        if typ == 1:
            segs.append((off, vaddr, filesz))
    return segs


def main():
    if len(sys.argv) != 6:
        sys.exit(__doc__ or 'uso: perf_lines.py <perf.data> <so> <ips.txt> <dir> <etiqueta>')
    perf, so, ips, outdir, tag = sys.argv[1:6]
    maps = mmaps(perf, os.path.basename(so))
    if not maps:
        sys.exit('%s no aparece en los MMAP de %s' % (os.path.basename(so), perf))
    segs = load_segments(so)
    rows = []
    for line in open(ips):
        n, ip = line.split()
        ip = int(ip, 16)
        for start, length, pgoff in maps:
            if start <= ip < start + length:
                off = ip - start + pgoff
                break
        else:
            sys.exit('IP %x fuera del módulo' % ip)
        for soff, vaddr, filesz in segs:
            if soff <= off < soff + filesz:
                rows.append((n, off - soff + vaddr))
                break
        else:
            sys.exit('desplazamiento %x fuera de los segmentos del ELF' % off)
    os.makedirs(outdir, exist_ok=True)
    with open(os.path.join(outdir, tag + '-va.txt'), 'w') as f:
        for n, va in rows:
            f.write('%s 0x%x\n' % (n, va))
    res = subprocess.run(['addr2line', '-e', so], input=''.join('0x%x\n' % va for _, va in rows),
                         capture_output=True, text=True, check=True)
    lines = res.stdout.splitlines()
    assert len(lines) == len(rows)
    with open(os.path.join(outdir, tag + '-lines.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print('%s: %d direcciones, %d muestras' % (tag, len(rows), sum(int(n) for n, _ in rows)))


if __name__ == '__main__':
    main()
