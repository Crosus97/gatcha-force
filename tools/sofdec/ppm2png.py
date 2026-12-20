#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convierte PPM (P6, 8 bits) a PNG sin dependencias.

Uso: python3 -I tools/sofdec/ppm2png.py <fichero.ppm> [...]  -> mismo nombre con .png
"""
import struct
import sys
import zlib


def chunk(tag, data):
    return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))


for fn in sys.argv[1:]:
    d = open(fn, 'rb').read()
    hdr, rest = d.split(b'\n', 1)
    _, w, h, _ = hdr.split()
    w, h = int(w), int(h)
    raw = b''.join(b'\0' + rest[y * w * 3:(y + 1) * w * 3] for y in range(h))
    png = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
           + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
    open(fn.rsplit('.', 1)[0] + '.png', 'wb').write(png)
