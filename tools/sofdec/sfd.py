# SPDX-License-Identifier: GPL-3.0-or-later
"""Acceso a los vídeos Sofdec (SFD) de la ISO de Gotcha Force, sin dependencias.

- `fst_files(iso)`: ficheros del FST del disco, con su offset y tamaño.
- `afs_entries(iso, nombre)`: tabla de un contenedor AFS de CRI (`AFS\\0`, número de entradas
  y pares offset/tamaño en little endian).
- `find_sfd(iso)`: entradas de los AFS que son SFD (pack MPEG-PS `00 00 01 BA` al principio).
- `read_entry(iso, afs, i)`: bytes de una entrada.
- `demux(datos)`: separa los streams de un SFD (MPEG-1 PS) y guarda los PTS.

Todo se lee de la ISO del jugador. Nada de lo que devuelve se guarda en el repo.
"""
import struct
from collections import defaultdict


def fst_files(iso):
    with open(iso, 'rb') as f:
        f.seek(0x424)
        fst_off, fst_size = struct.unpack('>II', f.read(8))
        f.seek(fst_off)
        fst = f.read(fst_size)
    n = struct.unpack('>I', fst[8:12])[0]
    strtab = n * 12
    out = {}
    for i in range(1, n):
        w0, a, b = struct.unpack('>III', fst[i * 12:i * 12 + 12])
        if w0 >> 24:
            continue  # carpeta (Gotcha Force no tiene)
        o = strtab + (w0 & 0xFFFFFF)
        name = fst[o:fst.index(b'\0', o)].decode('shift_jis', 'replace')
        out[name] = (a, b)
    return out


def afs_entries(iso, name):
    off, _ = fst_files(iso)[name]
    with open(iso, 'rb') as f:
        f.seek(off)
        hdr = f.read(8)
        if hdr[:4] != b'AFS\0':
            raise ValueError(f'{name} no es un AFS')
        n = struct.unpack('<I', hdr[4:])[0]
        tab = struct.unpack('<%dI' % (2 * n), f.read(8 * n))
    return off, [(tab[2 * i], tab[2 * i + 1]) for i in range(n)]


def read_entry(iso, afs, i):
    base, ents = afs_entries(iso, afs)
    o, s = ents[i]
    with open(iso, 'rb') as f:
        f.seek(base + o)
        return f.read(s)


def find_sfd(iso):
    """[(afs, entrada, offset en el AFS, tamaño)] de todas las entradas que empiezan por pack."""
    res = []
    for name in fst_files(iso):
        if not name.endswith('.afs'):
            continue
        base, ents = afs_entries(iso, name)
        with open(iso, 'rb') as f:
            for i, (o, s) in enumerate(ents):
                f.seek(base + o)
                if f.read(4) == b'\0\0\x01\xba':
                    res.append((name, i, o, s))
    return res


def _pts(t):
    return ((t[0] >> 1) & 7) << 30 | t[1] << 22 | (t[2] >> 1) << 15 | t[3] << 7 | t[4] >> 1


def demux(d):
    """Streams de un MPEG-1 PS: {id: bytes}, {id: [PTS]}, packs, packs MPEG-2.

    Del stream privado 2 (0xBF, donde va la cabecera `SofdecStream`) solo guarda los
    primeros 4 KiB."""
    streams = defaultdict(bytearray)
    pts = defaultdict(list)
    packs = mpeg2 = 0
    p = 0
    while p + 4 <= len(d):
        if d[p:p + 3] != b'\0\0\x01':
            p += 1
            continue
        sid = d[p + 3]
        if sid == 0xBA:
            packs += 1
            if d[p + 4] >> 6 == 1:
                mpeg2 += 1
                p += 14 + (d[p + 13] & 7)
            else:
                p += 12
            continue
        if sid == 0xB9:
            p += 4
            continue
        L = struct.unpack('>H', d[p + 4:p + 6])[0]
        body = d[p + 6:p + 6 + L]
        p += 6 + L
        if sid in (0xBB, 0xBE):
            continue
        if sid == 0xBF:
            if len(streams[sid]) < 4096:
                streams[sid] += body
            continue
        q = 0
        while body[q] == 0xFF:
            q += 1
        if body[q] >> 6 == 1:
            q += 2
        if body[q] >> 4 == 2:
            pts[sid].append(_pts(body[q:q + 5]))
            q += 5
        elif body[q] >> 4 == 3:
            pts[sid].append(_pts(body[q:q + 5]))
            q += 10
        elif body[q] == 0x0F:
            q += 1
        streams[sid] += body[q:]
    return streams, pts, packs, mpeg2
