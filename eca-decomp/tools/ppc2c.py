#!/usr/bin/env python3
"""Static recompiler: PowerPC (Model 3 program image) -> C.

Every function the mapper finds (tools/ppcmap.py: call targets, vectors, pointer tables) becomes a
C function `void f_XXXXXXXX(cpu_t *c)`. Its body is all code reachable from the entry through
branches (not calls); a branch to another function's entry becomes a tail call. Instructions are
decoded from the raw bits (not capstone's simplified mnemonics) and emitted as C over the CPU
state in runtime/cpu.h. Memory goes through the runtime's mem_* functions.

Control flow:
  bl X             c->lr = ret; f_X(c);
  blr / bclr       return (conditional forms test first)
  bctr             switch over the function's labels, else dispatch(c, ctr) and return
  bctrl / blrl     c->lr = ret; call_indirect(c, target)
  backward branch  IRQ_POLL(c) first, so busy-waits see interrupts

Output: build/gen/ppc_NN.c (functions), build/gen/ppc_funcs.h (prototypes), build/gen/ppc_table.c
(address -> function table for indirect calls). Generated code is game-derived and stays in build/.
    .venv/bin/python tools/ppc2c.py [gamedata/crom.bin]
"""
import collections
import re
import contextlib
import io
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ppcmap  # noqa: E402

ROM_PATH = sys.argv[1] if len(sys.argv) > 1 else "gamedata/crom.bin"
OUT = "build/gen"
FUNCS_PER_FILE = 150

rom = open(ROM_PATH, "rb").read()
RAM_BASE, RAM_SIZE, RAM_OFF = ppcmap.RAM_IMAGE


PATCHES = {0x4A45E4: 0x60000000}   # skip the cabinet network check (Supermodel's eca patch)


def word(a):
    if a < RAM_SIZE:
        o = RAM_OFF + a
        if o in PATCHES:
            return PATCHES[o]
    elif a >= ppcmap.CROM_BASE:
        o = a - ppcmap.CROM_BASE
    else:
        return None
    if o + 4 > len(rom):
        return None
    return struct.unpack(">I", rom[o:o + 4])[0]


def read_hot_list():
    """ECA_HOT_LIST=<file>: a port's hot functions (hex addresses, # comments), or none."""
    hot = set()
    path = os.environ.get("ECA_HOT_LIST")
    if path:
        for line in open(path):
            line = line.split("#")[0].strip()
            if line:
                hot.add(int(line, 16))
    return hot


def write_ram_image():
    """build/ram.bin: the program image as the boot ROM leaves it in RAM (CROM 0x480000-0x600000,
    with the patches), the input of the Ghidra project (tools/ghidra/EcaSetup.java)."""
    img = bytearray(rom[RAM_OFF:RAM_OFF + RAM_SIZE])
    for o, v in PATCHES.items():
        if RAM_OFF <= o < RAM_OFF + RAM_SIZE:
            img[o - RAM_OFF:o - RAM_OFF + 4] = struct.pack(">I", v)
    path = os.path.join(os.path.dirname(OUT), "ram.bin")
    if not os.path.exists(path) or open(path, "rb").read() != img:
        with open(path, "wb") as f:
            f.write(img)


def sext16(v):
    return v - 0x10000 if v & 0x8000 else v


def sext(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


# ---------------------------------------------------------------- function discovery
mp = ppcmap.Mapper(rom)
with contextlib.redirect_stdout(io.StringIO()):
    mp.run(ppcmap.VECTORS)
    prologue = {RAM_BASE + i - RAM_OFF for i in range(RAM_OFF, RAM_OFF + RAM_SIZE, 4)
                if rom[i:i + 2] == b"\x94\x21" and rom[i + 2] & 0x80}
    ptrs = {struct.unpack(">I", rom[i:i + 4])[0] for i in range(RAM_OFF, RAM_OFF + RAM_SIZE, 4)} & prologue
    new = [p for p in ptrs if p not in mp.funcs]
    mp.funcs.update(new)
    mp.run(new)
VALID_OPS = {7, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 23, 24, 25, 26, 27, 28, 29, 31} | set(range(32, 56)) | {59, 63}


def looks_like_code(t, n=8):
    """the first n words at t decode to plausible instructions (no zero words, valid opcodes),
    or end earlier in a blr / unconditional branch"""
    for k in range(n):
        o = RAM_OFF + t + 4 * k
        if not (0 <= t + 4 * k < RAM_SIZE):
            return False
        w = struct.unpack(">I", rom[o:o + 4])[0]
        if w == 0 or (w >> 26) not in VALID_OPS:
            return False
        if w == 0x4E800020 or ((w >> 26) == 18 and not w & 1):
            return True
    return True


# callbacks registered at run time: addresses built with lis + addi/ori that land on a prologue
# ("stwu r1,-N(r1)", "addi r1,r1,-N" or "mflr r0" first), e.g. main's vblank callback at 0xB55E0
def _is_prologue(t):
    if not (0x100 <= t < RAM_SIZE) or t & 3:
        return False
    _w = struct.unpack(">I", rom[RAM_OFF + t:RAM_OFF + t + 4])[0]
    _p = struct.unpack(">I", rom[RAM_OFF + t - 4:RAM_OFF + t])[0]
    return ((_w & 0xFFFF8000) == 0x94218000 or (_w & 0xFFFF8000) == 0x38218000 or _w == 0x7C0802A6
            or _p == 0x4E800020 or (_p >> 26 == 18 and not _p & 3) or _p == 0x4C000064)


with contextlib.redirect_stdout(io.StringIO()):
    _consts = set()
    for _a in range(0, RAM_SIZE - 4, 4):
        _w = struct.unpack(">I", rom[RAM_OFF + _a:RAM_OFF + _a + 4])[0]
        if (_w >> 26) != 15 or ((_w >> 16) & 31) != 0:   # lis rD, hi
            continue
        _rd, _hi = (_w >> 21) & 31, (_w & 0xFFFF) << 16
        for _b in range(_a + 4, min(_a + 32, RAM_SIZE - 4), 4):
            _w2 = struct.unpack(">I", rom[RAM_OFF + _b:RAM_OFF + _b + 4])[0]
            if (_w2 >> 26) in (14, 24) and ((_w2 >> 16) & 31) == _rd:
                _lo = _w2 & 0xFFFF
                _t = (_hi + (_lo - 0x10000 if (_w2 >> 26) == 14 and _lo & 0x8000 else _lo)) & 0xFFFFFFFF
                if (_w2 >> 26) == 24:
                    _t = _hi | _lo
                if _is_prologue(_t) and looks_like_code(_t):
                    _consts.add(_t)
                break
    _new = [t for t in _consts if t not in mp.funcs]
    mp.funcs.update(_new)
    mp.run(_new)

def _leaf(t):
    """a short leaf function: valid code reaching a blr within 8 instructions (e.g. 0x5EA10, a
    counter increment stored in a callback table right after data)"""
    for k in range(8):
        w = struct.unpack(">I", rom[RAM_OFF + t + 4 * k:RAM_OFF + t + 4 * k + 4])[0]
        if w == 0x4E800020:
            return True
        if (w >> 26) in (16, 18) or w == 0:
            return False
    return False


# function pointers stored in data (vtables, callback tables): any aligned word in the image that
# points at a function-like start which decodes as code
with contextlib.redirect_stdout(io.StringIO()):
    _ptrs = set()
    for _a in range(0, RAM_SIZE, 4):
        _t = struct.unpack(">I", rom[RAM_OFF + _a:RAM_OFF + _a + 4])[0]
        if 0x3000 <= _t < 0xD8000 and not _t & 3 and looks_like_code(_t) and (_is_prologue(_t) or _leaf(_t)):
            _ptrs.add(_t)
    _new = [t for t in _ptrs if t not in mp.funcs]
    mp.funcs.update(_new)
    mp.run(_new)

# computed-jump stubs: "mtlr r0; <insn>; blr" right after a blr is reached through "mtlr rX; blr"
# with a computed address (e.g. the PCI access-size tables at 0xD3464), which the mapper cannot see
_stubs = set()
for _a in range(4, RAM_SIZE - 8, 4):
    _w = struct.unpack(">I", rom[RAM_OFF + _a:RAM_OFF + _a + 4])[0]
    _p = _a - 4   # previous instruction, skipping padding nops
    while _p > 0 and struct.unpack(">I", rom[RAM_OFF + _p:RAM_OFF + _p + 4])[0] == 0x60000000:
        _p -= 4
    _prev = struct.unpack(">I", rom[RAM_OFF + _p:RAM_OFF + _p + 4])[0]
    if _w == 0x7C0803A6 and _prev == 0x4E800020 and (
            struct.unpack(">I", rom[RAM_OFF + _a + 8:RAM_OFF + _a + 12])[0] == 0x4E800020 or
            struct.unpack(">I", rom[RAM_OFF + _a + 4:RAM_OFF + _a + 8])[0] == 0x4E800020):
        _stubs.add(_a)
mp.funcs.update(_stubs)
# conditional calls (beql, bsol, ...: bc with LK=1) target functions the mapper does not record
for _a in list(mp.seen):
    if _a < RAM_SIZE:
        _w = struct.unpack(">I", rom[RAM_OFF + _a:RAM_OFF + _a + 4])[0]
        if (_w >> 26) == 16 and (_w & 1):
            _bd = _w & 0xFFFC
            _bd = _bd - 0x10000 if _bd & 0x8000 else _bd
            mp.funcs.add((_bd if _w & 2 else _a + _bd) & 0xFFFFFFFF)
# entries the mapper misses that other code reaches by jumps the drafts show as calls
# (decomp/extra-entries.txt: Ghidra's FUN_ targets, e.g. the boot routine 0x764C8)
_extra = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "decomp", "extra-entries.txt")
if os.path.exists(_extra):
    mp.funcs.update(int(l.split("#", 1)[0], 16) for l in open(_extra) if l.split("#", 1)[0].strip())
