#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Empareja las capturas del juego (bench.py --trace) con las imágenes del vídeo decodificadas.

Uso: python3 -I tools/sofdec/match.py <firmas de sfddec --sig> <carpeta del resultado de bench>
         [--fps 29.97] [--min-r 0.9]

Para cada captura de <resultado>/screens/NNNN.png (con su tiempo emulado en report.json,
`trace`), calcula una firma de luminancia de 32x24 y busca la imagen del vídeo con mayor
correlación. Si el vídeo avanza a su cadencia en tiempo emulado, `imagen - fps * t_emulado`
es constante: el script da ese desfase por captura y su dispersión. Las capturas que no se
parecen a ninguna imagen (r < --min-r: carga, menús) se descartan.

Sin dependencias: decodifica PNG de 8 bits RGB/RGBA con zlib.
"""
import json
import os
import struct
import sys
import zlib


def png_rgb(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n', path
    p, idat = 8, b''
    while p < len(d):
        n, t = struct.unpack('>I4s', d[p:p + 8])
        body = d[p + 8:p + 8 + n]
        if t == b'IHDR':
            w, h, depth, ctype = struct.unpack('>IIBB', body[:10])
            assert depth == 8 and ctype in (2, 6), (path, depth, ctype)
            bpp = 3 if ctype == 2 else 4
        elif t == b'IDAT':
            idat += body
        p += 12 + n
    raw = zlib.decompress(idat)
    stride = w * bpp
    out = bytearray(h * stride)
    prev = bytearray(stride)
    q = 0
    for y in range(h):
        f = raw[q]
        line = bytearray(raw[q + 1:q + 1 + stride])
        q += 1 + stride
        if f == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif f == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return w, h, bpp, out


def screen_sig(path):
    w, h, bpp, px = png_rgb(path)
    sig = []
    for cy in range(24):
        for cx in range(32):
            x0, x1 = cx * w // 32, (cx + 1) * w // 32
            y0, y1 = cy * h // 24, (cy + 1) * h // 24
            acc = 0
            for y in range(y0, y1, 2):
                row = y * w * bpp
                for x in range(x0, x1, 2):
                    i = row + x * bpp
                    acc += 299 * px[i] + 587 * px[i + 1] + 114 * px[i + 2]
            sig.append(acc / (((y1 - y0 + 1) // 2) * ((x1 - x0 + 1) // 2) * 1000))
    return sig


def norm(v):
    m = sum(v) / len(v)
    d = [x - m for x in v]
    s = sum(x * x for x in d) ** 0.5 or 1.0
    return [x / s for x in d]


def main():
    sigs_path, res = sys.argv[1], sys.argv[2]
    fps = float(sys.argv[sys.argv.index('--fps') + 1]) if '--fps' in sys.argv else 29.97
    min_r = float(sys.argv[sys.argv.index('--min-r') + 1]) if '--min-r' in sys.argv else 0.9
    frames = [norm([float(x) for x in l.split()]) for l in open(sigs_path)]
    trace = json.load(open(os.path.join(res, 'report.json')))['trace']
    rows = []
    for t in trace:
        png = os.path.join(res, 'screens', '%04d.png' % t['n'])
        if not os.path.exists(png):
            continue
        s = norm(screen_sig(png))
        best, bi = -2.0, -1
        for i, f in enumerate(frames):
            r = sum(a * b for a, b in zip(s, f))
            if r > best:
                best, bi = r, i
        ok = best >= min_r
        rows.append((t['n'], t['emu_s'], bi, best, ok))
        print('%4d  t_emu %7.3f  imagen %5d  r %.3f  %s' % (t['n'], t['emu_s'], bi, best,
                                                           'desfase %+.3f s' % (t['emu_s'] - bi / fps) if ok else '-'))
    good = [r for r in rows if r[4]]
    if len(good) >= 2:
        off = [r[1] - r[2] / fps for r in good]
        m = sum(off) / len(off)
        sd = (sum((o - m) ** 2 for o in off) / len(off)) ** 0.5
        n = len(good)
        # pendiente imagen / t_emulado por mínimos cuadrados
        mt = sum(r[1] for r in good) / n
        mi = sum(r[2] for r in good) / n
        slope = (sum((r[1] - mt) * (r[2] - mi) for r in good) /
                 (sum((r[1] - mt) ** 2 for r in good) or 1))
        print('emparejadas %d de %d; inicio del vídeo (t_emu - imagen/fps): media %.3f s, '
              'desviación %.3f s, mín %.3f, máx %.3f; cadencia ajustada %.3f imágenes por s emulado'
              % (n, len(rows), m, sd, min(off), max(off), slope))


if __name__ == '__main__':
    main()
