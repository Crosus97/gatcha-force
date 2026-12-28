#!/usr/bin/env python3
"""Cuenta las texturas de afs_data.afs (TPL y HSD) desde la ISO del jugador. No escribe datos del juego.

  texturas.py ISO [ENTRADA...]

Una textura es única por formato, tamaño, datos y los colores de la paleta que usa, como en los nombres
de Dolphin y de aurora. Formatos: docs/ANALISIS.md, «Texturas: inventario y ampliación».
"""
import collections
import hashlib
import mmap
import struct
import sys

from afs import find_file, pieces

# formato GX: nombre, ancho y alto del bloque, bytes por bloque
FORMATS = {0: ("I4", 8, 8, 32), 1: ("I8", 8, 4, 32), 2: ("IA4", 8, 4, 32), 3: ("IA8", 4, 4, 32),
           4: ("RGB565", 4, 4, 32), 5: ("RGB5A3", 4, 4, 32), 6: ("RGBA8", 4, 4, 64), 8: ("C4", 8, 8, 32),
           9: ("C8", 8, 4, 32), 10: ("C14X2", 4, 4, 32), 14: ("CMPR", 8, 8, 32)}


def texture(data, fmt, w, h, offset, palette):
    """Clave de la textura, o None si no cabe. `palette`: (formato, entradas, posición)."""
    if fmt not in FORMATS or not (0 < w <= 1024 and 0 < h <= 1024):
        return None
    _, bw, bh, size = FORMATS[fmt]
    size *= ((w + bw - 1) // bw) * ((h + bh - 1) // bh)
    if offset + size > len(data):
        return None
    image = data[offset:offset + size]
    colors = b""
    if fmt in (8, 9, 10) and palette:
        if fmt == 8:
            used = {n for b in set(image) for n in (b & 15, b >> 4)}
        elif fmt == 9:
            used = set(image)
        else:
            used = {v & 0x3FFF for v in struct.unpack(f">{size // 2}H", image)}
        colors = data[palette[2] + 2 * min(used):palette[2] + 2 * max(used) + 2]
    return fmt, w, h, hashlib.sha1(image).digest(), hashlib.sha1(colors).digest()


def tpl(data):
    count, table = struct.unpack_from(">II", data, 4)
    for i in range(count):
        image, pal = struct.unpack_from(">II", data, table + 8 * i)
        h, w, fmt, offset = struct.unpack_from(">HHII", data, image)
        n, _, pal_fmt, pal_offset = struct.unpack_from(">HHII", data, pal) if pal else (0, 0, 0, 0)
        yield texture(data, fmt, w, h, offset, (pal_fmt, n, pal_offset) if pal else None)


def hsd(data):
    """Texturas de un archivo HSD, o None si no lo es. Se localizan por la tabla de recolocación."""
    if len(data) < 0x20:
        return None
    size, body, relocs, roots, externs = struct.unpack_from(">5I", data)
    if (not 0x20 < size <= len(data) or not relocs or body + relocs * 4 + 0x20 > size
            or not 0 < roots + externs < 200):
        return None
    pointers = struct.unpack_from(f">{relocs}I", data, 0x20 + body)
    if any(p + 4 > body for p in pointers):
        return None
    b, known = data[0x20:0x20 + body], set(pointers)
    u32 = lambda o: struct.unpack_from(">I", b, o)[0]
    images = {}  # HSD_ImageDesc: datos, ancho, alto, formato, mipmap, LOD mínimo y máximo
    for p in pointers:
        if p + 0x18 > body or known & {p + 4, p + 8, p + 12, p + 16, p + 20}:
            continue
        offset, w, h, fmt, mip, lo, hi = struct.unpack_from(">IHHIIff", b, p)
        if offset % 32 == 0 and mip <= 1 and 0 <= lo <= 10 and 0 <= hi <= 10 and texture(b, fmt, w, h, offset, None):
            images[p] = fmt, w, h, offset

    def palette(p):  # HSD_TlutDesc: datos, formato, nombre, entradas
        if p in known and p + 14 <= body:
            offset, fmt, _, n = struct.unpack_from(">IIIH", b, p)
            if fmt < 3 and 0 < n <= 16384 and offset + 2 * n <= body:
                return fmt, n, offset
        return None

    out, used = [], set()

    def add(p, pal):
        used.add(p)
        out.append(texture(b, *images[p], pal))

    for p in pointers:
        first = u32(p)
        if first in images and p >= 0x4C and p + 16 <= body and u32(p - 0x18) < 3 and u32(p - 0x14) < 3:
            add(first, palette(u32(p + 4)) if p + 4 in known else None)  # HSD_TObj + 0x4C
        if p + 4 in known and p + 12 <= body:  # HSD_TexAnim: tablas de imágenes y de paletas
            n, npal = struct.unpack_from(">HH", b, p + 8)
            if 0 < n <= 512 and first + 4 * n <= body and all(
                    first + 4 * k in known and u32(first + 4 * k) in images for k in range(n)):
                table = u32(p + 4)
                pals = [palette(u32(table + 4 * k)) for k in range(npal) if table + 4 * k in known]
                for k in range(n):
                    add(u32(first + 4 * k), pals[k] if k < len(pals) else pals[0] if pals else None)
    for p in images:
        if p not in used:
            add(p, None)
    return out


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    unique, total = {}, 0
    with open(sys.argv[1], "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as iso:
        base, _ = find_file(iso, b"afs_data.afs")
        count, = struct.unpack_from("<I", iso, base + 4)
        for i in map(int, sys.argv[2:]) if sys.argv[2:] else range(count):
            offset, size = struct.unpack_from("<II", iso, base + 8 + 8 * i)
            for _, _, data in pieces(iso[base + offset:base + offset + size]) if size else ():
                if data[:4] == b"\x00\x20\xaf\x30":
                    found, kind = list(tpl(data)), "TPL"
                else:  # el HSD puede ir detrás de una cabecera; en los modelos (00000100), a partir de 0x100
                    at, found = next(((o, t) for o in range(0, min(0x400, len(data)), 0x20)
                                      if (t := hsd(data[o:])) is not None), (0, []))
                    kind = "modelo" if data[:4] == b"\0\0\1\0" and at == 0x100 else "HSD"
                for key in filter(None, found):
                    total += 1
                    unique.setdefault(key, kind)
    sums = collections.defaultdict(lambda: [0, 0])
    for (fmt, w, h, _, _), kind in unique.items():
        for row in ((kind, FORMATS[fmt][0]), ("total", "")):
            sums[row][0] += 1
            sums[row][1] += w * h
    for (kind, name), (n, texels) in sorted(sums.items()):
        print(f"{kind:7} {name:7} {n:5}  {texels / 1e6:6.2f} Mtexel")
    print(f"{total} referencias")


if __name__ == "__main__":
    main()