FUNCS = sorted(f for f in mp.funcs if f < RAM_SIZE or f >= ppcmap.CROM_BASE)   # RAM image + ROM handlers
FUNC_SET = set(FUNCS)

# ---------------------------------------------------------------- decoding helpers


def fields(w):
    return dict(op=w >> 26, rD=(w >> 21) & 31, rA=(w >> 16) & 31, rB=(w >> 11) & 31, rC=(w >> 6) & 31,
                xo10=(w >> 1) & 0x3FF, xo9=(w >> 1) & 0x1FF, xo5=(w >> 1) & 31, rc=w & 1, imm=w & 0xFFFF,
                sh=(w >> 11) & 31, mb=(w >> 6) & 31, me=(w >> 1) & 31)


def mask32(mb, me):
    if mb <= me:
        m = ((0xFFFFFFFF >> mb) & (0xFFFFFFFF << (31 - me))) & 0xFFFFFFFF
    else:
        m = ((0xFFFFFFFF >> mb) | (0xFFFFFFFF << (31 - me))) & 0xFFFFFFFF
    return m


def ra0(a):
    return "0" if a == 0 else f"c->r[{a}]"


def cond_expr(bo, bi):
    """C condition for bc BO, BI (CTR decrement emitted separately)"""
    parts = []
    if not bo & 4:
        parts.append("c->ctr == 0" if bo & 2 else "c->ctr != 0")
    if not bo & 16:
        bit = f"((c->cr >> {31 - bi}) & 1)"
        parts.append(bit if bo & 8 else f"!{bit}")
    return " && ".join(parts) if parts else "1"


def stfd_code(a, d):
    """stfd of fD: if the nearest earlier write to fD (same block, a few instructions back) is an
    fctiw/fctiwz, store its integer form (high word 0, low word the integer bits), which is what
    the 603 stores and what float-register builds need; otherwise a normal double store"""
    for k in range(1, 12):
        w = word(a - 4 * k)
        if w is None:
            break
        op = w >> 26
        if op in (16, 18) or (op == 19 and ((w >> 1) & 0x3FF) in (16, 528)):
            break   # block boundary
        if op in (59, 63) and ((w >> 21) & 31) == d and not (op == 63 and ((w >> 1) & 0x3FF) in (0, 32, 64)):
            if op == 63 and ((w >> 1) & 0x3FF) in (14, 15):
                return f"mem_w32(ea_, 0); mem_w32(ea_ + 4, FPR_INT_BITS(c->f[{d}]));"
            break
        if op in (48, 49, 50, 51) and ((w >> 21) & 31) == d:
            break
    return f"mem_wf64(ea_, c->f[{d}]);"


class Unsupported(Exception):
    pass


