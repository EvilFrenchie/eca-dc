#!/usr/bin/env python3
"""Which registers a PowerPC instruction reads and writes (the common forms), and whether a function
writes a register before reading it, scanning straight-line code from its entry in build/ram.bin.
Used by tools/sigfix.py to check hand-written signature overrides: a parameter the function
overwrites before any read is not a parameter (0x2C638, 0xCDDB0 and three more were given r3 by
mistake, and Ghidra then made their callers pass leftovers).
    python3 tools/regflow.py ADDR REG...      (e.g. 2C638 r3)"""
import os, struct, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
_RAM = None


def word(a):
    global _RAM
    if _RAM is None:
        _RAM = open(os.path.join(ROOT, "build", "ram.bin"), "rb").read()
    return struct.unpack(">I", _RAM[a:a + 4])[0] if 0 <= a <= len(_RAM) - 4 else None


def rw(w):
    """(reads, writes) as sets of 'rN' / 'fN', or None for an instruction not modelled"""
    op, d, a, b = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
    c = (w >> 6) & 31
    R = lambda *n: {f"r{x}" for x in n}
    F = lambda *n: {f"f{x}" for x in n}
    ra0 = R(a) if a else set()   # rA = 0 means the value 0 in addressing / addi
    if op in (14, 15):                     # addi, addis
        return ra0, R(d)
    if op in (7, 8, 12, 13):               # mulli, subfic, addic, addic.
        return R(a), R(d)
    if op in (10, 11):                     # cmpli, cmpi
        return R(a), set()
    if op in (24, 25, 26, 27, 28, 29):     # ori, oris, xori, xoris, andi., andis.: rA = rS op imm
        return R(d), R(a)
    if op in (20, 21, 23):                 # rlwimi, rlwinm, rlwnm
        return R(d) | (R(a) if op == 20 else set()) | (R(b) if op == 23 else set()), R(a)
    if op in (32, 34, 40, 42):             # lwz, lbz, lhz, lha
        return ra0, R(d)
    if op in (33, 35, 41, 43):             # update forms
        return R(a), R(d, a)
    if op == 46:                           # lmw
        return ra0, R(*range(d, 32))
    if op in (36, 38, 44):                 # stw, stb, sth
        return R(d) | ra0, set()
    if op in (37, 39, 45):
        return R(d, a), R(a)
    if op == 47:                           # stmw
        return R(*range(d, 32)) | ra0, set()
    if op in (48, 50):                     # lfs, lfd
        return ra0, F(d)
    if op in (49, 51):
        return R(a), F(d) | R(a)
    if op in (52, 54):                     # stfs, stfd
        return F(d) | ra0, set()
    if op in (53, 55):
        return F(d) | R(a), R(a)
    if op in (59, 63):                     # floating point
        xo10, xo5 = (w >> 1) & 0x3FF, (w >> 1) & 31
        if op == 63 and xo10 in (0, 32):   # fcmpu, fcmpo
            return F(a, b), set()
        if op == 63 and xo10 in (72, 40, 264, 136, 12, 14, 15):   # fmr fneg fabs fnabs frsp fctiw fctiwz
            return F(b), F(d)
        if op == 63 and xo10 == 583:       # mffs
            return set(), F(d)
        if op == 63 and xo10 in (70, 38, 64, 134, 711):   # mtfsb0/1, mcrfs, mtfsfi, mtfsf
            return F(b) if xo10 == 711 else set(), set()
        if xo5 in (28, 29, 30, 31):        # fmadd family: fA * fC +- fB
            return F(a, b, c), F(d)
        if xo5 == 25:                      # fmul: fA * fC
            return F(a, c), F(d)
        if xo5 in (18, 20, 21):            # fdiv, fsub, fadd
            return F(a, b), F(d)
        if xo5 in (22, 24, 26, 23):        # fsqrt, fres, frsqrte, fsel
            return F(a, b, c), F(d)
        return None
    if op == 31:
        xo = (w >> 1) & 0x3FF
        if xo in (0, 32):                  # cmp, cmpl
            return R(a, b), set()
        if xo in (28, 60, 124, 284, 316, 412, 444, 476, 24, 536, 792):   # logical / shifts: rA = rS op rB
            return R(d, b), R(a)
        if xo in (26, 922, 954, 824):      # cntlzw, extsh, extsb, srawi: rA = op rS
            return R(d), R(a)
        if xo in (266, 40, 8, 10, 136, 138, 235, 75, 11, 491, 459):   # add subf subfc addc subfe adde mullw mulhw mulhwu divw divwu
            return R(a, b), R(d)
        if xo in (104, 200, 202, 232, 234):   # neg, subfze, addze, subfme, addme
            return R(a), R(d)
        if xo in (23, 87, 279, 343, 534, 790):   # lwzx lbzx lhzx lhax lwbrx lhbrx
            return ra0 | R(b), R(d)
        if xo in (151, 215, 407, 662, 918):   # stwx stbx sthx stwbrx sthbrx
            return R(d, b) | ra0, set()
        if xo in (535, 599):               # lfsx, lfdx
            return ra0 | R(b), F(d)
        if xo in (663, 727, 983):          # stfsx, stfdx, stfiwx
            return F(d) | ra0 | R(b), set()
        if xo in (339, 19, 83, 371):       # mfspr, mfcr, mfmsr, mftb
            return set(), R(d)
        if xo in (467, 144, 146):          # mtspr, mtcrf, mtmsr
            return R(d), set()
        return None
    return None


def first_use(addr, reg, depth=0, seen=None):
    """'read' if some path from addr reads reg before writing it, 'write' if every path writes it
    first, None if that cannot be told (an unmodelled instruction, a computed branch, a path too
    long). Calls: the callee's own first use (a parameter can pass straight through)."""
    if seen is None:
        seen = set()
    results, todo = [], [addr]
    while todo:
        a = todo.pop()
        for _ in range(400):
            if a in seen:
                break   # a loop or a merge: that path was looked at already
            seen.add(a)
            w = word(a)
            if w is None:
                return None
            op = w >> 26
            if op == 18:   # b / bl
                d = w & 0x03FFFFFC
                if d & 0x02000000:
                    d -= 0x04000000
                t = (d if w & 2 else a + d) & 0xFFFFFFFF
                if w & 1:   # a call: what the callee does with reg first
                    if depth >= 3:
                        return None
                    r = first_use(t, reg, depth + 1, set())
                    if r is not None:
                        results.append(r)
                        break
                    return None
                a = t
                continue
            if op == 16:   # bc: both ways
                d = w & 0xFFFC
                if d & 0x8000:
                    d -= 0x10000
                t = (d if w & 2 else a + d) & 0xFFFFFFFF
                if w & 1:
                    return None
                todo.append(t)
                if ((w >> 21) & 0x14) == 0x14:
                    break
                a += 4
                continue
            if op == 19:   # blr / bctr / rfi: the path ends without using reg (a return value?)
                return None
            u = rw(w)
            if u is None:
                return None
            reads, writes = u
            if reg in reads:
                return "read"
            if reg in writes:
                results.append("write")
                break
            a += 4
        else:
            return None
    return "write" if results and all(r == "write" for r in results) else None


if __name__ == "__main__":
    addr = int(sys.argv[1], 16)
    for r in sys.argv[2:]:
        print(f"{addr:08X} {r}: {first_use(addr, r)}")
