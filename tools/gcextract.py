#!/usr/bin/env python3
"""Extractor mínimo de discos GameCube (sin dependencias).

Uso: python3 tools/gcextract.py <ruta al ISO> <carpeta de salida>

Escribe sys/ (main.dol, boot.bin, bi2.bin, apploader.img, fst.bin) y files/.
El Makefile ya extrae con DolRecomp; esto sirve para inspeccionar el disco
sin compilar nada.
"""
import os
import struct
import sys


def main(iso, out):
    f = open(iso, "rb")

    def rd(o, n):
        f.seek(o)
        return f.read(n)

    hdr = rd(0, 0x440)
    gid = hdr[0:6].decode("ascii", "replace")
    ver = hdr[7]
    dol_off, fst_off, fst_size = struct.unpack(">III", hdr[0x420:0x42C])
    print("ID", gid, "rev", ver, "dol@", hex(dol_off), "fst@", hex(fst_off), "fstsize", fst_size)

    os.makedirs(os.path.join(out, "sys"), exist_ok=True)
    dh = rd(dol_off, 0x100)
    offs = struct.unpack(">18I", dh[0:72])
    sizes = struct.unpack(">18I", dh[0x90:0x90 + 72])
    dol_size = max(o + s for o, s in zip(offs, sizes) if s)
    open(os.path.join(out, "sys", "main.dol"), "wb").write(rd(dol_off, dol_size))
    open(os.path.join(out, "sys", "boot.bin"), "wb").write(hdr)
    open(os.path.join(out, "sys", "bi2.bin"), "wb").write(rd(0x440, 0x2000))
    apl_size = struct.unpack(">I", rd(0x2440 + 0x14, 4))[0]
    open(os.path.join(out, "sys", "apploader.img"), "wb").write(rd(0x2440, 0x20 + apl_size))

    fst = rd(fst_off, fst_size)
    open(os.path.join(out, "sys", "fst.bin"), "wb").write(fst)
    n = struct.unpack(">I", fst[8:12])[0]
    strtab = n * 12

    def name(o):
        e = fst.index(b"\0", strtab + o)
        return fst[strtab + o:e].decode("shift_jis", "replace")

    root = os.path.join(out, "files")
    os.makedirs(root, exist_ok=True)
    stack = [(n, root)]
    count = total = 0
    for i in range(1, n):
        while stack and i >= stack[-1][0]:
            stack.pop()
        w0, a, b = struct.unpack(">III", fst[i * 12:i * 12 + 12])
        p = os.path.join(stack[-1][1], name(w0 & 0xFFFFFF))
        if w0 >> 24:
            os.makedirs(p, exist_ok=True)
            stack.append((b, p))
            continue
        with open(p, "wb") as g:
            f.seek(a)
            left = b
            while left:
                c = f.read(min(left, 1 << 22))
                g.write(c)
                left -= len(c)
        count += 1
        total += b
    print("files", count, "bytes", total, "dol", dol_size)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