def emit_insn(a, w, labels, func):
    """C statements for the instruction at address a (word w). Returns (code, falls_through)."""
    f = fields(w)
    op, d, A, B, C = f["op"], f["rD"], f["rA"], f["rB"], f["rC"]
    simm, uimm = sext16(f["imm"]), f["imm"]
    rD, rA, rB = f"c->r[{d}]", f"c->r[{A}]", f"c->r[{B}]"
    rS = rD
    rc = f["rc"]
    nxt = (a + 4) & 0xFFFFFFFF

    def cr0(expr):
        return f" CR0_SET(c, (int32_t)({expr}));" if rc else ""

    def fcr1():
        return " CR1_FROM_FPSCR(c);" if rc else ""

    # ---- branches
    if op == 18:
        li = sext(w & 0x03FFFFFC, 26)
        t = (li if w & 2 else a + li) & 0xFFFFFFFF
        if w & 1:   # bl
            return f"c->lr = 0x{nxt:X}u; CALL_LOG(c, 0x{t:X}u); {call_to(t)} {unwind(nxt)}", True
        return branch_to(t, a, labels, func), False
    if op == 16:
        bo, bi = d, A
        bd = sext(w & 0xFFFC, 16)
        t = (bd if w & 2 else a + bd) & 0xFFFFFFFF
        pre = "" if bo & 4 else "c->ctr--; "
        cond = cond_expr(bo, bi)
        # delay loop "addic. rX,rX,-1; bne <that addic.>": the count runs out with nothing else done
        pw = word(t)
        if (not w & 1 and t == a - 4 and bo in (4, 5) and bi == 2 and pw is not None and (pw >> 26) == 13
                and ((pw >> 21) & 31) == ((pw >> 16) & 31) and (pw & 0xFFFF) == 0xFFFF):
            rx = (pw >> 21) & 31
            return f"c->r[{rx}] = 0; c->ca = 1; CR0_SET(c, 0); /* delay loop elided */", True
        if w & 1:
            return f"{pre}if ({cond}) {{ c->lr = 0x{nxt:X}u; CALL_LOG(c, 0x{t:X}u); {call_to(t)} {unwind(nxt)} }}", True
        return f"{pre}if ({cond}) {{ {branch_to(t, a, labels, func)} }}", True
    if op == 19:
        xo = f["xo10"]
        bo, bi = d, A
        if xo == 16:   # bclr
            pre = "" if bo & 4 else "c->ctr--; "
            cond = cond_expr(bo, bi)
            if w & 1:   # blrl
                body = f"{{ uint32_t t_ = c->lr; c->lr = 0x{nxt:X}u; CALL_LOG(c, t_); call_indirect(c, t_); {unwind(nxt)} }}"
                return f"{pre}if ({cond}) {body}", True
            if JUMP_TABLES.get(func["entry"]):
                func["has_lr_switch"] = True
                ret = "{ if (c->lr != lr0_) goto dispatch_lr; return; }"
            else:
                ret = "{ if (c->lr != lr0_) lr_jump(c); return; }"
            if cond == "1" and not pre:
                return ret, False
            return f"{pre}if ({cond}) {ret}", True
        if xo == 528:  # bcctr
            cond = cond_expr(bo | 4, bi)
            if w & 1:
                return f"if ({cond}) {{ c->lr = 0x{nxt:X}u; CALL_LOG(c, c->ctr); call_indirect(c, c->ctr); {unwind(nxt)} }}", True
            sw = switch_ctr(labels, func)
            if cond == "1":
                return sw, False
            return f"if ({cond}) {{ {sw} }}", True
        if xo == 50:
            return "return; /* rfi */", False
        if xo == 150:
            return "/* isync */", True
        if xo == 0:    # mcrf
            sd, ss = d >> 2, A >> 2
            return f"CR_SETFIELD(c, {sd}, CR_GETFIELD(c, {ss}));", True
        crops = {257: "a & b", 449: "a | b", 193: "a ^ b", 225: "!(a & b)", 33: "!(a | b)", 289: "!(a ^ b)",
                 129: "a & !b", 417: "a | !b"}
        if xo in crops:
            e = crops[xo].replace("a", f"CRBIT(c, {A})").replace("b", f"CRBIT(c, {B})")
            return f"CRBIT_SET(c, {d}, {e});", True
        raise Unsupported(f"op19 xo {xo}")
    # ---- immediates
    if op == 14:
        return (f"{rD} = {simm & 0xFFFFFFFF}u;" if A == 0 else f"{rD} = {rA} + {simm & 0xFFFFFFFF}u;"), True
    if op == 15:
        v = (uimm << 16) & 0xFFFFFFFF
        return (f"{rD} = 0x{v:X}u;" if A == 0 else f"{rD} = {rA} + 0x{v:X}u;"), True
    if op in (12, 13):   # addic(.)
        code = f"{{ uint32_t a_ = {rA}; {rD} = a_ + {simm & 0xFFFFFFFF}u; c->ca = {rD} < a_; }}"
        if op == 13:
            code += f" CR0_SET(c, (int32_t){rD});"
        return code, True
    if op == 8:
        return (f"{{ uint32_t a_ = {rA}; {rD} = {simm & 0xFFFFFFFF}u - a_; c->ca = a_ <= {simm & 0xFFFFFFFF}u; }}"
                if True else ""), True
    if op == 7:
        return f"{rD} = (uint32_t)((int32_t){rA} * {simm});", True
    if op == 11:
        return f"CMP_S(c, {d >> 2}, (int32_t){rA}, {simm});", True
    if op == 10:
        return f"CMP_U(c, {d >> 2}, {rA}, {uimm}u);", True
    if op in (24, 25, 26, 27, 28, 29):
        v = uimm if op in (24, 26, 28) else (uimm << 16)
        o = {24: "|", 25: "|", 26: "^", 27: "^", 28: "&", 29: "&"}[op]
        code = f"{rA} = {rS} {o} 0x{v:X}u;"
        if op in (28, 29):
            code += f" CR0_SET(c, (int32_t){rA});"
        return code, True
    if op in (20, 21, 23):
        m = mask32(f["mb"], f["me"])
        sh = f"({rB} & 31)" if op == 23 else str(f["sh"])
        rot = f"ROTL32({rS}, {sh})"
        if op == 20:
            code = f"{rA} = ({rot} & 0x{m:X}u) | ({rA} & 0x{(~m) & 0xFFFFFFFF:X}u);"
        else:
            code = f"{rA} = {rot} & 0x{m:X}u;"
        return code + (f" CR0_SET(c, (int32_t){rA});" if rc else ""), True
    # ---- loads/stores
    if 32 <= op <= 55:
        ea = f"({ra0(A)} + {simm & 0xFFFFFFFF}u)"
        upd = op in (33, 35, 37, 39, 41, 43, 45, 49, 51, 53, 55)
        eav = "ea_"
        pre = f"{{ uint32_t ea_ = {ea}; "
        post = (f" {rA} = ea_;" if upd else "") + " }"
        body = {
            32: f"{rD} = mem_r32(ea_);", 33: f"{rD} = mem_r32(ea_);",
            34: f"{rD} = mem_r8(ea_);", 35: f"{rD} = mem_r8(ea_);",
            36: f"mem_w32(ea_, {rS});", 37: f"mem_w32(ea_, {rS});",
            38: f"mem_w8(ea_, (uint8_t){rS});", 39: f"mem_w8(ea_, (uint8_t){rS});",
            40: f"{rD} = mem_r16(ea_);", 41: f"{rD} = mem_r16(ea_);",
            42: f"{rD} = (uint32_t)(int32_t)(int16_t)mem_r16(ea_);", 43: f"{rD} = (uint32_t)(int32_t)(int16_t)mem_r16(ea_);",
            44: f"mem_w16(ea_, (uint16_t){rS});", 45: f"mem_w16(ea_, (uint16_t){rS});",
            48: f"c->f[{d}] = mem_rf32(ea_);", 49: f"c->f[{d}] = mem_rf32(ea_);",
            50: f"c->f[{d}] = mem_rf64(ea_);", 51: f"c->f[{d}] = mem_rf64(ea_);",
            52: f"mem_wf32(ea_, (float)c->f[{d}]);", 53: f"mem_wf32(ea_, (float)c->f[{d}]);",
            54: stfd_code(a, d), 55: stfd_code(a, d),
        }
        if op == 46:
            return f"{pre}for (int k_ = {d}; k_ < 32; k_++, ea_ += 4) c->r[k_] = mem_r32(ea_); }}", True
        if op == 47:
            return f"{pre}for (int k_ = {d}; k_ < 32; k_++, ea_ += 4) mem_w32(ea_, c->r[k_]); }}", True
        _ = eav
        return pre + body[op] + post, True
    # ---- floating point
    if op in (59, 63):
        x5 = f["xo5"]
        fd, fa, fb, fc = f"c->f[{d}]", f"c->f[{A}]", f"c->f[{B}]", f"c->f[{C}]"
        single = op == 59
        R = (lambda e: f"RS({e})") if single else (lambda e: f"({e})")
        arith = {18: f"{fa} / {fb}", 20: f"{fa} - {fb}", 21: f"{fa} + {fb}", 25: f"{fa} * {fc}",
                 28: f"FMA3({fa}, {fc}, -{fb})", 29: f"FMA3({fa}, {fc}, {fb})", 30: f"-FMA3({fa}, {fc}, -{fb})",
                 31: f"-FMA3({fa}, {fc}, {fb})", 22: f"FSQRT({fb})", 24: f"FONE / {fb}", 26: f"FONE / FSQRT({fb})"}
        if x5 in arith and (single or x5 not in (24,)):
            return f"{fd} = {R(arith[x5])};{fcr1()}", True
        if not single and x5 == 23:
            return f"{fd} = ({fa} >= 0) ? {fc} : {fb};", True
        if single:
            raise Unsupported(f"op59 xo5 {x5}")
        xo = f["xo10"]
        if xo in (0, 32):
            return f"FCMP(c, {d >> 2}, {fa}, {fb});", True
        if xo == 12:
            return f"{fd} = RS({fb});{fcr1()}", True
        if xo in (14, 15):
            fn = "fctiwz" if xo == 15 else "fctiw"
            return f"{fd} = {fn}({fb});", True
        if xo == 40:
            return f"{fd} = -{fb};", True
        if xo == 72:
            return f"{fd} = {fb};", True
        if xo == 136:
            return f"{fd} = -FABS({fb});", True
        if xo == 264:
            return f"{fd} = FABS({fb});", True
        if xo == 64:   # mcrfs
            # FPSCR fields 3 (C class bit) and 4 (FPCC) describe the last FP result: take it from the
            # destination of the nearest preceding FP instruction (the math library classifies
            # sqrt/atan2 inputs this way: frsp f1,f1; mcrfs cr1,4; mcrfs cr0,3). Exception fields
            # are not tracked and read as 0.
            src = A >> 2
            fd_prev = None
            for k in range(1, 6):
                pw = word(a - 4 * k)
                if pw is not None and (pw >> 26) in (59, 63) and not ((pw >> 26) == 63 and ((pw >> 1) & 0x3FF) in (0, 32, 64)):
                    fd_prev = (pw >> 21) & 31
                    break
            if src == 4 and fd_prev is not None:
                return f"CR_SETFIELD(c, {d >> 2}, FPCC_OF(c->f[{fd_prev}]));", True
            if src == 3 and fd_prev is not None:
                return f"CR_SETFIELD(c, {d >> 2}, FPCLASS_C(c->f[{fd_prev}]));", True
            return f"CR_SETFIELD(c, {d >> 2}, 0);", True
        if xo in (38, 70, 134, 711, 583):
            return f"/* fpscr op {xo} ignored */" + (f" {fd} = 0;" if xo == 583 else ""), True
        raise Unsupported(f"op63 xo {xo}")
    # ---- op 31
    if op == 31:
        xo, x9 = f["xo10"], f["xo9"]
        rec = (lambda reg: f" CR0_SET(c, (int32_t){reg});") if rc else (lambda reg: "")
        ea = f"({ra0(A)} + {rB})"
        xo_form = {266: f"{rD} = {rA} + {rB};", 40: f"{rD} = {rB} - {rA};",
                   235: f"{rD} = (uint32_t)((int32_t){rA} * (int32_t){rB});",
                   75: f"{rD} = (uint32_t)(((int64_t)(int32_t){rA} * (int32_t){rB}) >> 32);",
                   11: f"{rD} = (uint32_t)(((uint64_t){rA} * {rB}) >> 32);",
                   491: f"{rD} = {rB} ? (uint32_t)((int32_t){rA} / (int32_t){rB}) : 0;",
                   459: f"{rD} = {rB} ? {rA} / {rB} : 0;",
                   104: f"{rD} = (uint32_t)-(int32_t){rA};",
                   10: f"{{ uint32_t a_ = {rA}, b_ = {rB}; {rD} = a_ + b_; c->ca = {rD} < a_; }}",
                   8: f"{{ uint32_t a_ = {rA}, b_ = {rB}; {rD} = b_ - a_; c->ca = b_ >= a_; }}",
                   138: f"{{ uint64_t s_ = (uint64_t){rA} + {rB} + c->ca; {rD} = (uint32_t)s_; c->ca = (uint32_t)(s_ >> 32); }}",
                   136: f"{{ uint64_t s_ = (uint64_t)(uint32_t)~{rA} + {rB} + c->ca; {rD} = (uint32_t)s_; c->ca = (uint32_t)(s_ >> 32); }}",
                   202: f"{{ uint64_t s_ = (uint64_t){rA} + c->ca; {rD} = (uint32_t)s_; c->ca = (uint32_t)(s_ >> 32); }}",
                   200: f"{{ uint64_t s_ = (uint64_t)(uint32_t)~{rA} + c->ca; {rD} = (uint32_t)s_; c->ca = (uint32_t)(s_ >> 32); }}",
                   234: f"{{ uint64_t s_ = (uint64_t){rA} + c->ca + 0xFFFFFFFFull; {rD} = (uint32_t)s_; c->ca = (uint32_t)(s_ >> 32); }}"}
        if x9 in xo_form and xo in (x9, x9 + 512):
            return xo_form[x9] + rec(rD), True
        logic = {28: f"{rA} = {rS} & {rB};", 444: f"{rA} = {rS} | {rB};", 316: f"{rA} = {rS} ^ {rB};",
                 476: f"{rA} = ~({rS} & {rB});", 124: f"{rA} = ~({rS} | {rB});", 284: f"{rA} = ~({rS} ^ {rB});",
                 60: f"{rA} = {rS} & ~{rB};", 412: f"{rA} = {rS} | ~{rB};",
                 24: f"{rA} = ({rB} & 32) ? 0 : {rS} << ({rB} & 31);",
                 536: f"{rA} = ({rB} & 32) ? 0 : {rS} >> ({rB} & 31);",
                 792: f"{{ uint32_t n_ = {rB} & 63; int32_t s_ = (int32_t){rS}; if (n_ > 31) {{ {rA} = (uint32_t)(s_ >> 31); c->ca = s_ < 0; }} else {{ {rA} = (uint32_t)(s_ >> n_); c->ca = s_ < 0 && (s_ & ((1u << n_) - 1)); }} }}",
                 824: f"{{ int32_t s_ = (int32_t){rS}; {rA} = (uint32_t)(s_ >> {B}); c->ca = s_ < 0 && (s_ & {(1 << B) - 1}); }}",
                 922: f"{rA} = (uint32_t)(int32_t)(int16_t){rS};", 954: f"{rA} = (uint32_t)(int32_t)(int8_t){rS};",
                 26: f"{rA} = {rS} ? __builtin_clz({rS}) : 32;"}
        if xo in logic:
            return logic[xo] + rec(rA), True
        if xo == 0:
            return f"CMP_S(c, {d >> 2}, (int32_t){rA}, (int32_t){rB});", True
        if xo == 32:
            return f"CMP_U(c, {d >> 2}, {rA}, {rB});", True
        mem = {23: f"{rD} = mem_r32(ea_);", 55: f"{rD} = mem_r32(ea_);", 87: f"{rD} = mem_r8(ea_);",
               119: f"{rD} = mem_r8(ea_);", 279: f"{rD} = mem_r16(ea_);", 311: f"{rD} = mem_r16(ea_);",
               343: f"{rD} = (uint32_t)(int32_t)(int16_t)mem_r16(ea_);", 375: f"{rD} = (uint32_t)(int32_t)(int16_t)mem_r16(ea_);",
               151: f"mem_w32(ea_, {rS});", 183: f"mem_w32(ea_, {rS});", 215: f"mem_w8(ea_, (uint8_t){rS});",
               247: f"mem_w8(ea_, (uint8_t){rS});", 407: f"mem_w16(ea_, (uint16_t){rS});", 439: f"mem_w16(ea_, (uint16_t){rS});",
               534: f"{rD} = BSWAP32(mem_r32(ea_));", 662: f"mem_w32(ea_, BSWAP32({rS}));",
               790: f"{rD} = BSWAP16(mem_r16(ea_));", 918: f"mem_w16(ea_, BSWAP16((uint16_t){rS}));",
               535: f"c->f[{d}] = mem_rf32(ea_);", 567: f"c->f[{d}] = mem_rf32(ea_);",
               599: f"c->f[{d}] = mem_rf64(ea_);", 631: f"c->f[{d}] = mem_rf64(ea_);",
               663: f"mem_wf32(ea_, (float)c->f[{d}]);", 695: f"mem_wf32(ea_, (float)c->f[{d}]);",
               727: stfd_code(a, d), 759: stfd_code(a, d),
               983: f"mem_w32(ea_, FPR_INT_BITS(c->f[{d}])); /* stfiwx */",
               20: f"{rD} = mem_r32(ea_);", 150: f"mem_w32(ea_, {rS}); CR_SETFIELD(c, 0, 2 | (c->so & 1));"}
        if xo in mem:
            upd = xo in (55, 119, 311, 375, 183, 247, 439, 567, 631, 695, 759)
            return f"{{ uint32_t ea_ = {ea}; {mem[xo]}{f' {rA} = ea_;' if upd else ''} }}", True
        if xo == 19:
            return f"{rD} = c->cr;", True
        if xo == 144:
            crm = (w >> 12) & 0xFF
            m = 0
            for k in range(8):
                if crm & (0x80 >> k):
                    m |= 0xF << (28 - 4 * k)
            return f"c->cr = ({rS} & 0x{m:X}u) | (c->cr & 0x{(~m) & 0xFFFFFFFF:X}u);", True
        if xo in (339, 467, 371):
            spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
            if xo == 371 or spr in (268, 269):
                return (f"{rD} = timebase(c, {1 if spr == 269 else 0});"), True
            names = {8: "lr", 9: "ctr", 1: "xer"}
            if spr in names:
                if names[spr] == "xer":
                    return (f"{rD} = (c->so << 31) | (c->ca << 29);" if xo == 339
                            else f"c->so = {rS} >> 31; c->ca = ({rS} >> 29) & 1;"), True
                return (f"{rD} = c->{names[spr]};" if xo == 339 else f"c->{names[spr]} = {rS};"), True
            if xo == 339:
                return f"{rD} = spr_read(c, {spr});", True
            return f"spr_write(c, {spr}, {rS});", True
        if xo == 83:
            return f"{rD} = c->msr;", True
        if xo == 146:
            return f"c->msr = {rS}; msr_changed(c);", True
        if xo in (86, 54, 278, 470, 982, 598, 854, 566, 306, 210, 242, 4, 1014):
            if xo == 1014:   # dcbz
                return f"{{ uint32_t ea_ = ({ra0(A)} + {rB}) & ~31u; for (int k_ = 0; k_ < 32; k_ += 4) mem_w32(ea_ + k_, 0); }}", True
            return f"/* cache/sync/tlb op {xo} */", True
        if xo == 595:
            return f"{rD} = 0;", True
        raise Unsupported(f"op31 xo {xo}")
    if op == 17:
        return "syscall(c);", True
    raise Unsupported(f"op {op}")


