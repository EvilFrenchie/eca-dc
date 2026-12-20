#!/usr/bin/env python3
"""Map the Model 3 PowerPC program: recursive-descent disassembly of crom from the reset and
exception vectors, with light constant tracking (lis/addi/ori into registers) so jumps
through ctr/lr resolve. Reports reachable code, functions (bl targets), jumps out of ROM
(code copied to RAM), hardware register accesses by device, and C++ class names.

Output goes to stdout as a summary; per-function details to build/ (gitignored). No
disassembly of the game's code is written into the repository.
    .venv/bin/python tools/ppcmap.py [gamedata/crom.bin]
"""
import collections
import os
import re
import struct
import sys

from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

CROM_BASE = 0xFF800000
# The boot code (FFF01510-FFF01560) clears RAM, copies 0x60000 words from FFC80000 (crom offset
# 0x480000) to RAM address 0, and jumps to 0x100: the game runs from that RAM image.
RAM_IMAGE = (0x00000000, 0x180000, 0x480000)  # (RAM address, size, crom offset)
_EXC = (0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700, 0x800, 0x900, 0xC00, 0xD00, 0x1000, 0x1100, 0x1200,
        0x1300, 0x1400)
VECTORS = [0xFFF00000 + v for v in _EXC] + list(_EXC)  # ROM vectors (boot) and the RAM image's

# PowerPC-visible devices (Supermodel Model3.cpp, Step 2.x)
DEVICES = [
    (0x00000000, 0x00800000, "main RAM"),
    (0x84000000, 0x84000040, "Real3D status"),
    (0x88000000, 0x89000000, "Real3D flush (frame trigger)"),
    (0x8C000000, 0x8C400000, "Real3D culling RAM (low)"),
    (0x8E000000, 0x8E100000, "Real3D culling RAM (high)"),
    (0x90000000, 0x90000100, "Real3D texture port"),
    (0x94000000, 0x94100000, "Real3D texture FIFO"),
    (0x98000000, 0x98400000, "Real3D polygon RAM"),
    (0x9C000000, 0x9D000000, "Real3D config"),
    (0xC2000000, 0xC2000100, "Real3D DMA"),
    (0xF0040000, 0xF0040040, "inputs/EEPROM"),
    (0xF0080000, 0xF0080008, "sound board MIDI"),
    (0xF00C0000, 0xF00E0000, "backup RAM"),
    (0xF0100000, 0xF0100040, "system regs (IRQ, CROM bank)"),
    (0xF0140000, 0xF0140100, "RTC"),
    (0xF0180000, 0xF01A0000, "security RAM"),
    (0xF01A0000, 0xF01A0040, "security regs"),
    (0xF1000000, 0xF1120000, "TileGen RAM"),
    (0xF1180000, 0xF1180100, "TileGen regs"),
    (0xFEC00000, 0xFEF00000, "MPC106 PCI config"),
    (0xFF000000, 0xFF800000, "banked CROM"),
    (0xFF800000, 0x100000000, "fixed CROM"),
]


def device(addr):
    if 0xFE000000 > addr >= 0xFE000000 - 0:
        pass
    for lo, hi, name in DEVICES:
        if lo <= addr < hi:
            return name
    a2 = addr
    if (addr >> 24) == 0xFE and addr < 0xFEC00000:  # FE pages mirror F0
        a2 = addr - 0x0E000000
        for lo, hi, name in DEVICES:
            if lo <= a2 < hi:
                return name + " (FE mirror)"
    return None


