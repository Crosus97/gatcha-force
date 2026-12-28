#!/usr/bin/env python3
"""Lista o extrae las piezas de afs_data.afs, ya descomprimidas, desde la ISO del jugador.

  afs.py ISO lista [ENTRADA...]
  afs.py ISO extrae CARPETA [ENTRADA...]   (son datos del juego: nunca dentro del repo)

Formato: docs/ANALISIS.md, «Paquetes y compresión de afs_data.afs».
"""
import mmap
import os
import struct
import sys

SECTOR = 0x800


def find_file(iso, name):
    fst, = struct.unpack_from(">I", iso, 0x424)
    count, = struct.unpack_from(">I", iso, fst + 8)
    names = fst + count * 12
    for k in range(1, count):
        head, offset, size = struct.unpack_from(">III", iso, fst + k * 12)
        start = names + (head & 0xFFFFFF)
        if not head >> 24 and iso[start:iso.find(b"\0", start)] == name:
            return offset, size
    raise SystemExit("La ISO no contiene " + name.decode())


def unpack(data):
    """Devuelve (datos, bytes leídos), o None si no es un flujo comprimido completo."""
    out, pos, end = bytearray(), 0, len(data) - 1
    while pos < end:
        control = data[pos] << 8 | data[pos + 1]
        pos += 2
        for bit in range(15, -1, -1):
            if pos >= end:
                return None
            if not control >> bit & 1:
                out += data[pos:pos + 2]
                pos += 2
                continue
            token = data[pos] << 8 | data[pos + 1]
            pos += 2
            length, back = token >> 11, (token & 0x7FF) * 2
            if not length:
                if pos >= end:
                    return None
                length = data[pos] << 8 | data[pos + 1]
                pos += 2
            if not back:
                return bytes(out), pos
            if back > len(out):
                return None
            length *= 2
            chunk = out[len(out) - back:][:length]
            out += (chunk * (length // len(chunk) + 1))[:length]
    return None


def pieces(entry):
    """Piezas de una entrada: (número, comprimida, datos)."""
    count = struct.unpack_from(">I", entry)[0] if len(entry) >= SECTOR else 0
    if 1 <= count <= 64:
        sizes = struct.unpack_from(f">{count}I", entry, 4)
        if (not any(s & ~0x40000FFF for s in sizes)
                and SECTOR * (1 + sum(s & 0xFFF for s in sizes)) == len(entry)):
            pos = SECTOR
            for k, s in enumerate(sizes):
                raw = entry[pos:pos + (s & 0xFFF) * SECTOR]
                pos += len(raw)
                if raw and s >> 30:
                    done = unpack(raw)
                    if not done:
                        raise ValueError(f"pieza {k}: compresión no reconocida")
                    yield k, True, done[0]
                elif raw:
                    yield k, False, raw
            return
    yield 0, False, entry


def main():
    if len(sys.argv) < 3 or sys.argv[2] not in ("lista", "extrae"):
        raise SystemExit(__doc__)
    rest = sys.argv[3:]
    folder = rest.pop(0) if sys.argv[2] == "extrae" and rest else None
    if sys.argv[2] == "extrae":
        if not folder:
            raise SystemExit(__doc__)
        os.makedirs(folder, exist_ok=True)
    with open(sys.argv[1], "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as iso:
        base, _ = find_file(iso, b"afs_data.afs")
        total, = struct.unpack_from("<I", iso, base + 4)
        for i in map(int, rest) if rest else range(total):
            offset, size = struct.unpack_from("<II", iso, base + 8 + 8 * i)
            if not size:
                continue
            for k, packed, data in pieces(iso[base + offset:base + offset + size]):
                print(i, k, len(data), "comprimida" if packed else "directa", data[:4].hex())
                if folder:
                    with open(os.path.join(folder, f"{i:04d}_{k:02d}.bin"), "wb") as out:
                        out.write(data)


if __name__ == "__main__":
    main()