# ---------------------------------------------------------------- per-function translation
MISSING = set()   # call targets found during translation that are not functions yet
CUR_FUNC = [None]
RET_POINTS = collections.defaultdict(set)   # function entry -> return addresses of its calls


def unwind(ret):
    """after a call: resume normally, or continue an unwind (to this function's own return point
    if the target is one: setjmp/longjmp resumes at an earlier call site of a live function)"""
    if CUR_FUNC[0] is not None and ret in CUR_FUNC[0]["body"]:
        RET_POINTS[CUR_FUNC[0]["entry"]].add(ret)
        return f"UNWIND_CHECK_LOCAL(0x{ret:X}u);"
    return f"UNWIND_CHECK(0x{ret:X}u);"


def call_to(t):
    if t in FUNC_SET:
        return f"f_{t:08X}(c);"
    if 0x100 <= t < RAM_SIZE and looks_like_code(t, 2):
        MISSING.add(t)
    return f"call_indirect(c, 0x{t:X}u);"


def branch_to(t, a, labels, func):
    """direct branch from a to t inside function func"""
    if t in FUNC_SET and t != func["entry"]:
        return f"f_{t:08X}(c); return;"
    if t in func["body"]:
        labels.add(t)
        poll = f"IRQ_POLL(c, 0x{a:X}u); " if t <= a else ""
        return f"{poll}goto L_{t:X};"
    return f"call_indirect(c, 0x{t:X}u); return;"


