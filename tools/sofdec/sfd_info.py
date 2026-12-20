#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Inventario de los vídeos Sofdec de la ISO (docs/ANALISIS.md, "Vídeos Sofdec").

Uso: python3 -I tools/sofdec/sfd_info.py <iso> [--es <carpeta>]

Para cada SFD de los AFS: nombre interno (cabecera `SofdecStream` del stream 0xBF), si es
MPEG-1 o MPEG-2 (packs y extensiones de secuencia), resolución, cadencia, tipos de imagen,
datos de usuario de CRI (IDCPREC) y la cabecera ADX del audio.

Con --es escribe el vídeo elemental de cada SFD en <carpeta>/<afs>-<entrada>.m1v, para
tools/sofdec/sfddec. Son datos del juego: la carpeta tiene que quedar fuera del repo
(build/ ya lo está).
"""
import os
import struct
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sfd  # noqa: E402

RATES = {1: '23,976', 2: '24', 3: '25', 4: '29,97', 5: '30', 6: '50', 7: '59,94', 8: '60'}


def cri_user_data(v):
    """Pares etiqueta/valor de los datos de usuario de la primera secuencia.

    Formato observado: etiqueta de 8 bytes acabada en NUL y 8 dígitos ASCII; los bloques
    TMPGEXS...TMPGEXE envuelven a los demás (TMPGEXS lleva la longitud del bloque)."""
    i = v.find(b'\0\0\x01\xb3')
    j = v.find(b'\0\0\x01\xb2', i)
    k = v.find(b'\0\0\x01', j + 4)
    u = v[j + 4:k]
    out = []
    p = u.find(b'TMPGEXS')
    while 0 <= p and p + 16 <= len(u):
        tag = u[p:p + 8].rstrip(b'\0').decode('latin1')
        val = u[p + 8:p + 16].decode('latin1')
        out.append((tag, val))
        if tag == 'TMPGEXE':
            break
        if tag == 'TMPGEXS':
            p += 16
        else:
            p += 24  # etiqueta, longitud (8 dígitos) y valor (8 dígitos)
            out[-1] = (tag, u[p - 8:p].decode('latin1'))
    return out


def main():
    iso = sys.argv[1]
    es_dir = sys.argv[sys.argv.index('--es') + 1] if '--es' in sys.argv else None
    for afs, idx, off, size in sfd.find_sfd(iso):
        d = sfd.read_entry(iso, afs, idx)
        streams, pts, packs, mpeg2 = sfd.demux(d)
        print(f'== {afs} entrada {idx}: offset 0x{off:X}, {size} bytes, {packs} packs '
              f'({mpeg2} MPEG-2)')
        b = bytes(streams.get(0xBF, b''))
        i = b.find(b'SofdecStream')
        if i >= 0:
            print('   SofdecStream: nombre %r, fecha %r' % (b[i + 32:i + 44].decode('latin1').strip(),
                                                           b[i + 44:i + 56].decode('latin1')))
        v = bytes(streams[0xE0])
        i = v.find(b'\0\0\x01\xb3')
        h = v[i + 4:i + 12]
        w = (h[0] << 4) | (h[1] >> 4)
        ht = ((h[1] & 15) << 8) | h[2]
        br = (h[4] << 10 | h[5] << 2 | h[6] >> 6)
        types = Counter()
        j = v.find(b'\0\0\x01\x00')
        while j != -1:
            types['?IPBD'[(v[j + 5] >> 3) & 7]] += 1
            j = v.find(b'\0\0\x01\x00', j + 4)
        print('   vídeo: %dx%d, aspecto %d, %s fps, bitrate de cabecera %s, extensiones MPEG-2 '
              '(00 00 01 B5) %d, secuencias %d, GOP %d, imágenes %s (total %d)' % (
                  w, ht, h[3] >> 4, RATES.get(h[3] & 15, h[3] & 15),
                  'variable (0x3FFFF)' if br == 0x3FFFF else '%d bps' % (br * 400),
                  v.count(b'\0\0\x01\xb5'), v.count(b'\0\0\x01\xb3'), v.count(b'\0\0\x01\xb8'),
                  dict(types), sum(types.values())))
        print('   datos de usuario de CRI:', cri_user_data(v))
        if pts[0xE0]:
            print('   PTS vídeo %.3f-%.3f s; %d bytes de vídeo' % (
                min(pts[0xE0]) / 90000, max(pts[0xE0]) / 90000, len(v)))
        for sid in sorted(s for s in streams if 0xC0 <= s <= 0xDF):
            a = bytes(streams[sid])
            if a[:2] == b'\x80\x00':
                hoff = struct.unpack('>H', a[2:4])[0]
                sr, ns = struct.unpack('>II', a[8:16])
                print('   audio 0x%X: ADX tipo %d, bloque %d, %d bits, %d canales, %d Hz, %d muestras '
                      '(%.2f s), versión %d, %r' % (sid, a[4], a[5], a[6], a[7], sr, ns, ns / sr,
                                                   a[0x12], a[hoff - 2:hoff + 4]))
            else:
                print('   audio 0x%X: %s' % (sid, a[:16].hex()))
            if pts[sid]:
                print('   PTS audio %.3f-%.3f s' % (min(pts[sid]) / 90000, max(pts[sid]) / 90000))
        if es_dir:
            os.makedirs(es_dir, exist_ok=True)
            out = os.path.join(es_dir, '%s-%d.m1v' % (afs.rsplit('.', 1)[0], idx))
            with open(out, 'wb') as f:
                f.write(v)
            print('   ->', out)


if __name__ == '__main__':
    main()