class Mapper:
    def __init__(self, rom):
        self.rom = rom
        self.md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        self.md.detail = False
        self.seen = set()
        self.funcs = set()
        self.out_of_rom = collections.Counter()
        self.hw = collections.defaultdict(collections.Counter)  # device -> function -> count
        self.unresolved = 0

    def rom_offset(self, a):
        if CROM_BASE <= a < CROM_BASE + len(self.rom):
            return a - CROM_BASE
        ram, size, off = RAM_IMAGE
        if ram <= a < ram + size:
            return off + (a - ram)
        return None

    def in_rom(self, a):
        """Code we can read: fixed CROM, or the program image copied to RAM."""
        return self.rom_offset(a) is not None

    def insn(self, a):
        off = self.rom_offset(a)
        return next(self.md.disasm(self.rom[off:off + 4], a), None)

    def run(self, entries):
        work = [(e, e) for e in entries]
        for e in entries:
            self.funcs.add(e)
        while work:
            addr, func = work.pop()
            self.block(addr, func, work)

    def block(self, a, func, work):
        regs = {}
        while self.in_rom(a) and a not in self.seen:
            self.seen.add(a)
            ins = self.insn(a)
            if ins is None:
                return
            m, ops = ins.mnemonic, ins.op_str
            parts = [p.strip() for p in ops.split(",")]
            imm = None
            if parts and re.fullmatch(r"-?0x[0-9a-f]+|-?\d+", parts[-1]):
                imm = int(parts[-1], 0)
            # constant tracking
            if m == "lis" and imm is not None:
                regs[parts[0]] = (imm << 16) & 0xFFFFFFFF
            elif m in ("addi", "ori", "addis") and imm is not None and parts[1] in regs:
                base = regs[parts[1]]
                v = {"addi": base + imm, "ori": base | (imm & 0xFFFF), "addis": base + (imm << 16)}[m]
                regs[parts[0]] = v & 0xFFFFFFFF
            elif m == "li" and imm is not None:
                regs[parts[0]] = imm & 0xFFFFFFFF
            elif m in ("mtctr", "mtlr") and parts[0] in regs:
                regs["ctr" if m == "mtctr" else "lr"] = regs[parts[0]]
            elif m in ("mtspr", "mtsrr0") and (m == "mtsrr0" or parts[0] in ("0x1a", "26")):
                src = parts[-1]
                if src in regs:
                    regs["srr0"] = regs[src]  # rfi target
            elif parts and parts[0].startswith("r") and m not in ("cmpw", "cmplw", "cmpwi", "cmplwi", "stw", "stb",
                                                                     "sth", "stwu", "stmw", "mtspr", "mtctr", "mtlr"):
                regs.pop(parts[0], None)
            # memory accesses through a tracked base register: d(rN)
            mm = re.search(r"(-?0x[0-9a-f]+|-?\d+)?\((r\d+)\)", ops)
            if mm and mm.group(2) in regs and m[0] in "ls":
                ea = (regs[mm.group(2)] + int(mm.group(1) or "0", 0)) & 0xFFFFFFFF
                dev = device(ea)
                if dev and dev not in ("fixed CROM",):
                    self.hw[dev][func] += 1
            # control flow
            if m in ("bl", "bla"):
                t = int(parts[-1], 0) & 0xFFFFFFFF
                if self.in_rom(t):
                    if t not in self.funcs:
                        self.funcs.add(t)
                        work.append((t, t))
                else:
                    self.out_of_rom[t] += 1
            elif m in ("b", "ba"):
                t = int(parts[-1], 0) & 0xFFFFFFFF
                if self.in_rom(t):
                    work.append((t, func))
                else:
                    self.out_of_rom[t] += 1
                return
            elif m.startswith("b") and m not in ("blr", "bctr", "bctrl", "blrl") and re.fullmatch(r"0x[0-9a-f]+", parts[-1]):
                t = int(parts[-1], 0) & 0xFFFFFFFF  # conditional branch
                if self.in_rom(t):
                    work.append((t, func))
            elif m in ("bctr", "bctrl", "blrl"):
                key = "ctr" if "ctr" in m else "lr"
                if key in regs:
                    t = regs[key]
                    if self.in_rom(t):
                        self.funcs.add(t)
                        work.append((t, t))
                    else:
                        self.out_of_rom[t] += 1
                else:
                    self.unresolved += 1
                if m == "bctr":
                    return
            elif m == "rfi":
                t = regs.get("srr0")  # start-up code enters C code this way (0x100 -> 0xD2FF4)
                if t is not None and self.in_rom(t) and t not in self.funcs:
                    self.funcs.add(t)
                    work.append((t, t))
                return
            elif m == "blr":
                return
            a += 4


