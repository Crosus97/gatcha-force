#!/usr/bin/env python3
"""Accesos a direcciones absolutas de un trozo de código PowerPC (apploader o una función del DOL).

Sigue constantes por registro (li/lis/addi/ori/mr) en orden lineal. Al llegar a un destino de
salto o tras un `bl` olvida lo que no sea seguro: en un destino, todo; tras `bl`, r0 y r3-r12
(volátiles en la ABI EABI de PowerPC). Imprime cada carga o almacenamiento cuya dirección se
conoce, con el valor almacenado si también se conoce.

Uso:
  lowmem.py apploader <iso>                  # código del apploader (desplazamiento 0x2440)
  lowmem.py dol <main.dol> <inicio> <fin>    # rango de direcciones del DOL
Opciones: --all para listar todas las instrucciones del rango.
"""
import struct
import sys

sys.path.insert(0, __import__("os").path.dirname(__file__))
from ppcmini import decode, words, s16  # noqa: E402


def load_apploader(iso):
    with open(iso, "rb") as f:
        f.seek(0x2440)
        h = f.read(0x20)
        entry, size, trailer = struct.unpack(">3I", h[16:28])
        f.seek(0x2460)
        code = f.read(size)
    # Boot_BS2Emu.cpp (Dolphin) lo copia a 0x81200000 y llama a la entrada.
    return 0x81200000, code, entry


def load_dol_range(path, start, end):
    d = open(path, "rb").read()
    for i in range(7):
        off, addr, size = (struct.unpack(">I", d[o + 4 * i:o + 4 * i + 4])[0] for o in (0, 0x48, 0x90))
        if size and addr <= start < addr + size:
            return start, d[off + start - addr:off + min(end, addr + size) - addr], None
    raise SystemExit(f"{start:08X} no está en una sección de texto")


def analyze(base, code, show_all):
    insts = list(words(code, base))
    targets = set()
    for a, w in insts:
        _, info = decode(w, a)
        if info.get("kind") in ("b", "bc") and base <= info["target"] < base + len(code):
            targets.add(info["target"])
    regs = {}
    for a, w in insts:
        if a in targets:
            regs = {}
            if show_all:
                print(f"{a:08X}:  <destino>")
        text, info = decode(w, a)
        k = info.get("kind")
        note = ""
        rd, ra, imm = info["rd"], info["ra"], info["imm"]
        if k in ("load", "store"):
            if ra == 0:
                ea = s16(imm) & 0xFFFFFFFF
            elif ra in regs:
                ea = (regs[ra] + s16(imm)) & 0xFFFFFFFF
            else:
                ea = None
            if ea is not None:
                val = ""
                if k == "store" and rd in regs and not info["name"].startswith("stf"):
                    val = f" = 0x{regs[rd]:08X}"
                note = f"  ; {'lee' if k == 'load' else 'ESCRIBE'} [{ea:08X}] ({info['size']} B){val}"
            if k == "load":
                regs.pop(rd, None)
            if info["name"].endswith("u") and ra in regs:
                regs[ra] = (regs[ra] + s16(imm)) & 0xFFFFFFFF
        elif k == "addi":
            if ra == 0:
                regs[rd] = s16(imm) & 0xFFFFFFFF
            elif ra in regs:
                regs[rd] = (regs[ra] + s16(imm)) & 0xFFFFFFFF
            else:
                regs.pop(rd, None)
        elif k == "addis":
            if ra == 0:
                regs[rd] = (imm << 16) & 0xFFFFFFFF
            elif ra in regs:
                regs[rd] = (regs[ra] + (s16(imm) << 16)) & 0xFFFFFFFF
            else:
                regs.pop(rd, None)
        elif k == "ori":
            if rd in regs:
                regs[ra] = regs[rd] | imm
            else:
                regs.pop(ra, None)
        elif k == "oris":
            if rd in regs:
                regs[ra] = regs[rd] | (imm << 16)
            else:
                regs.pop(ra, None)
        elif k == "or" and info["rd"] == info["rb"]:
            if rd in regs:
                regs[ra] = regs[rd]
            else:
                regs.pop(ra, None)
        elif k == "b" and info["lk"]:
            for r in [0] + list(range(3, 13)):
                regs.pop(r, None)
        elif k in ("rlwinm", "add", "subf", "mfspr", "?", "loadx"):
            dst = ra if k == "rlwinm" else rd
            regs.pop(dst, None)
            if k == "?":
                regs = {}
        if show_all or note:
            print(f"{a:08X}:  {w:08X}  {text:<32}{note}")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    show_all = "--all" in sys.argv
    if len(args) >= 2 and args[0] == "apploader":
        base, code, entry = load_apploader(args[1])
        print(f"apploader: base {base:08X}, {len(code)} bytes, entrada {entry:08X}")
    elif len(args) == 4 and args[0] == "dol":
        base, code, _ = load_dol_range(args[1], int(args[2], 16), int(args[3], 16))
    else:
        raise SystemExit(__doc__)
    analyze(base, code, show_all)


if __name__ == "__main__":
    main()