def switch_ctr(labels, func):
    func["has_switch"] = True
    return "goto dispatch_ctr;"


JUMP_TABLES = {}   # function entry -> set of computed-jump targets found in tables
JUMP_SITES = {}    # bctr address -> its table's targets (written to build/jumptables.txt for Ghidra)


def table_targets(base, site, relative=False):
    """code addresses listed in a jump table at base, used by the jump at site: entries must lie
    within 16 KB of the jump (switch cases sit next to their dispatch); the table ends at the
    first entry that does not"""
    out = []
    for step in (1, -1):   # negative indices happen (e.g. 0x170E5C is indexed from -0x61)
        for k in range(0 if step == 1 else 1, 256):
            t = word(base + 4 * k * step)
            if t is None:
                break
            if relative:   # GCC-style: entries are offsets from the table base
                t = (base + (t - 0x100000000 if t & 0x80000000 else t)) & 0xFFFFFFFF
            if t & 3 or abs(t - site) > 0x4000:
                break
            if not (0 <= t < RAM_SIZE) or not looks_like_code(t, 4):
                break
            out.append(t)
    return out


def discover_body(entry):
    """addresses reachable from entry by branches, stopping at other function entries; computed
    jumps through a table (lis/addi base, lwzx, mtlr/mtctr, blr/bctr) add the table's targets"""
    body, work = set(), [entry]
    tables = set()
    while work:
        a = work.pop()
        consts, loaded, indexed = {}, {}, {}
        while a not in body and word(a) is not None:
            if a != entry and a in FUNC_SET and a not in tables:
                break   # (a table's target is this function's code even when it is also listed as an entry)
            body.add(a)
            w = word(a)
            op = w >> 26
            f = fields(w)
            if op == 15 and f["rA"] == 0:
                consts[f["rD"]] = (f["imm"] << 16) & 0xFFFFFFFF
            elif op == 14 and f["rA"] in consts and f["rA"] != 0:
                consts[f["rD"]] = (consts[f["rA"]] + sext16(f["imm"])) & 0xFFFFFFFF
            elif op == 31 and f["xo10"] == 23 and (f["rA"] in consts or f["rB"] in consts):   # lwzx
                loaded[f["rD"]] = consts.get(f["rA"], consts.get(f["rB"]))
            elif op == 31 and f["xo10"] in (266, 266 + 512) and not (f["rA"] in loaded or f["rB"] in loaded)                     and (f["rA"] in consts) != (f["rB"] in consts):   # add: table base + index (0xC6520)
                indexed[f["rD"]] = consts.get(f["rA"], consts.get(f["rB"]))
                consts.pop(f["rD"], None)
            elif op == 32 and f["rA"] in indexed and f["imm"] == 0:   # lwz rD, 0(base + index)
                loaded[f["rD"]] = indexed[f["rA"]]
            elif op == 31 and f["xo10"] in (266, 266 + 512) and (f["rA"] in loaded or f["rB"] in loaded):   # add
                tbl = loaded.get(f["rA"], loaded.get(f["rB"]))
                other = f["rB"] if f["rA"] in loaded else f["rA"]
                if consts.get(other) == tbl:
                    loaded[f["rD"]] = ("rel", tbl)
            elif op == 31 and f["xo10"] == 467 and ((w >> 11) & 0x3FF) in (0x100, 0x120):   # mtlr / mtctr
                if f["rD"] in loaded:
                    src = loaded[f["rD"]]
                    rel = isinstance(src, tuple)
                    site_targets = []
                    for t in table_targets(src[1] if rel else src, a, rel):
                        # also targets listed as function entries (the mapper takes code pointers in
                        # data for entries: 0xD1154's control-character handlers 0xD11D0..0xD1214)
                        tables.add(t)
                        work.append(t)
                        site_targets.append(t)
                    for k in range(1, 9):   # the bctr this mtctr feeds (Ghidra wants the jump itself)
                        if word(a + 4 * k) == 0x4E800420:
                            if site_targets:
                                JUMP_SITES[a + 4 * k] = site_targets
                            break
            if op == 18 and not w & 1:
                li = sext(w & 0x03FFFFFC, 26)
                work.append((li if w & 2 else a + li) & 0xFFFFFFFF)
                break
            if op == 16 and not w & 1:
                bd = sext(w & 0xFFFC, 16)
                work.append((bd if w & 2 else a + bd) & 0xFFFFFFFF)
                if ((w >> 21) & 0x14) == 0x14:   # branch always
                    break
            if op == 19 and ((w >> 1) & 0x3FF) == 50:   # rfi
                break
            if op == 19 and ((w >> 1) & 0x3FF) in (16, 528) and not w & 1:
                bo = (w >> 21) & 31
                if bo & 0x14 == 0x14:
                    break
            a += 4
    JUMP_TABLES[entry] = tables
    return body


HLE = {
    0xCB494: "hle_memcpy_bytes(c); return;",   # memcpy(r3 dst, r4 src, r5 bytes), byte loop
}
# the matrix/trigonometry library: native (runtime/mathlib.c; exact on the host, sh4zam on the
# Dreamcast). ECA_NO_MATHLIB=1 keeps the translated originals (for comparisons).
MATHLIB = {
    0xCB5E0: "hle_mpush", 0xCB614: "hle_mpop", 0xCB64C: "hle_mload", 0xCB680: "hle_mload3",
    0xCB710: "hle_midentity", 0xCB734: "hle_midentity3", 0xCB75C: "hle_mmul3_mem", 0xCB780: "hle_mmul3",
    0xCB794: "hle_mmul_mem", 0xCB8D4: "hle_minverse", 0xCB9C4: "hle_mrotx", 0xCBA44: "hle_mroty",
    0xCBAC4: "hle_mrotz", 0xCBBBC: "hle_mscale", 0xCBBE4: "hle_mtranslate", 0xCBC0C: "hle_mset_translation",
    0xCBC40: "hle_mpoint", 0xCBC74: "hle_mvector", 0xCBD28: "hle_sincos", 0xCBCEC: "hle_cos",
    0xCBCF4: "hle_sin", 0xD0384: "hle_r3d_matrix", 0xB5BD8: "hle_mstack_init", 0xCBB28: "hle_mrot_axis",
    0xCBFB0: "hle_atan16",
}
if not os.environ.get("ECA_NO_MATHLIB"):
    HLE.update({a: f"{fn}(c); return;" for a, fn in MATHLIB.items()})
# native fast paths tried first; the translated original runs when they return 0
HLE_PRE = {
    0xCC3EC: "hle_sqrt",   # sqrt(f1) for positive finite inputs (special cases: original code)
    0xD7548: "hle_board_check",   # the kernel panic, when the arcade board check calls it: skipped
}
if not os.environ.get("ECA_NO_MATHLIB"):
    HLE_PRE[0xCC078] = "hle_atan2"   # atan2 (sh4zam on the Dreamcast; the original on the host)
    HLE_PRE[0xCDABC] = "hle_frame_tick"   # frame-tick calibration: fixed on the Dreamcast


# ---------------------------------------------------------------- v2: guest state in C locals
# Each function keeps the GPRs, FPRs, CR fields, CTR and XER bits it uses in locals, loaded at
# entry. Before calls and returns the written ones are stored back to the cpu_t; after a call only
# the registers the PowerPC EABI lets a callee change are reloaded (r0, r3-r12, f0-f13, cr0, cr1,
# cr5-cr7, CTR, XER): callees restore r1, r2, r13-r31, f14-f31 and cr2-cr4. Interrupt handlers
# restore everything, so IRQ polls need no sync. A longjmp landing (unwind_dispatch) reloads all.
V2 = os.environ.get("ECA_V2") is not None   # opt-in: slower on the SH-4 (see docs/RECOMPILER.md)
# r1, r2 and r13 are reloaded too: boot code switches the stack and sets the small-data bases
VOLATILE = ({f"r{k}" for k in [0, 1, 2, 13] + list(range(3, 13))} | {f"f{k}" for k in range(14)}
            | {"cr0", "cr1", "cr5", "cr6", "cr7", "ctr", "ca", "so"})

_re_r = re.compile(r"c->r\[(\d+)\]")
_re_f = re.compile(r"c->f\[(\d+)\]")
_re_bit = re.compile(r"\(\(c->cr >> (\d+)\) & 1\)")
_re_call = re.compile(r"(c->lr = 0x[0-9A-F]+u; CALL_LOG\(c, [^;]+\); (?:f_[0-9A-F]{8}\(c\)|call_indirect\(c, [^;]+\)); "
                      r"UNWIND_CHECK(?:_LOCAL)?\(0x[0-9A-F]+u\);)")