def classes(rom):
    """Mangled C++ class names (GCC-style length-prefixed, e.g. 18SelectViewCtrlTask)."""
    out = set()
    for s in re.findall(rb"[0-9A-Za-z_]{6,}", rom):
        for mm in re.finditer(rb"(\d{1,2})([A-Za-z_][A-Za-z0-9_]*)", s):
            n = int(mm.group(1))
            name = mm.group(2)[:n]
            if len(name) == n and n >= 4 and name[:1].isupper():
                out.add(name.decode())
    return out


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "gamedata/crom.bin"
    rom = open(path, "rb").read()
    mp = Mapper(rom)
    mp.run(VECTORS)
    # C++ virtual calls: methods are only referenced from vtables and other pointer tables.
    # Any aligned word in the image that points at a function prologue is an entry point.
    ram, size, off = RAM_IMAGE
    prologue = {ram + i - off for i in range(off, off + size, 4) if rom[i:i + 2] == b"\x94\x21" and rom[i + 2] & 0x80}
    ptrs = set()
    for i in range(off, off + size, 4):
        v = struct.unpack(">I", rom[i:i + 4])[0]
        if v in prologue:
            ptrs.add(v)
    print(f"pointers to function prologues in the image: {len(ptrs)}")
    new = [p for p in ptrs if p not in mp.funcs]
    mp.funcs.update(new)
    mp.run(new)
    code_bytes = len(mp.seen) * 4
    print(f"reachable code: {code_bytes:,} bytes, "
          f"{len(mp.funcs)} functions, {mp.unresolved} unresolved indirect jumps")
    print(f"ROM range touched: {min(mp.seen):08X}-{max(mp.seen):08X}")
    if mp.out_of_rom:
        print("jumps/calls out of ROM (code in RAM?):")
        for t, n in mp.out_of_rom.most_common(12):
            print(f"  {t:08X} x{n}  {device(t) or '?'}")
    print("hardware accesses (device: functions, total):")
    for dev, fc in sorted(mp.hw.items(), key=lambda kv: -sum(kv[1].values())):
        print(f"  {dev:32s} {len(fc):4d} functions, {sum(fc.values()):5d} accesses")
    # prologue scan: functions the descent did not reach (code in RAM, or called through tables)
    ram, size, off = RAM_IMAGE
    prolog = [ram + i - off for i in range(off, off + size, 4) if rom[i:i + 2] == b"\x94\x21" and rom[i + 2] & 0x80]
    missed = [a for a in prolog if a not in mp.seen]
    print(f"program image: {size:#x} bytes at RAM {ram:#x} (crom +{off:#x})")
    print(f"stwu r1,-n(r1) prologues in the image: {len(prolog)}, not reached by the descent: {len(missed)}")
    cls = classes(rom)
    print(f"C++ class-like names: {len(cls)}; e.g. {', '.join(sorted(cls)[:25])}")
    os.makedirs("build", exist_ok=True)
    with open("build/ppcmap_functions.txt", "w") as f:
        for a in sorted(mp.funcs):
            f.write(f"{a:08X}\n")
    with open("build/ppcmap_hw.txt", "w") as f:
        for dev, fc in sorted(mp.hw.items()):
            for fn, n in fc.most_common():
                f.write(f"{dev}\t{fn:08X}\t{n}\n")
    with open("build/ppcmap_classes.txt", "w") as f:
        f.write("\n".join(sorted(cls)) + "\n")


if __name__ == "__main__":
    main()
