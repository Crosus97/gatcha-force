#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Empareja cada fotograma volcado por el juego (bench.py --dump-frames) con una imagen del vídeo.

Uso: python3 -I tools/sofdec/match_dump.py <firmas de sfddec --sig> <volcado.gray> [--min-r 0.95]

<volcado.gray>: firmas de 32x24 en gris de los PNG volcados, en orden, sacadas con
  ffmpeg -start_number <primero> -i framedump_%d.png -vf scale=32:24:flags=area,format=gray \
         -f rawvideo - > volcado.gray

Cada fotograma volcado es una copia a XFB, una cada retrazo (59,94 Hz en tiempo emulado). La
búsqueda sigue el orden del vídeo: ventana alrededor de la última imagen emparejada, y
búsqueda completa si se pierde. Escribe por fotograma volcado: índice, imagen del vídeo, r.
Al final, la duración en retrazos de cada imagen mostrada y las imágenes que no se mostraron.
"""
import sys
from collections import Counter

W, H = 32, 24


def norm(v):
    m = sum(v) / len(v)
    d = [x - m for x in v]
    s = sum(x * x for x in d) ** 0.5 or 1.0
    return [x / s for x in d]


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def main():
    sigs, dump = sys.argv[1], sys.argv[2]
    min_r = float(sys.argv[sys.argv.index('--min-r') + 1]) if '--min-r' in sys.argv else 0.95
    vid = [norm([float(x) for x in l.split()]) for l in open(sigs)]
    raw = open(dump, 'rb').read()
    n = len(raw) // (W * H)
    prev = None
    rows = []
    for i in range(n):
        s = norm(list(raw[i * W * H:(i + 1) * W * H]))
        rng = range(len(vid)) if prev is None else range(max(0, prev - 5), min(len(vid), prev + 60))
        best, bj = -2.0, -1
        for j in rng:
            r = dot(s, vid[j])
            if r > best:
                best, bj = r, j
        if prev is not None and best < min_r:  # perdido: búsqueda completa
            for j in range(len(vid)):
                r = dot(s, vid[j])
                if r > best:
                    best, bj = r, j
        ok = best >= min_r
        if ok:
            prev = bj
        rows.append((i, bj if ok else -1, best))
        print('%5d %5d %.3f' % (i, bj if ok else -1, best))
    shown = [b for _, b, _ in rows if b >= 0]
    if not shown:
        return
    first = next(i for i, b, _ in rows if b >= 0)
    last = max(i for i, b, _ in rows if b >= 0)
    dur = Counter()
    cur, k = None, 0
    for _, b, _ in rows[first:last + 1]:
        if b == cur:
            k += 1
        else:
            if cur is not None and cur >= 0:
                dur[k] += 1
            cur, k = b, 1
    seen = set(shown)
    missing = [j for j in range(min(shown), max(shown) + 1) if j not in seen]
    print('# fotogramas volcados %d; con vídeo %d (del %d al %d); imágenes %d-%d' % (
        n, len(shown), first, last, min(shown), max(shown)))
    print('# retrazos por imagen mostrada: %s' % dict(sorted(dur.items())))
    print('# imágenes del rango no mostradas: %d' % len(missing))
    print('# retraso al final: imagen %d en el retrazo %d; a 29,97 fps tocaría la %.0f' % (
        rows[last][1], last - first, min(shown) + (last - first) * 29.97 / 59.94))


if __name__ == '__main__':
    main()