_re_tail = re.compile(r"((?:f_[0-9A-F]{8}\(c\)|call_indirect\(c, [^;]+\)); return;)")


def crbit(m):
    bit = 31 - int(m.group(1))
    return f"((cr{bit >> 2} >> {3 - (bit & 3)}) & 1)"


def v2_text(text):
    """rewrite one emitted function body (old style, cpu_t fields) into the v2 form"""
    t = text
    # stmw / lmw: runtime helpers on the cpu_t; v2_function stores / reloads the locals around them
    t = re.sub(r"for \(int k_ = (\d+); k_ < 32; k_\+\+, ea_ \+= 4\) c->r\[k_\] = mem_r32\(ea_\);",
               r"LMW_C(c, ea_, \1);", t)
    t = re.sub(r"for \(int k_ = (\d+); k_ < 32; k_\+\+, ea_ \+= 4\) mem_w32\(ea_, c->r\[k_\]\);",
               r"STMW_C(c, ea_, \1);", t)
    # mtcrf: c->cr = (rS & M) | (c->cr & ~M)
    def mtcrf(m):
        src, mask = m.group(1), int(m.group(2), 16)
        return " ".join(f"cr{k} = ({src} >> {28 - 4 * k}) & 15u;" for k in range(8) if mask & (0xF << (28 - 4 * k)))
    t = re.sub(r"c->cr = \((c->r\[\d+\]) & 0x([0-9A-F]+)u\) \| \(c->cr & 0x[0-9A-F]+u\);", mtcrf, t)
    # condition register
    t = _re_bit.sub(crbit, t)
    t = re.sub(r"CMP_S\(c, (\d), ", r"CMP_SV(cr\1, ", t)
    t = re.sub(r"CMP_U\(c, (\d), ", r"CMP_UV(cr\1, ", t)
    t = re.sub(r"FCMP\(c, (\d), ", r"FCMPV(cr\1, ", t)
    t = re.sub(r"CR_SETFIELD\(c, (\d), ", r"CR_SETV(cr\1, ", t)
    t = re.sub(r"CR_GETFIELD\(c, (\d)\)", r"(cr\1)", t)
    t = t.replace("CR0_SET(c, ", "CR0_SETV(").replace("CR1_FROM_FPSCR(c)", "(cr1 = 0)")
    t = re.sub(r"CRBIT\(c, (\d+)\)", lambda m: f"((cr{int(m.group(1)) >> 2} >> {3 - (int(m.group(1)) & 3)}) & 1)", t)
    t = re.sub(r"CRBIT_SET\(c, (\d+), ", lambda m: f"CRBIT_SETV(cr{int(m.group(1)) >> 2}, {3 - (int(m.group(1)) & 3)}, ", t)
    t = t.replace("c->cr", "CR_COMPOSE()")   # mfcr
    # registers
    t = _re_r.sub(r"r\1", t)
    t = _re_f.sub(r"f\1", t)
    t = t.replace("c->ctr", "ctr").replace("c->ca", "ca").replace("c->so", "so")
    return t


# what a callee may read (arguments r3-r10, f1-f8, cr6 for varargs, and the preserved registers)
# and what a caller may read after a return (results r3, r4, f1, f2 and the preserved registers);
# an interrupt return (rfi) stores everything
_PRESERVED = ({f"r{k}" for k in [1, 2] + list(range(13, 32))} | {f"f{k}" for k in range(14, 32)}
              | {"cr2", "cr3", "cr4"})
SPILL_CALL = _PRESERVED | {f"r{k}" for k in range(3, 11)} | {f"f{k}" for k in range(1, 9)} | {"cr6"}
# at returns: everything but pure scratch registers (asm callers may take results beyond r3/r4/f1)
SCRATCH = {"r0", "r11", "r12", "f0", "ctr", "ca", "so", "cr0", "cr1", "cr5", "cr6", "cr7"} | {f"f{k}" for k in range(9, 14)}
SPILL_RET_ALL = (_PRESERVED | {f"r{k}" for k in range(3, 11)} | {f"f{k}" for k in range(1, 9)})
SPILL_RET = SPILL_RET_ALL
FINFO, READS, CLOBBER = {}, {}, {}


def call_closure():
    """transitive register reads and writes of every function through its direct callees;
    indirect calls are assumed to follow the ABI (they may write the volatile registers)"""
    READS.clear()
    CLOBBER.clear()
    for e, (u, w, _, ind) in FINFO.items():
        READS[e] = set(u)
        CLOBBER[e] = set(w) | (VOLATILE if ind else set())
    changed = True
    while changed:
        changed = False
        for e, (_, _, cs, _) in FINFO.items():
            for t in cs:
                if t in READS:
                    if not READS[t] <= READS[e]:
                        READS[e] |= READS[t]
                        changed = True
                    if not CLOBBER[t] <= CLOBBER[e]:
                        CLOBBER[e] |= CLOBBER[t]
                        changed = True
                else:   # not a translated function (HLE): ABI
                    if not VOLATILE <= CLOBBER[e]:
                        CLOBBER[e] |= VOLATILE
                        changed = True
_re_goto = re.compile(r"goto (L_[0-9A-F]+|dispatch_ctr|dispatch_lr)\b")
_re_wr = re.compile(r"\b(r\d+|f\d+|cr\d|ctr|ca|so) (?:=|\+=|-=|\|=|&=)(?!=)")
_re_crw = re.compile(r"(?:CMP_[SU]V|FCMPV|CR_SETV|CRBIT_SETV)\((cr\d)")
_re_sync = re.compile(r"CALL_LOG\(|f_[0-9A-F]{8}\(c\)|call_indirect\(|lr_jump\(|\breturn;")


def writes_of(code):
    w = set(_re_wr.findall(code)) | set(_re_crw.findall(code))
    if "ctr--" in code:
        w.add("ctr")
    if "CR0_SETV(" in code:
        w.add("cr0")
    return w


