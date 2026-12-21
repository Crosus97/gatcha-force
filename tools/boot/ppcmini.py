#!/usr/bin/env python3
"""Decodificador mínimo de PowerPC (Gekko) para analizar código pequeño sin dependencias.

Solo conoce las instrucciones que hacen falta para seguir constantes y accesos a memoria:
addi/addis (li/lis), ori/oris, cargas y almacenamientos D-form, b/bl/bc, blr/bctr/bctrl,
mr/or, add, mtspr/mfspr y rlwinm. El resto sale como `.long 0x........`.

Uso como biblioteca: `decode(word, addr) -> (texto, info)`; `info` es un dict con los campos
que usan los análisis (op, rd, ra, imm, target, mem...).

Referencia de codificación: "IBM PowerPC Microprocessor Family: The Programming Environments
Manual for 32 and 64-bit Microprocessors" (v2.0, 2005), capítulo 8 (formatos D, I, B, XL, X).
"""
import struct


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


LOADS = {32: ("lwz", 4), 33: ("lwzu", 4), 34: ("lbz", 1), 35: ("lbzu", 1), 40: ("lhz", 2),
         41: ("lhzu", 2), 42: ("lha", 2), 48: ("lfs", 4), 50: ("lfd", 8)}
STORES = {36: ("stw", 4), 37: ("stwu", 4), 38: ("stb", 1), 39: ("stbu", 1), 44: ("sth", 2),
          45: ("sthu", 2), 52: ("stfs", 4), 54: ("stfd", 8)}
SPR_NAMES = {1: "xer", 8: "lr", 9: "ctr", 22: "dec", 26: "srr0", 27: "srr1", 268: "tbl",
             269: "tbu", 284: "tbl(w)", 285: "tbu(w)", 912: "gqr0", 920: "hid2", 1008: "hid0",
             1009: "hid1", 1017: "l2cr"}


def decode(w, addr):
    op = w >> 26
    rd = (w >> 21) & 31
    ra = (w >> 16) & 31
    rb = (w >> 11) & 31
    imm = w & 0xFFFF
    info = {"op": op, "rd": rd, "ra": ra, "rb": rb, "imm": imm}
    if op == 14:
        info["kind"] = "addi"
        if ra == 0:
            return f"li r{rd}, {s16(imm)}", info
        return f"addi r{rd}, r{ra}, {s16(imm)}", info
    if op == 15:
        info["kind"] = "addis"
        if ra == 0:
            return f"lis r{rd}, 0x{imm:X}", info
        return f"addis r{rd}, r{ra}, 0x{imm:X}", info
    if op == 24:
        info["kind"] = "ori"
        return f"ori r{ra}, r{rd}, 0x{imm:X}", info
    if op == 25:
        info["kind"] = "oris"
        return f"oris r{ra}, r{rd}, 0x{imm:X}", info
    if op in LOADS:
        name, size = LOADS[op]
        info.update(kind="load", size=size, name=name)
        reg = "f" if name.startswith("lf") else "r"
        return f"{name} {reg}{rd}, {s16(imm)}(r{ra})", info
    if op in STORES:
        name, size = STORES[op]
        info.update(kind="store", size=size, name=name)
        reg = "f" if name.startswith("stf") else "r"
        return f"{name} {reg}{rd}, {s16(imm)}(r{ra})", info
    if op == 18:
        li = w & 0x03FFFFFC
        if li & 0x02000000:
            li -= 0x04000000
        aa, lk = (w >> 1) & 1, w & 1
        target = (li if aa else addr + li) & 0xFFFFFFFF
        info.update(kind="b", target=target, lk=lk)
        return f"{'bl' if lk else 'b'} 0x{target:08X}", info
    if op == 16:
        bd = w & 0xFFFC
        if bd & 0x8000:
            bd -= 0x10000
        target = (addr + bd) & 0xFFFFFFFF
        info.update(kind="bc", target=target, lk=w & 1)
        return f"bc{'l' if w & 1 else ''} {rd},{ra}, 0x{target:08X}", info
    if op == 19:
        xo = (w >> 1) & 0x3FF
        if xo == 16:
            info["kind"] = "blr" if rd == 20 else "bclr"
            return ("blr" if rd == 20 else f"bclr {rd},{ra}") + ("l" if w & 1 else ""), info
        if xo == 528:
            info["kind"] = "bctr"
            return "bctrl" if w & 1 else "bctr", info
        if xo == 50:
            info["kind"] = "rfi"
            return "rfi", info
        if xo == 150:
            return "isync", info
    if op == 21:
        sh, mb, me = rb, (w >> 6) & 31, (w >> 1) & 31
        info["kind"] = "rlwinm"
        return f"rlwinm r{ra}, r{rd}, {sh}, {mb}, {me}", info
    if op == 31:
        xo = (w >> 1) & 0x3FF
        if xo == 444:
            info["kind"] = "or"
            if rd == rb:
                return f"mr r{ra}, r{rd}", info
            return f"or r{ra}, r{rd}, r{rb}", info
        if xo == 266:
            info["kind"] = "add"
            return f"add r{rd}, r{ra}, r{rb}", info
        if xo == 40:
            info["kind"] = "subf"
            return f"subf r{rd}, r{ra}, r{rb}", info
        if xo in (467, 339):
            spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
            name = SPR_NAMES.get(spr, str(spr))
            info.update(kind="mtspr" if xo == 467 else "mfspr", spr=spr)
            return (f"mtspr {name}, r{rd}" if xo == 467 else f"mfspr r{rd}, {name}"), info
        if xo == 23:
            info.update(kind="loadx", size=4)
            return f"lwzx r{rd}, r{ra}, r{rb}", info
        if xo == 151:
            info.update(kind="storex", size=4)
            return f"stwx r{rd}, r{ra}, r{rb}", info
        if xo == 0:
            return f"cmpw cr{rd >> 2}, r{ra}, r{rb}", info
        if xo == 32:
            return f"cmplw cr{rd >> 2}, r{ra}, r{rb}", info
    if op == 11:
        return f"cmpwi cr{rd >> 2}, r{ra}, {s16(imm)}", info
    if op == 10:
        return f"cmplwi cr{rd >> 2}, r{ra}, 0x{imm:X}", info
    info["kind"] = "?"
    return f".long 0x{w:08X}", info


def words(data, base):
    for i in range(0, len(data) - 3, 4):
        yield base + i, struct.unpack(">I", data[i:i + 4])[0]