def v2_function(header, entry, lines, ctr_targets, lr_targets, rets, has_ctr, has_lr):
    """lines: [(addr, old-style code)], in address order. Registers live in locals; at each call,
    return and computed jump only the registers modified since they were last stored or loaded
    (forward dataflow over the function's lines) are written back."""
    addrs = [a for a, _ in lines]
    codes = [v2_text(c) for _, c in lines]
    index = {f"L_{a:X}": i for i, a in enumerate(addrs)}
    allcode = "\n".join(codes)
    used = set(re.findall(r"\b(r\d+|f\d+|cr\d|ctr|ca|so)\b", allcode))
    used = {u for u in used if not (u[0] in "rf" and int(u[1:]) > 31)}
    if "CR0_SETV(" in allcode or "CR_COMPOSE()" in allcode:
        used.add("cr0")
    if "CR0_SETV(" in allcode or "CMP_SV(" in allcode or "CMP_UV(" in allcode:
        used.add("so")
    if any(u.startswith("cr") for u in used):
        used |= {f"cr{k}" for k in range(8)}
    vol = used & VOLATILE

    # successors of each line; dispatch blocks are virtual nodes
    n = len(codes)
    succ = [[] for _ in range(n)]
    ctr_preds, lr_preds = set(), set()
    for i, code in enumerate(codes):
        for g in _re_goto.findall(code):
            if g == "dispatch_ctr":
                ctr_preds.add(i)
            elif g == "dispatch_lr":
                lr_preds.add(i)
            elif g in index:
                succ[i].append(index[g])
        if FALLS.get(addrs[i]) and i + 1 < n:
            succ[i].append(i + 1)
    wr = [writes_of(c) for c in codes]
    has_call = [bool(re.search(r"f_[0-9A-F]{8}\(c\); UNWIND|call_indirect\(c, [^;]+\); UNWIND", c)) for c in codes]
    cond_call = [hc and c.lstrip().startswith(("if (", "ctr--; if (")) for hc, c in zip(has_call, codes)]
    # dirty_in by iteration to a fixed point
    din = [None] * n
    e0 = index[f"L_{entry:X}"]
    din[e0] = set()
    work = [e0]
    land = {index[f"L_{a:X}"] for a in rets if f"L_{a:X}" in index}   # longjmp landings: reloaded
    for i in land:
        din[i] = set()
        work.append(i)
    extra_in = {}   # dispatch targets
    multi = [re.search(r"(STMW|LMW)_C\(c, ea_, (\d+)\)", c) for c in codes]
    mrange = [{f"r{k}" for k in range(int(m.group(2)), 32)} if m else set() for m in multi]

    def out_of(i):
        if has_call[i] and not cond_call[i]:
            return set()   # everything was stored before the call and reloaded or preserved after
        if multi[i]:   # stmw stores the range first, lmw reloads it: those locals are clean after
            return (din[i] | wr[i]) - mrange[i]
        return din[i] | wr[i]
    ctr_dirty, lr_dirty = set(), set()
    while work:
        i = work.pop()
        o = out_of(i)
        targets = list(succ[i])
        if i in ctr_preds:
            if not o <= ctr_dirty:
                ctr_dirty |= o
                for t in ctr_targets:
                    if f"L_{t:X}" in index:
                        targets.append(index[f"L_{t:X}"])
            else:
                for t in ctr_targets:
                    if f"L_{t:X}" in index:
                        targets.append(index[f"L_{t:X}"])
        if i in lr_preds:
            lr_dirty |= o
            for t in lr_targets:
                if f"L_{t:X}" in index:
                    targets.append(index[f"L_{t:X}"])
        for t in targets:
            if din[t] is None or not (o <= din[t]):
                din[t] = (din[t] or set()) | o
                work.append(t)
    for i in range(n):
        if din[i] is None:
            din[i] = set()

    def store(names):
        out = []
        for nm in sorted(names):
            if nm.startswith("cr"):
                continue
            if nm[0] == "r":
                out.append(f"c->r[{nm[1:]}] = {nm};")
            elif nm[0] == "f":
                out.append(f"c->f[{nm[1:]}] = {nm};")
            else:
                out.append(f"c->{nm} = {nm};")
        out += [f"c->crf[{x[2]}] = {x};" for x in sorted(y for y in names if y.startswith("cr"))]
        return " ".join(out)

    def load(names):
        out = []
        for nm in sorted(names):
            if nm.startswith("cr"):
                continue
            if nm[0] == "r":
                out.append(f"{nm} = c->r[{nm[1:]}];")
            elif nm[0] == "f":
                out.append(f"{nm} = c->f[{nm[1:]}];")
            else:
                out.append(f"{nm} = c->{nm};")
        out += [f"{x} = c->crf[{x[2]}];" for x in sorted(y for y in names if y.startswith("cr"))]
        return " ".join(out)

    reload_v = load(vol)
    reload_all = load(used)
    callees = set(int(x, 16) for x in re.findall(r"\bf_([0-9A-F]{8})\(c\)", allcode))
    # indirect: calls through pointers, or a leaf that sets LR itself (a computed jump via blr)
    leaf_mtlr = not callees and re.search(r"c->lr = r\d+;", allcode) is not None
    FINFO[entry] = (used, set().union(*wr) if wr else set(), callees,
                    "call_indirect(" in allcode or leaf_mtlr or "dispatch_lr" in allcode)

    def call_sets(target):
        """(registers to store before, registers to reload after) a call to target (None: indirect)"""
        if target is not None and target in CLOBBER:
            return SPILL_CALL | READS[target], CLOBBER[target]
        return SPILL_CALL, VOLATILE
    body = []
    for i, code in enumerate(codes):
        spill_set = din[i] | wr[i]   # superset: also stores values written later in this line
        S = store(spill_set & SPILL_CALL)
        S = S + " " if S else ""
        R = store(spill_set if "/* rfi */" in code else spill_set & SPILL_RET)
        R = R + " " if R else ""
        if "r1" in din[i] | wr[i] or "r1" in wr[i]:
            code = re.sub(r"IRQ_POLL\(c, (0x[0-9A-F]+u)\);", r"IRQ_POLL_SP(c, \1, r1);", code)
        if multi[i]:
            kind, rng = multi[i].group(1), mrange[i]
            if kind == "STMW":
                pre = store((din[i] | wr[i]) & rng)
                code = code.replace(multi[i].group(0), f"{pre + ' ' if pre else ''}{multi[i].group(0)}")
            else:
                code = code.replace(multi[i].group(0), f"{multi[i].group(0)}; {load(rng & used)}")
        def at_call(m):
            t = re.search(r"\bf_([0-9A-F]{8})\(c\)", m.group(1))
            before, after = call_sets(int(t.group(1), 16) if t else None)
            st = store(spill_set & before)
            return f"{st + ' ' if st else ''}{m.group(1)} {load(used & after)}"

        F = store(spill_set)   # jumps into other code (tail branches, computed jumps): everything
        F = F + " " if F else ""

        def at_tail(m):
            return f"{F}{m.group(1).replace(' return;', ' return_raw;')}"
        code = _re_call.sub(at_call, code)
        code = _re_tail.sub(at_tail, code)
        code = code.replace("{ if (c->lr != lr0_) lr_jump(c); return; }",
                            f"{{ if (c->lr != lr0_) {{ {F}lr_jump(c); return_raw; }} {R}return_raw; }}")
        code = code.replace("{ if (c->lr != lr0_) goto dispatch_lr; return; }", f"{{ if (c->lr != lr0_) goto dispatch_lr; {R}return_raw; }}")
        code = re.sub(r"\breturn;", f"{{ {R}return; }}" if R else "return;", code)
        code = code.replace("return_raw;", "return;")
        if f"L_{addrs[i]:X}" in LABELS_OUT:
            body.append(f"L_{addrs[i]:X}:")
        body.append(f"    {code} /* {addrs[i]:06X} */")
    body.append("    return;")   # not reached: every path ends in a transfer
    if has_ctr:
        S = store(ctr_dirty)
        body.append("dispatch_ctr:")
        body.append("    switch (ctr) {")
        for a in ctr_targets:
            body.append(f"    case 0x{a:X}u: goto L_{a:X};")
        body.append(f"    default: {S + ' ' if S else ''}call_indirect(c, ctr); return;")
        body.append("    }")
    if has_lr:
        S = store(lr_dirty)
        body.append("dispatch_lr:")
        body.append("    switch (c->lr) {")
        for a in lr_targets:
            body.append(f"    case 0x{a:X}u: goto L_{a:X};")
        body.append(f"    default: {S + ' ' if S else ''}lr_jump(c); return;")
        body.append("    }")
    if rets:
        body.append("unwind_dispatch:")
        body.append("    switch (g_unwind) {")
        for a in rets:
            body.append(f"    case 0x{a:X}u: g_unwind = 0; {reload_all} goto L_{a:X};")
        body.append("    default: return;")   # unwinding past this frame: nothing to store
        body.append("    }")
    decl = []
    for nm in sorted(used):
        if nm.startswith("cr"):
            decl.append(f"uint32_t {nm} = c->crf[{nm[2]}];")
        elif nm[0] == "r":
            decl.append(f"uint32_t {nm} = c->r[{nm[1:]}];")
        elif nm[0] == "f":
            decl.append(f"fpr_t {nm} = c->f[{nm[1:]}];")
        else:
            decl.append(f"uint32_t {nm} = c->{nm};")
    unused = " ".join(f"(void){nm};" for nm in sorted(used))
    return "\n".join(header + ["    " + " ".join(decl), "    " + unused, f"    goto L_{entry:X};"] + body + ["}"])


LABELS_OUT = set()


FALLS = {}
SWITCHED = set()


def translate(entry):
    if entry in HLE:
        return (f"void f_{entry:08X}(cpu_t *c)\n{{\n    TRACE_ENTER(c, 0x{entry:X}u);\n    {HLE[entry]}\n}}",
                [], 1)
    func = dict(entry=entry, body=discover_body(entry), has_switch=False, has_lr_switch=False)
    CUR_FUNC[0] = func
    labels = {entry}
    lines, unsupported = [], []
    order = sorted(func["body"])
    for i, a in enumerate(order):
        w = word(a)
        try:
            code, falls = emit_insn(a, w, labels, func)
        except Unsupported as e:
            unsupported.append((a, str(e)))
            code, falls = f"unsupported(c, 0x{a:X}u, 0x{w:08X}u);", True
        tail = ""
        if falls and (i + 1 == len(order) or order[i + 1] != a + 4):
            t = a + 4
            if t in func["body"]:
                labels.add(t)
                tail = f" goto L_{t:X};"
            else:
                tail = f" {call_to(t)} return;"
        lines.append((a, code + tail))
        FALLS[a] = falls and not tail
    table = JUMP_TABLES.get(entry, set())
    # computed targets: a known jump table's entries; an unresolved bctr may go anywhere in the body
    ctr_targets = sorted(table) if table else order
    if func["has_switch"]:
        labels |= set(ctr_targets)
    rets = sorted(RET_POINTS.get(entry, set()) & func["body"])
    labels |= set(rets)
    if func["has_lr_switch"]:
        labels |= table
    out = [f"void {'r_' if entry in SWITCHED else ''}f_{entry:08X}(cpu_t *c)", "{", "    const uint32_t lr0_ = c->lr; (void)lr0_;",
           f"    TRACE_ENTER(c, 0x{entry:X}u);"]
    if entry in HLE_PRE:
        out.append(f"    if ({HLE_PRE[entry]}(c)) return;")
    header_len = len(out)
    out.append(f"    goto L_{entry:X};")
    for a, code in lines:
        if a in labels:
            out.append(f"L_{a:X}:")
        out.append(f"    {code} /* {a:06X} */")
    out.append("    return;")
    if func["has_switch"]:
        out.append("dispatch_ctr:")
        out.append("    switch (c->ctr) {")
        for a in ctr_targets:
            out.append(f"    case 0x{a:X}u: goto L_{a:X};")
        out.append("    default: call_indirect(c, c->ctr); return;")
        out.append("    }")
    if func["has_lr_switch"]:
        out.append("dispatch_lr:")
        out.append("    switch (c->lr) {")
        for a in sorted(table):
            out.append(f"    case 0x{a:X}u: goto L_{a:X};")
        out.append("    default: lr_jump(c); return;")
        out.append("    }")
    if rets:
        out.append("unwind_dispatch:")
        out.append("    switch (g_unwind) {")
        for a in rets:
            out.append(f"    case 0x{a:X}u: g_unwind = 0; goto L_{a:X};")
        out.append("    default: return;")
        out.append("    }")
    if V2:
        LABELS_OUT.clear()
        LABELS_OUT.update(f"L_{x:X}" for x in labels)
        return (v2_function(out[:header_len], entry, lines, ctr_targets if func["has_switch"] else [],
                            sorted(table) if func["has_lr_switch"] else [], rets, func["has_switch"],
                            func["has_lr_switch"]), unsupported, len(func["body"]))
    out.append("}")
    return "\n".join(out), unsupported, len(func["body"])


def main():
    os.makedirs(OUT, exist_ok=True)
    for old in os.listdir(OUT):   # stale files from a larger previous run would be compiled too
        if old.startswith("ppc_"):
            os.remove(os.path.join(OUT, old))
    global FUNCS
    # translate until every call target reached through tables and other heuristics is a function
    for rnd in range(10):
        MISSING.clear()
        JUMP_TABLES.clear()
        for entry in FUNCS:
            translate(entry)
        if not MISSING:
            break
        print(f"round {rnd}: {len(MISSING)} new functions from call targets")
        FUNC_SET.update(MISSING)
        FUNCS = sorted(FUNC_SET)
    if V2:   # one more pass to collect register use, then the call-graph closure for the final pass
        for entry in FUNCS:
            translate(entry)
        call_closure()
    unsupported = collections.Counter()
    total = 0
    files = []
    chunk, n_file = [], 0
    # hot functions (a port's profile, ECA_HOT_LIST=<file>: the Dreamcast port's dc/game/hot.txt)
    # go to ppc_hot.c, which a port can compile for speed with the memory accessors inlined
    hot = read_hot_list()
    hot_chunk = []
    # functions replaced by decompiled C (tools/decomp_use.py) are not emitted here
    use_path = os.path.join(os.path.dirname(OUT), "decomp", "use.txt")
    decomp_use = set()
    if os.path.exists(use_path):
        decomp_use = {int(x, 16) for x in open(use_path).read().split()} - set(HLE) - set(HLE_PRE)
    print(f"{len(decomp_use)} functions come from decompiled C")
    # switch builds (ECA_SWITCH=1): converted functions are emitted as r_f_X, and f_X dispatches
    # to the recompiled or the decompiled version by a run-time mask (bisecting bad functions)
    switch = os.environ.get("ECA_SWITCH") is not None
    if switch:
        decomp_use = set()
        sw = [int(x, 16) for x in open(os.path.join(os.path.dirname(OUT), "decomp", "converted.txt")).read().split()]
        skip = set()   # never taken from decompiled C (tools/decomp_use.py leaves them out too)
        for lst in ("exclude.txt", "native.txt"):
            path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "decomp", lst)
            if os.path.exists(path):
                skip |= {int(x, 16) for x in open(path).read().split()}
        sw = [e for e in sw if e in FUNC_SET and e not in HLE and e not in HLE_PRE and e not in skip]
        with open(f"{OUT}/ppc_switch.c", "w") as f:
            f.write('#include "cpu.h"\n#include "ppc_funcs.h"\n')
            f.write("void switch_shadow(unsigned k, cpu_t *c, void (*dec)(cpu_t *), void (*rec)(cpu_t *));\n")
            f.write(f"const uint32_t g_switch_addr[] = {{ {', '.join(f'0x{e:X}u' for e in sw)} }};\n")
            f.write(f"const unsigned g_switch_count = {len(sw)};\nunsigned char g_switch_use[{len(sw)}];\n"
                    f"uint32_t g_switch_hits[{len(sw)}];\n")
            for k, e in enumerate(sw):
                f.write(f"void r_f_{e:08X}(cpu_t *c); void b_f_{e:08X}(cpu_t *c);\n"
                        f"void f_{e:08X}(cpu_t *c) {{ g_switch_hits[{k}]++; if (g_switch_use[{k}] == 1) b_f_{e:08X}(c); "
                        f"else if (g_switch_use[{k}] == 2) switch_shadow({k}, c, b_f_{e:08X}, r_f_{e:08X}); else r_f_{e:08X}(c); }}\n")
        SWITCHED.update(sw)
    for k, entry in enumerate(FUNCS):
        if entry in decomp_use:
            if k == len(FUNCS) - 1 and chunk:
                path = f"{OUT}/ppc_{n_file:02d}.c"
                with open(path, "w") as f:
                    f.write('#include "cpu.h"\n#include "ppc_funcs.h"\n\n' + "\n\n".join(chunk) + "\n")
                files.append(path)
            continue
        text, uns, n = translate(entry)
        total += n
        for _, e in uns:
            unsupported[e] += 1
        if entry in hot:
            hot_chunk.append(text)
            if k != len(FUNCS) - 1:
                continue
            text = None
        if text is not None:
            chunk.append(text)
        if len(chunk) == FUNCS_PER_FILE or k == len(FUNCS) - 1:
            path = f"{OUT}/ppc_{n_file:02d}.c"
            with open(path, "w") as f:
                f.write('#include "cpu.h"\n#include "ppc_funcs.h"\n\n' + "\n\n".join(chunk) + "\n")
            files.append(path)
            chunk = []
            n_file += 1
    with open(f"{OUT}/ppc_hot.c", "w") as f:
        f.write('#define ECA_HOT 1\n#include "cpu.h"\n#include "ppc_funcs.h"\n\n' + "\n\n".join(hot_chunk) + "\n")
    files.append(f"{OUT}/ppc_hot.c")
    print(f"{len(hot_chunk)} hot functions -> ppc_hot.c")
    with open(os.path.join(os.path.dirname(OUT), "jumptables.txt"), "w") as f:   # for Ghidra (EcaJumpTables)
        f.write("".join(f"{a:X} " + " ".join(f"{t:X}" for t in ts) + "\n" for a, ts in sorted(JUMP_SITES.items())))
    write_ram_image()   # for Ghidra
    with open(os.path.join(os.path.dirname(OUT), "funcs.txt"), "w") as f:   # for the decompiler
        f.write("".join(f"{e:08X}\n" for e in FUNCS))
    with open(f"{OUT}/ppc_funcs.h", "w") as f:
        f.write("#pragma once\n#include \"cpu.h\"\n")
        for e in FUNCS:
            f.write(f"void f_{e:08X}(cpu_t *c);\n")
    with open(f"{OUT}/ppc_table.c", "w") as f:
        f.write('#include "cpu.h"\n#include "ppc_funcs.h"\n\nconst ppc_func_entry_t ppc_func_table[] = {\n')
        for e in FUNCS:
            f.write(f"    {{ 0x{e:X}u, f_{e:08X} }},\n")
        f.write(f"}};\nconst unsigned ppc_func_count = {len(FUNCS)};\n")
    print(f"{len(FUNCS)} functions, {total} instructions translated (with duplication) -> {len(files)} files in {OUT}")
    if unsupported:
        print("unsupported:", dict(unsupported.most_common(20)))


if __name__ == "__main__":
    main()
