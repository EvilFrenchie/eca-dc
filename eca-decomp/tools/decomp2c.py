#!/usr/bin/env python3
"""Ghidra drafts -> compilable C for the hybrid build.

Input:  build/decomp/raw/<addr>.c (Ghidra C) and build/decomp/meta/<addr>.txt (signature, globals,
        stack locals, from tools/ghidra/EcaExport.java).
Output: build/decomp/c/<addr>.c, one per converted function:
          <ret> d_XXXXXXXX(<args>)   the decompiled function, native C
          void  f_XXXXXXXX(cpu_t *)  the bridge the recompiled code calls (arguments from registers)
        build/decomp/converted.txt   the functions that converted (tools/ppc2c.py leaves them out)
        build/decomp/report.txt      why the others did not

Phase A keeps the game's data where it is: guest pointers are uint32_t addresses and every
dereference becomes a memory accessor of the right width (RD32/WR32...). Locals whose address is
taken live in guest memory at their original stack offset (the frame is reserved on the guest
stack), so pointers to them can be handed to recompiled code. Calls to functions that are not
converted go through the bridge RCALL (arguments into registers, f_XXXXXXXX(g_cpu), result back).

    python3 tools/decomp2c.py [addr ...]      (all functions in build/funcs.txt by default)
"""
import collections
import os
import re
import struct
import sys

from pycparser import c_ast, c_generator, c_parser

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import names as namemap  # noqa: E402   (decomp/names.txt, applied to everything written)

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RAW = os.path.join(ROOT, "build", "decomp", "raw")
META = os.path.join(ROOT, "build", "decomp", "meta")
# DECOMP_OUT=dir: a test conversion that leaves build/decomp alone (lists go to dir.converted.txt etc.)
OUT = os.environ.get("DECOMP_OUT") or os.path.join(ROOT, "build", "decomp", "c")
LISTS = (OUT.rstrip("/") + ".") if os.environ.get("DECOMP_OUT") else os.path.join(ROOT, "build", "decomp", "")
# hand fixes: decomp/hand/XXXXXXXX.c / .txt (a draft / signature meta in Ghidra's form) replace
# Ghidra's; XXXXXXXX.final.c is finished C (d_ function and bridge, matching the signature) used as is
HAND = os.path.join(ROOT, "decomp", "hand")
# DECOMP_NO_FINAL=<list>: these addresses' .final.c are left aside and the functions converted (the
# base text of tools/regen.py's "conv" kind: a .final.c kept as edits over the converter's output)
NO_FINAL = ({int(x, 16) for x in open(os.environ["DECOMP_NO_FINAL"]).read().split()}
            if os.environ.get("DECOMP_NO_FINAL") else set())


def draft_path(addr):
    h = os.path.join(HAND, f"{addr:08X}.c")
    return h if os.path.exists(h) else os.path.join(RAW, f"{addr:08X}.c")


class Fail(Exception):
    pass


# ---------------------------------------------------------------- types
# ('i', size, signed) integers, ('f', size) floats, ('p', T) pointers (guest addresses),
# ('a', T, n) arrays, ('v',) void, ('fn',) code
BASE = {
    "undefined": ("i", 1, False), "undefined1": ("i", 1, False), "undefined2": ("i", 2, False),
    "undefined4": ("i", 4, False, "u"), "undefined8": ("i", 8, False, "u"), "undefined3": ("i", 4, False),
    "byte": ("i", 1, False), "char": ("i", 1, True), "uchar": ("i", 1, False), "sbyte": ("i", 1, True),
    "short": ("i", 2, True), "ushort": ("i", 2, False), "word": ("i", 2, False),
    "int": ("i", 4, True), "uint": ("i", 4, False), "long": ("i", 4, True), "ulong": ("i", 4, False),
    "dword": ("i", 4, False), "longlong": ("i", 8, True), "ulonglong": ("i", 8, False), "qword": ("i", 8, False),
    "bool": ("i", 1, False), "_Bool": ("i", 1, False), "float": ("f", 4), "double": ("f", 8),
    "void": ("v",), "code": ("fn",), "wchar_t": ("i", 2, False), "uint3": ("i", 4, False), "int3": ("i", 4, True),
}
PRELUDE = "".join(f"typedef int {n};\n" for n in BASE if n not in ("int", "char", "short", "long", "float",
                                                                   "double", "void", "_Bool"))


def size_of(t):
    if t[0] == "i" or t[0] == "f":
        return t[1]
    if t[0] == "p":
        return 4
    if t[0] == "a":
        return size_of(t[1]) * t[2]
    if t[0] == "fn":
        return 4
    return 1


def ctype(t):
    """C spelling of a value of type t (pointers are guest addresses)"""
    if t[0] == "i":
        return {1: "int8_t", 2: "int16_t", 4: "int32_t", 8: "int64_t"}[t[1]] if t[2] else \
               {1: "uint8_t", 2: "uint16_t", 4: "uint32_t", 8: "uint64_t"}[t[1]]
    if t[0] == "f":
        return "float" if t[1] == 4 else "double_t_"
    if t[0] in ("p", "fn", "a"):
        return "uint32_t"
    return "void"


def type_from_name(name):
    """Ghidra datatype names from the metadata ('int', 'undefined4', 'uint_*', 'char[16]', ...)"""
    name = name.strip()
    m = re.match(r"^(.*)\[(\d+)\]$", name)
    if m:
        return ("a", type_from_name(m.group(1)), int(m.group(2)))
    if name.endswith("*"):
        return ("p", type_from_name(name[:-1].rstrip("_ ")))
    if name in BASE:
        return BASE[name]
    if name == "pointer":
        return ("p", ("i", 1, False))
    if name == "string" or name.startswith("string"):
        return ("a", ("i", 1, True), 0)   # text: used as a value, its address
    if re.match(r"^undefined\d+$", name):   # untyped: a float cast of it reinterprets the bits
        n = int(name[9:])
        return ("i", n, False, "u") if n in (4, 8) else ("i", n, False)
    return ("i", 1, False)   # unknown structure: bytes


def type_from_decl(node):
    """type of a pycparser type node"""
    if isinstance(node, c_ast.TypeDecl):
        return type_from_decl(node.type)
    if isinstance(node, c_ast.PtrDecl):
        return ("p", type_from_decl(node.type))
    if isinstance(node, c_ast.ArrayDecl):
        n = int(node.dim.value, 0) if node.dim is not None else 0
        return ("a", type_from_decl(node.type), n)
    if isinstance(node, c_ast.IdentifierType):
        names = [n for n in node.names if n not in ("signed", "const", "volatile")]
        unsigned = "unsigned" in names
        names = [n for n in names if n != "unsigned"]
        key = " ".join(names) or "int"
        if key in ("long long",):
            return ("i", 8, not unsigned)
        if key not in BASE:
            raise Fail(f"type {key}")
        t = BASE[key]
        if unsigned and t[0] == "i":
            t = ("i", t[1], False)
        return t
    if isinstance(node, c_ast.FuncDecl):
        return ("fn",)
    if isinstance(node, c_ast.Typename):
        return type_from_decl(node.type)
    raise Fail(f"decl {type(node).__name__}")


INT = ("i", 4, True)
UINT = ("i", 4, False)


def arith(a, b):
    if a[0] == "f" or b[0] == "f":
        return ("f", max(a[1] if a[0] == "f" else 0, b[1] if b[0] == "f" else 0))
    sa, sb = size_of(a) if a[0] == "i" else 4, size_of(b) if b[0] == "i" else 4
    if max(sa, sb) == 8:
        return ("i", 8, (a[0] == "i" and a[2]) and (b[0] == "i" and b[2]))
    signed = (a[0] == "i" and a[2] and sa == 4 or sa < 4) and (b[0] == "i" and b[2] and sb == 4 or sb < 4)
    return ("i", 4, signed)


def acc(t):
    """accessor suffix for a memory value of type t"""
    if t[0] == "f":
        return "F32" if t[1] == 4 else "F64"
    s = size_of(t)
    if t[0] == "i":
        return {1: "8", 2: "16", 4: "32", 8: "64"}[s] + ("S" if t[2] and s <= 4 else "")   # signed reads keep the sign (RD32S)
    return "32"


# ---------------------------------------------------------------- per-function translation
class Func:
    def __init__(self, addr, meta, sigs, converted):
        self.addr = addr
        self.sigs = sigs
        self.converted = converted
        self.globals = {}
        self.locals_mem = {}   # name -> stack offset of locals that live in guest memory
        self.local_meta = {}
        for line in meta:
            p = line.split()
            if p[0] == "GLOBAL":
                # a name with characters C does not allow (a string label "s_..._0<%08x>_0014d798"):
                # without the <...> parts, here and in the draft
                p[1] = re.sub(r"<[^<>]*>", "", p[1])   # as the draft is cleaned in translate()
                self.globals[p[1]] = (int(p[2], 16), type_from_name(p[4]) if p[4] != "undefined" or p[3] == "1"
                                      else ("i", int(p[3]), False))
            elif p[0] == "LOCAL":
                self.local_meta[p[1]] = (int(p[2]), int(p[3]), type_from_name(p[4]))
        self.vars = {}       # name -> type (params and locals held in C variables)
        self.mem_locals = set()
        self.frame = 0
        self.uses_unaff = set()
        self.ctx = None   # type expected by the surrounding assignment (for overlapping accesses)
        self.extraout = set()
        # whether the machine code converts float to int at all (fctiw/fctiwz): without one, Ghidra's
        # (int) casts of floats are bit copies
        self.has_fctiw = has_fctiw(addr)
        self.fctiw_count = sum(1 for _, w in with_tail_calls(addr) if w >> 26 == 63 and ((w >> 1) & 0x3FF) in (14, 15))
        self.direct_int_reads = False   # set in translate() from the draft's casts
        self.float8 = set()   # undefined8 locals assigned a float call result (set in translate())
        self.int_floats = set()   # float variables the draft compares with denormal constants (set in translate())
        self.fdata = {}       # f_XXXXXXXX names that are data (see _translate)
        self.alloca_ptrs = set()
        self.after_call = False   # a call has been emitted (volatile in_ registers are leftovers after it)   # variables holding a dynamically allocated stack block (see assign)
        self.conv_exprs = None   # operands of the draft's fctiw temporaries, when they account for all
        sc, n = stack_conversions(addr)   # float stack slots converted, when they account for every fctiw
        self.stack_conv = sc if sc and n == self.fctiw_count else None
        self.dbl_consts = double_constants(addr)   # values the function loads as doubles (lfd)
        self.fuse = None      # fused multiply-adds: None = count candidates, True = emit them fused
        self.fuse_cands = 0
        self.conv_computed = 0   # (int) casts of float values computed in the draft (first pass)
        self.conv_seen = set()
        self.conv_direct = 0     # (int) casts of float slots read straight from memory (first pass)
        self.labels_seen = set()

    # ---- expressions: return (code, type) for values; lvalues handled in assign()
    def addr_of(self, n):
        """(code, pointee type) of the address of lvalue n"""
        if isinstance(n, c_ast.ID):
            name = n.name
            m = re.match(r"^_(?:[A-Za-z]+_)*([0-9a-f]{8})$", name)
            if m:
                return f"0x{int(m.group(1), 16):X}u", self.ctx or UINT
            if name.startswith("_") and name[1:] in self.local_meta:
                return f"(sp0_ + (uint32_t){self.local_meta[name[1:]][0]})", self.ctx or UINT
            if name in self.globals:
                a, t = self.globals[name]
                return f"0x{a:X}u", t
            if name in self.mem_locals:
                off, _, t = self.local_meta[name]
                return f"(sp0_ + (uint32_t){off})", self.vars.get(name, t)
            raise Fail(f"address of {name}")
        if isinstance(n, c_ast.UnaryOp) and n.op == "*":
            c, t = self.expr(n.expr)
            if t[0] != "p":
                raise Fail("deref of non-pointer")
            return c, t[1]
        if isinstance(n, c_ast.ArrayRef):
            if self.is_array_lvalue(n.name):
                base, at = self.addr_of(n.name)
                bt = ("p", at[1])
            else:
                base, bt = self.expr(n.name)
            if bt[0] == "a":
                bt = ("p", bt[1])
            if bt[0] != "p":
                raise Fail("index of non-pointer")
            i, it = self.expr(n.subscript)
            return f"({base} + (uint32_t)({i}) * {size_of(bt[1])}u)", bt[1]
        if isinstance(n, c_ast.StructRef):
            m = re.match(r"^_(\d+)_(\d+)_$", n.field.name)
            if m and n.type == ".":
                off, size = int(m.group(1)), int(m.group(2))
                base, bt = self.addr_of(n.name)
                return f"({base} + {off}u)", ("i", size if size in (1, 2, 4, 8) else 4, False)
            raise Fail(f"struct member {n.field.name}")
        raise Fail(f"address of {type(n).__name__}")

    def is_array_lvalue(self, n):
        if isinstance(n, c_ast.ID):
            if n.name in self.globals and self.globals[n.name][1][0] == "a":
                return True
            if n.name in self.mem_locals and self.vars.get(n.name, ("i",))[0] == "a":
                return True
        return False

    def load(self, addr, t):
        if t[0] == "a":
            return addr, ("p", t[1])   # arrays decay to their address
        if t[0] == "p" or t[0] == "fn":
            return f"RD32({addr})", t
        return f"RD{acc(t)}({addr})", t

    def expr(self, n):
        if isinstance(n, c_ast.Constant):
            v = n.value
            if n.type in ("float", "double"):
                if v.lower().endswith("f"):
                    return v, ("f", 4)
                # the machine code has no floating-point immediates: a literal is a constant it loaded,
                # a double only when it loads that value with lfd (0x4330000080000000-style magic);
                # otherwise an lfs of a float (0x29E5C's 0.1 is 0.1f: fVar4 * 0.1 is fmuls)
                if float(v.rstrip("lL")) in self.dbl_consts:
                    return v, ("f", 8)
                return f"{v.rstrip('lL')}f", ("f", 4)
            if n.type == "char":
                return v, INT
            if n.type == "string":
                raise Fail("string literal")
            vs = v.rstrip("uUlL")
            big = int(vs, 0) > 0xFFFFFFFF
            return (vs + ("ull" if big else "u" if "u" in v.lower() or int(vs, 0) > 0x7FFFFFFF else "")), \
                   (("i", 8, False) if big else ("i", 4, not ("u" in v.lower() or int(vs, 0) > 0x7FFFFFFF)))
        if isinstance(n, c_ast.ID):
            name = n.name
            if re.match(r"^FUN_ff[0-9a-f]{6}$", name):   # a boot-ROM routine's address, as a value
                return f"0x{name[4:].upper()}u", UINT
            if name == "register0x00000004":   # Ghidra's raw r1: the stack pointer at entry (sp0_)
                return "((uint32_t)sp0_)", UINT
            # in_rN / in_fN (declared in the draft, so they would be uninitialised locals): the register.
            # Read after a call, a volatile one holds what the callee left (Ghidra assumed it was kept:
            # 0xA9E3C passes 0xAAA98's leftovers on to 0xDC358); before any call, its entry value
            m = re.match(r"^in_([rf])(\d+)$", name)
            if m and (m.group(1) == "r" and 3 <= int(m.group(2)) <= 12 or m.group(1) == "f" and int(m.group(2)) <= 13):
                if m.group(1) == "f":
                    return f"g_cpu->f[{m.group(2)}]", ("f", 8)
                if self.after_call:
                    return f"g_cpu->r[{m.group(2)}]", UINT
                self.uses_unaff.add(int(m.group(2)))
                return f"in_r{m.group(2)}_", UINT
            if name in self.extraout:   # a register a callee left: read it after the call
                m = re.match(r"^extraout_([rf])(\d+)(?:_\d+)?$", name)   # _00, _01: later calls
                return f"g_cpu->{m.group(1)}[{m.group(2)}]", self.vars[name]
            if name in self.vars and name not in self.mem_locals:
                t = self.vars[name]
                return name, (("p", t[1]) if t[0] == "a" else t)
            if re.match(r"^f_[0-9A-F]{8}$", name) and name not in self.fdata:   # a function as a value:
                return rom_mirror_value(self.addr, int(name[2:], 16)), ("fn",)   # its address (Ghidra also lists it as a 1-byte global)
            if name in self.globals or name in self.mem_locals:
                a, t = self.addr_of(n)
                return self.load(a, t)
            if name in ("true", "false"):
                return ("1" if name == "true" else "0"), INT
            m = re.match(r"^_(?:[A-Za-z]+_)*([0-9a-f]{8})$", name)
            if m:   # wider access to an address that also holds a smaller symbol
                t = self.ctx or UINT
                return self.load(f"0x{int(m.group(1), 16):X}u", t)
            if name.startswith("_") and name[1:] in self.local_meta:
                off = self.local_meta[name[1:]][0]
                return self.load(f"(sp0_ + (uint32_t){off})", self.ctx or UINT)
            if name == "TBLr":
                return "timebase(g_cpu, 0)", UINT
            if name == "TBUr":
                return "timebase(g_cpu, 1)", UINT
            m = re.match(r"^(?:unaff|in)_r(\d+)$", name)
            if m:
                self.uses_unaff.add(int(m.group(1)))
                return f"in_r{m.group(1)}_", UINT
            if re.match(r"^(?:unaff|in)_cr\d$", name) or re.match(r"^(?:in|unaff)_(XER|CTR|LR|XER_SO|xer_so)\w*$", name):
                return "0", UINT
            if re.match(r"^f_[0-9A-F]{8}$", name):
                return rom_mirror_value(self.addr, int(name[2:], 16)), ("fn",)
            raise Fail(f"identifier {name}")
        if isinstance(n, c_ast.UnaryOp):
            if n.op == "*":
                a, t = self.addr_of(n)
                return self.load(a, t)
            if n.op == "&":
                a, t = self.addr_of(n.expr)
                return a, ("p", t)
            if n.op == "sizeof":
                raise Fail("sizeof")
            if n.op in ("p++", "p--", "++", "--"):
                return self.incdec(n)
            c, t = self.expr(n.expr)
            if n.op == "!":
                return f"(!{c})", INT
            if n.op == "-":
                return f"(-{c})", t if t[0] in ("f",) or size_of(t) >= 4 else INT
            if n.op == "~":
                return f"(~{c})", t if size_of(t) >= 4 else INT
            if n.op == "+":
                return c, t
            raise Fail(f"unary {n.op}")
        if isinstance(n, c_ast.BinaryOp):
            lmul = isinstance(n.left, c_ast.BinaryOp) and n.left.op == "*"
            rmul = isinstance(n.right, c_ast.BinaryOp) and n.right.op == "*"
            if n.op in ("+", "-") and (lmul or rmul):
                # the product Ghidra shows on the left is the fused one (fmadds a,b,c prints as a*b + c);
                # a product only on the right: c + a*b (fmadds) or c - a*b (fnmsubs: -(a*b - c))
                prod, other = (n.left, n.right) if lmul else (n.right, n.left)
                counted = (self.fuse_cands, self.conv_computed, self.conv_direct)   # evaluated again below
                x, xt = self.expr(prod.left)
                y, yt = self.expr(prod.right)
                z, zt = self.expr(other)
                self.fuse_cands, self.conv_computed, self.conv_direct = counted
                rt = arith(arith(xt, yt), zt)
                kept = FUSE_OVR.get(self.addr, (None, None))[1]
                if kept is not None and kept.search(_GEN.visit(prod)):
                    rt = ("i", 4)   # a product the compiler kept apart (stored as a vector temporary)
                if rt[0] == "f" and arith(xt, yt)[0] == "f":
                    if self.fuse is None:
                        self.fuse_cands += 1   # counted on the first pass (see translate)
                    elif self.fuse:
                        # FMADD_ (runtime/decomp_rt.h): one rounding, as fmadds; decompiled code is built
                        # without contraction, so a plain a*b + c would round twice
                        if n.op == "+":
                            e = f"FMADD_({x}, {y}, {z})"
                        elif lmul:   # a*b - c: fmsubs
                            e = f"FMADD_({x}, {y}, -(fpr_t)({z}))"
                        else:   # c - a*b: fnmsubs
                            e = f"-FMADD_({x}, {y}, -(fpr_t)({z}))"
                        # a single-precision result stays float: the machine code rounds again after each
                        # later operation (0x774B8: (c4 * (a*a + b*b)) / k is fmuls, fdivs); double_t_ would
                        # carry the rest of the expression in double on the host
                        # Ghidra types some fmadds sites double ((double)(float)x * (double)k + ...): the
                        # instruction still rounds once to single (0xA8328)
                        if rt[1] == 4 or self.addr in FUSE_SINGLE:
                            return f"((float)RS({e}))", ("f", 4)
                        return f"((double_t_)({e}))", rt
            a, at = self.expr(n.left)
            b, bt = self.expr(n.right)
            op = n.op
            if op in ("+", "-") and at[0] == "p" and bt[0] != "p":
                return f"({a} {op} (uint32_t)({b}) * {size_of(at[1])}u)", at
            if op == "+" and bt[0] == "p" and at[0] != "p":
                return f"({b} + (uint32_t)({a}) * {size_of(bt[1])}u)", bt
            if op == "-" and at[0] == "p" and bt[0] == "p":
                return f"((int32_t)({a} - {b}) / {size_of(at[1])})", INT
            if op in ("==", "!=") and at[0] == "i" and at[1] in (1, 2) and not at[2]:
                # an unsigned byte / halfword compared with a negative constant: Ghidra's -1 is the
                # pattern at that width (0x9D31C: lbz, cmpwi 255; the draft says == -1)
                k = n.right.expr if isinstance(n.right, c_ast.UnaryOp) and n.right.op == "-" else n.right
                if isinstance(k, c_ast.Constant) and k.type == "int":
                    v = int(k.value.rstrip("uUlL"), 0) * (-1 if k is not n.right else 1)
                    if v < 0:
                        b = f"{v & (0xFF if at[1] == 1 else 0xFFFF):#x}u"
            if op in ("==", "!=") and (at[0] == "f" or bt[0] == "f"):
                # an integer in a float slot: the machine code compares integers (0x26138: lwz,
                # cmpwi 1 / 0 / 2, a polygon's type) and Ghidra, typing the slot float, compares
                # with the denormals 1.4013e-45 / 2.8026e-45 (and 0.0). The Dreamcast flushes
                # denormals to zero, so those float compares cannot tell 0, 1 and 2 apart: compare
                # the bits. (Also any variable compared with a denormal: its 0.0 compares.)
                def fbits(k):
                    neg = isinstance(k, c_ast.UnaryOp) and k.op == "-"
                    k = k.expr if neg else k
                    if isinstance(k, c_ast.Constant) and k.type in ("double", "float"):
                        v = float(k.value.rstrip("fFlL")) * (-1 if neg else 1)
                        if v == 0 or abs(v) < 1.17549435e-38:
                            return struct.unpack(">I", struct.pack(">f", v))[0], v != 0
                    return None
                kl, kr = fbits(n.left), fbits(n.right)
                var = n.left if kr else n.right if kl else None
                k = kr or kl
                if k and (k[1] or (isinstance(var, c_ast.ID) and var.name in self.int_floats)):
                    x = a if kr else b
                    return f"(F2BITS((float)({x})) {op} {k[0]:#x}u)", INT
            if op in ("==", "!=", "<", ">", "<=", ">=", "&&", "||"):
                return f"({a} {op} {b})", INT
            if op in ("<<", ">>"):
                t = at if at[0] == "i" and size_of(at) >= 4 else (INT if at[0] != "p" else UINT)
                return f"({a} {op} {b})", t
            rt = arith(at, bt)
            if op in ("/", "%") and rt[0] == "i":
                # the PowerPC's divw / divwu give 0 for a zero divisor (as the recompiled code does,
                # tools/ppc2c.py), so a remainder (a - q * b) is a; C leaves both undefined, and the
                # SH-4's division routine faults (0x9C3CC divided by an animation rate of 0)
                return f"{'IDIV' if op == '/' else 'IMOD'}({a}, {b})", rt
            return f"({a} {op} {b})", rt
        if isinstance(n, c_ast.Cast):
            t = type_from_decl(n.to_type.type)
            # (double)(*fn)(): a call through a pointer whose result the draft takes as a float
            # returns it in f1 (0x36AE4, 0xB6448: was read as the bits of r3)
            if t[0] == "f" and isinstance(n.expr, c_ast.FuncCall) and not isinstance(n.expr.name, c_ast.ID):
                self.float_call = True
            c, ct = self.expr(n.expr)
            if t[0] in ("p", "fn"):
                if ct[0] == "f" and ct[1] == 4:   # a pointer kept in a float slot: its bits (see below)
                    if c.startswith("RDF32(") and c.endswith(")") and _balanced(c[6:-1]):
                        return f"RD32({c[6:-1]})", t
                    return f"F2BITS((float)({c}))", t
                return f"(uint32_t)({c})", t
            if t[0] == "v":
                return f"(void)({c})", t
            if t[0] == "f" and t[1] == 8 and ct[0] == "i" and ct[1] == 8:
                # the PowerPC has no integer-to-float instruction: a 64-bit integer cast to double is
                # a bit reinterpretation (the 0x43300000 int-to-float trick)
                return f"BITS2D({c})", t
            if t[0] == "f" and ct[0] == "i" and ct[1] == 4:
                # (float) of a 32-bit integer: the same bits read as a float (an lfs). The PowerPC has no
                # integer-to-float instruction (conversions use the 0x43300000 trick, BITS2D above), so
                # Ghidra's cast only says the slot was typed int (0xDBB14: (float)piVar3[1])
                return (f"BITS2F({c})" if t[1] == 4 else f"((double_t_)BITS2F({c}))"), t
            if t[0] == "i" and t[1] == 8 and ct[0] == "f":
                return f"D2BITS({c})", t   # likewise the other way: a double's bits (sign-bit tricks)
            direct = ct[0] == "f" and ct[1] == 4 and c.startswith("RDF32(") and c.endswith(")") and _balanced(c[6:-1])
            if t[0] == "i" and ct[0] == "f" and self.fuse is None:
                if direct:
                    self.conv_direct += 1
                else:   # distinct operands: one value cast twice is one fctiw (0xBE428's fVar2)
                    self.conv_seen.add(_GEN.visit(n.expr))
                    self.conv_computed = len(self.conv_seen)
            if t[0] in "ip" and ct[0] == "f" and self.stack_conv is not None:
                # every fctiw converts a float stack slot (see stack_conversions): those slots'
                # casts are the conversions, every other (int) of a float is its bits
                m_ = re.match(r"^RDF32\(\(sp0_ \+ \(uint32_t\)(-?\d+)\)\)$", c)
                if m_ and int(m_.group(1)) in self.stack_conv and t[0] == "i":
                    return f"(({ctype(t)})F2I({c}))", t
                if direct:
                    return f"(({ctype(t)})RD32({c[6:-1]}))", t
                return f"(({ctype(t)})F2BITS((float)({c})))", t
            if t[0] in "ip" and ct[0] == "f" and self.conv_exprs is not None:
                # every fctiw has its stack temporary in the draft (local = (double)(longlong)(int)E):
                # casts of those operands are the conversions, any other (int) of a float is its bits
                # (0xBDF14: param_1[0x98] = (int)local_98 copies a float into an int-typed slot)
                if _GEN.visit(n.expr) in self.conv_exprs and t[0] == "i":
                    return f"(({ctype(t)})F2I({c}))", t
                if direct:
                    return f"(({ctype(t)})RD32({c[6:-1]}))", t
                return f"(({ctype(t)})F2BITS((float)({c})))", t
            if t[0] in "ip" and direct and self.direct_int_reads:
                # every fctiw is accounted for by a cast of a computed value: an (int) of a float slot
                # read is an integer load (0x6F778: (int)param_1[4], a grid size, read with lwz)
                return f"(({ctype(t)})RD32({c[6:-1]}))", t
            if t[0] in "ip" and ct[0] == "f" and ct[1] == 4 and (t[0] == "p" or not self.has_fctiw):
                # a float slot's bits as an integer or a pointer (0x774B8: pfVar6 = (float *)param_2[8],
                # a pointer kept in a float array). Never a conversion; read the slot as an integer when
                # the value comes straight from memory (no float round trip: the SH-4 flushes
                # denormals, which is what small integers and addresses are as floats)
                if c.startswith("RDF32(") and c.endswith(")") and _balanced(c[6:-1]):
                    return f"(({ctype(t)})RD32({c[6:-1]}))", t
                return f"(({ctype(t)})F2BITS((float)({c})))", t
            if t[0] == "i" and ct[0] == "f":
                if not self.has_fctiw:
                    # no fctiw/fctiwz in the function: Ghidra's (int) of a float is a store of its bits
                    # into an int-typed slot (stfs), not a conversion (0x37970: param_1[10] = (int)(float)x)
                    return f"(({ctype(t)})F2BITS((float)({c})))", t
                return f"(({ctype(t)})F2I({c}))", t   # fctiwz: truncate, saturate to int32
            return f"(({ctype(t)})({c}))", t
        if isinstance(n, c_ast.TernaryOp):
            c, _ = self.expr(n.cond)
            a, at = self.expr(n.iftrue)
            b, bt = self.expr(n.iffalse)
            return f"({c} ? {a} : {b})", at
        if isinstance(n, c_ast.FuncCall):
            return self.call(n)
        if isinstance(n, c_ast.Assignment):
            return self.assign(n), ("v",)
        if (isinstance(n, c_ast.StructRef) and n.type == "." and isinstance(n.name, c_ast.ID)
                and n.name.name in self.vars and n.name.name not in self.mem_locals
                and re.match(r"^_(\d+)_(\d+)_$", n.field.name)):
            # a piece of a value held in a C variable (a register parameter: 0xAC4C4's param_1._2_2_):
            # big-endian bytes off..off+size, signed (Ghidra types such pieces short / char)
            m = re.match(r"^_(\d+)_(\d+)_$", n.field.name)
            off, size = int(m.group(1)), int(m.group(2))
            vt = self.vars[n.name.name]
            total = size_of(vt) if vt[0] == "i" else 4
            shift = 8 * (total - off - size)
            ct = {1: "int8_t", 2: "int16_t", 4: "int32_t"}.get(size, "int32_t")
            return f"(({ct})((uint64_t){n.name.name} >> {shift}))", ("i", size if size in (1, 2, 4) else 4, True)
        if isinstance(n, (c_ast.ArrayRef, c_ast.StructRef)):
            a, t = self.addr_of(n)
            return self.load(a, t)
        if isinstance(n, c_ast.ExprList):
            parts = [self.expr(e) for e in n.exprs]
            return "(" + ", ".join(p[0] for p in parts) + ")", parts[-1][1]
        raise Fail(f"expression {type(n).__name__}")

    def incdec(self, n):
        op = "+" if "+" in n.op else "-"
        post = n.op.startswith("p")
        target = n.expr
        if isinstance(target, c_ast.ID) and target.name in self.vars and target.name not in self.mem_locals:
            t = self.vars[target.name]
            step = size_of(t[1]) if t[0] == "p" else 1
            if step == 1:
                return f"({'' if post else op * 2}{target.name}{op * 2 if post else ''})", t
            return f"({target.name} {op}= {step}u)" if not post else f"(({target.name} {op}= {step}u) - ({op}{step}u))", t
        a, t = self.addr_of(target)
        step = size_of(t[1]) if t[0] == "p" else 1
        return f"INCDEC_{acc(t) if t[0] != 'p' else '32'}({a}, {op}{step}, {1 if post else 0})", t

    def lvalue_type(self, lv):
        if isinstance(lv, c_ast.ID):
            if lv.name in self.vars:
                return self.vars[lv.name]
            if lv.name in self.globals:
                return self.globals[lv.name][1]
        return None

    @staticmethod
    def float_store(t, rt, op):
        """a float value stored into an integer slot with no cast in the draft (Ghidra writes (int) for a
        real conversion): the float's bits, as the stfs did (0xBAAC8: param_1[1] = (float)param_1[1] +
        local_28, param_1 an undefined4 *; it stored 476 for 476.0f)"""
        if op != "=" or rt[0] != "f" or t[0] not in "ip":
            return None
        size = 4 if t[0] == "p" else t[1]
        if size == 4 and rt[1] == 4:
            return "WRF32"
        if size == 8 and rt[1] == 8:
            return "WRF64"
        return None

    def assign(self, n):
        op = n.op
        lv = n.lvalue
        m_ = re.match(r"^in_([rf])(\d+)$", lv.name) if isinstance(lv, c_ast.ID) else None
        if m_ and op == "=" and (m_.group(1) == "r" and 3 <= int(m_.group(2)) <= 12 or m_.group(1) == "f" and int(m_.group(2)) <= 13):
            # an in_ register written (0x36AE4's in_r8 = &DAT_00109940): the register itself
            rv, rt = self.expr(n.rvalue)
            if m_.group(1) == "f":
                return f"(g_cpu->f[{m_.group(2)}] = (fpr_t)({rv}))"
            self.after_call = True   # later reads must see this value, not the entry one
            return f"(g_cpu->r[{m_.group(2)}] = (uint32_t)({rv}))"
        # a dynamic stack allocation (alloca): stwux rB, r1, rN stores the back chain at the new
        # stack top and moves r1 there; Ghidra shows *p = register0x00000004 (the entry r1, which is
        # what the back chain holds), or *q = *p for a further block. Move g_cpu->r[1] too, or the
        # callees' frames land on the block (0x77C64). GFRAME's cleanup restores r1 on return.
        if op == "=" and isinstance(lv, c_ast.UnaryOp) and lv.op == "*" and isinstance(lv.expr, c_ast.ID):
            rv_ = n.rvalue
            if isinstance(rv_, c_ast.ID) and rv_.name == "register0x00000004":
                self.alloca_ptrs.add(lv.expr.name)
                q, _ = self.expr(lv.expr)
                return f"(WR32((uint32_t)({q}), (uint32_t)sp0_), g_cpu->r[1] = (uint32_t)({q}))"
            if isinstance(rv_, c_ast.UnaryOp) and rv_.op == "*" and isinstance(rv_.expr, c_ast.ID) \
                    and rv_.expr.name in self.alloca_ptrs:
                self.alloca_ptrs.add(lv.expr.name)
                q, _ = self.expr(lv.expr)
                src, _ = self.expr(rv_.expr)
                return f"(WR32((uint32_t)({q}), RD32((uint32_t)({src}))), g_cpu->r[1] = (uint32_t)({q}))"
        save = self.ctx
        self.ctx = self.lvalue_type(lv)
        rv, rt = self.expr(n.rvalue)
        self.ctx = rt if rt[0] != "v" else save
        if isinstance(lv, c_ast.ID) and ((lv.name.startswith("_") and lv.name[1:] in self.local_meta) or re.match(r"^_(?:[A-Za-z]+_)*[0-9a-f]{8}$", lv.name)):
            a, t = self.addr_of(lv)
            self.ctx = save
            fs = self.float_store(t, rt, op)
            if fs:
                return store_bits64(fs, a, rv)
            w = acc(t).rstrip("S") if t[0] != "p" else "32"
            return store_bits64(f"WR{w}", a, rv) if op == "=" else f"RMW{w}({a}, {op[:-1]}, {rv})"
        self.ctx = save
        if isinstance(lv, c_ast.ID) and lv.name in self.vars and lv.name not in self.mem_locals:
            t = self.vars[lv.name]
            if op in ("+=", "-=") and t[0] == "p":
                return f"({lv.name} {op} (uint32_t)({rv}) * {size_of(t[1])}u)"
            if op == "=" and t[0] in "ip" and t[1:2] != (8,) and rt[0] == "f" and rt[1] == 4:
                return f"({lv.name} = ({ctype(t)})F2BITS((float)({rv})))"   # implicit: the bits
            return f"({lv.name} {op} ({ctype(t)})({rv}))" if op == "=" else f"({lv.name} {op} {rv})"
        a, t = self.addr_of(lv)
        if t[0] == "a":
            raise Fail("assignment to array")
        fs = self.float_store(t, rt, op)
        if fs:
            return store_bits64(fs, a, rv)
        w = acc(t).rstrip("S") if t[0] != "p" else "32"
        if op == "=":
            return store_bits64(f"WR{w}", a, rv)
        bop = op[:-1]
        if t[0] == "p" and bop in ("+", "-"):
            rv = f"(uint32_t)({rv}) * {size_of(t[1])}u"
        return f"RMW{w}({a}, {bop}, {rv})"

    def call(self, n):
        float_ret, self.float_call = getattr(self, "float_call", False), False
        args = [self.expr(e) for e in (n.args.exprs if n.args else [])]
        if isinstance(n.name, c_ast.ID):
            name = n.name.name
            if name == "LZCOUNT":   # cntlzw: leading zeros of a 32-bit value (32 for 0)
                (a, _), = args
                return f"((uint32_t)((uint32_t)({a}) ? __builtin_clz((uint32_t)({a})) : 32))", UINT
            if name in ("__fmadd", "__fmsub", "__fnmadd", "__fnmsub"):
                # hand-edited drafts (decomp/hand/*.c): a fused multiply-add as the machine code does it,
                # one rounding to single (fmadds / fmsubs / fnmadds / fnmsubs); Ghidra's C rounds the
                # product first
                (a, _), (b, _), (cc, _) = args
                e = f"FMADD_({a}, {b}, {'' if name in ('__fmadd', '__fnmadd') else '-'}(fpr_t)({cc}))"
                return (f"((float)RS(-({e})))" if "fn" in name else f"((float)RS({e}))"), ("f", 4)
            if name in ("CONCAT44", "CONCAT22", "CONCAT11", "CONCAT31", "CONCAT13", "CONCAT12", "CONCAT21",
                        "CARRY4", "SCARRY4", "SBORROW4", "ZEXT48", "SEXT48", "SUB84", "SUB42", "SUB41", "SUB21"):
                t = {"CONCAT44": ("i", 8, False), "ZEXT48": ("i", 8, False), "SEXT48": ("i", 8, True)}.get(
                    name, ("i", 4, False) if name.startswith(("CONCAT", "SUB")) else INT)
                if name.startswith("CONCAT"):
                    # a float-typed part stands for its bits: the int-to-double trick flips the sign bit
                    # of an int kept in a float-typed slot, which Ghidra prints as -slot (0x1A494)
                    fixed = []
                    for a_, at_ in args:
                        if at_[0] == "f":
                            m_ = re.match(r"^\(-RDF32\((.*)\)\)$", a_)
                            if m_ and _balanced(m_.group(1)):
                                a_ = f"(RD32({m_.group(1)}) ^ 0x80000000u)"
                            elif a_.startswith("RDF32(") and a_.endswith(")") and _balanced(a_[6:-1]):
                                a_ = f"RD32({a_[6:-1]})"
                            else:
                                a_ = f"F2BITS((float)({a_}))"
                        fixed.append((a_, at_))
                    args = fixed
                return f"{name}({', '.join(a for a, _ in args)})", t
            if re.match(r"^f_[0-9A-F]{8}$", name):
                return self.direct_call(int(name[2:], 16), args)
            if re.match(r"^FUN_ff[0-9a-f]{6}$", name):
                # code in boot ROM (0xFFCAC018: the copy 0x2BE1C checks the RAM program against): the
                # machine code calls it through a pointer, so dispatch it the same way
                return self.bridge_call(f"call_indirect(g_cpu, 0x{name[4:].upper()}u)", None, args)
            if name in ("instructionSynchronize", "sync", "eieio", "dataCacheBlockFlush",
                        "dataCacheBlockStore", "dataCacheBlockInvalidate", "instructionCacheBlockInvalidate"):
                return "((void)0)", ("v",)
            if name == "ABS":
                return f"FABS({args[0][0]})", args[0][1]
            if name == "NAN":
                return f"isnan({args[0][0]})", INT
            raise Fail(f"call {name}")
        # call through a pointer: (*(code *)x)(args) or (*x)(args)
        fexpr = n.name
        if isinstance(fexpr, c_ast.UnaryOp) and fexpr.op == "*":
            fexpr = fexpr.expr
        target, _ = self.expr(fexpr)
        return self.bridge_call(f"call_indirect(g_cpu, {target})", (("f", 8), [], "f1") if float_ret else None, args)

    def direct_call(self, target, args):
        sig = self.sigs.get(target)
        if target in self.converted and sig is not None:
            ret = sig[0]
            params = sig[1]
            if len(params) != len(args):   # the caller's view differs: pass registers
                return self.bridge_call(f"f_{target:08X}(g_cpu)", sig, args)
            # as the bridge passes them: a float argument for an integer register is its bits
            # exactly as the bridge passes them: into the register (a float argument for an integer
            # register as its bits), then read back as the callee's bridge reads it (a float
            # parameter in an integer register from its bits: 0xB6338's callers pass integers there)
            def dcast(p, a, t):
                if p[0][0] == "i" and p[0][1] == 8:   # a register pair
                    return f"({ctype(p[0])})({a})"
                ireg = re.match(r"r\d+(:|$)", p[1])
                if ireg:
                    reg = f"F2BITS((float)({a}))" if t[0] == "f" else f"(uint32_t)({a})"
                    if p[0][0] == "f" and p[0][1] == 4:
                        return f"BITS2F({reg})"
                    return f"({ctype(p[0])})({reg})"
                if re.match(r"f\d+(:|$)", p[1]):
                    return f"({ctype(p[0])})((fpr_t)({a}))"
                return f"({ctype(p[0])})((uint32_t)({a}))" if t[0] != "f" and p[0][0] != "f" else f"({ctype(p[0])})({a})"
            cast = [dcast(p, a, t) for p, (a, t) in zip(params, args)]
            self.after_call = True
            kind = 'DCALLV' if ret[0] == 'v' else 'DCALL'
            if not cast or (os.environ.get("DECOMP_DCALL_LEAF") and target in DCALL_LEAF):
                return f"{kind}(d_{target:08X}({', '.join(cast)}))", ret
            # the arguments also go to the callee's registers, as through the bridge: a callee may
            # pass them on to a call without naming them (0x14A48: its r3 / r4 to an indirect call)
            tmps, sets = [], []
            for k, (p, c) in enumerate(zip(params, cast)):
                t = ctype(p[0])
                tmps.append(f"{t} da{k}_ = {c};")
                sm = re.match(r"([rf])(\d+)(?::\d+)?$", p[1])
                st = re.match(r"Stack\[0x([0-9a-fA-F]+)\]", p[1])
                if sm and sm.group(1) == "f":
                    sets.append(f"g_cpu->f[{sm.group(2)}] = (fpr_t)(da{k}_);")
                elif sm and p[0][0] == "f":
                    sets.append(f"g_cpu->r[{sm.group(2)}] = F2BITS((float)(da{k}_));")
                elif sm:
                    sets.append(f"g_cpu->r[{sm.group(2)}] = (uint32_t)(da{k}_);")
                elif st and p[0][0] != "f":
                    sets.append(f"WR32(g_cpu->r[1] + 0x{st.group(1)}u, (uint32_t)(da{k}_));")
            call = f"d_{target:08X}({', '.join(f'da{k}_' for k in range(len(cast)))})"
            return f"{kind}R({' '.join(tmps + sets)}, {call})", ret
        return self.bridge_call(f"f_{target:08X}(g_cpu)", sig, args)

    def bridge_call(self, call, sig, args):
        self.after_call = True
        """arguments into registers (the callee's storage when known, else r3.. / f1..)"""
        sets = []
        gi, fi = 3, 1
        params = sig[1] if sig else None
        # the callee's registers by kind: float arguments take its float registers in order,
        # integer arguments its integer registers (drafts can disagree on how many there are)
        rq = [p[1] for p in params if p[1].startswith("r")] if params else []
        fq = [p[1] for p in params if p[1].startswith("f")] if params else []
        # the same count as the signature: by position (drafts are made against the committed
        # signatures, which may pass a float in an integer register, e.g. 0xB6320's r4-r6)
        positional = params is not None and len(params) == len(args)
        sq = [p[1] for p in params if p[1].startswith("Stack")] if params else []
        for k, (a, t) in enumerate(args):
            q = fq if t[0] == "f" else rq
            stor = params[k][1] if positional else (q.pop(0) if q else (sq.pop(0) if sq and t[0] != "f" else None))
            sm = re.match(r"([rf])(\d+)", stor) if stor else None
            st = re.match(r"Stack\[0x([0-9a-fA-F]+)\]", stor) if stor else None
            if st and t[0] != "f":
                # a ninth+ integer argument: the outgoing parameter area at the caller's r1 + offset
                # (0x2DE28 passes nine to 0x2DD34; it went to r11 and the callee read a stale slot)
                sets.append(f"WR32(g_cpu->r[1] + 0x{st.group(1)}u, (uint32_t)({a}));")
                continue
            if sm and sm.group(1) == "f":
                sets.append(f"g_cpu->f[{sm.group(2)}] = (fpr_t)({a});")
                fi = max(fi, int(sm.group(2)) + 1)
            elif sm and t[0] == "f":   # a float argument in an integer register: its bits
                sets.append(f"g_cpu->r[{sm.group(2)}] = F2BITS((float)({a}));")
                gi = max(gi, int(sm.group(2)) + 1)
            elif sm:
                sets.append(f"g_cpu->r[{sm.group(2)}] = (uint32_t)({a});")
                gi = max(gi, int(sm.group(2)) + 1)   # extra arguments follow, not overwrite
            elif t[0] == "f":
                sets.append(f"g_cpu->f[{fi}] = (fpr_t)({a});")
                fi += 1
            else:
                sets.append(f"g_cpu->r[{gi}] = (uint32_t)({a});")
                gi += 1
        ret = sig[0] if sig else UINT
        rstor = sig[2] if sig else "r3"
        if ret[0] == "v":
            get, rt = "g_cpu->r[3]", UINT   # the draft says void, the caller uses r3: trust the caller
        elif rstor.startswith("f"):
            get, rt = "g_cpu->f[1]", ret
        elif ret[0] == "i" and ret[1] == 8:
            get, rt = ("(((uint64_t)g_cpu->r[4] << 32) | g_cpu->r[3])" if rstor == "r4r3" else
                       "(((uint64_t)g_cpu->r[3] << 32) | g_cpu->r[4])"), ret
        else:
            get, rt = "g_cpu->r[3]", ret
        return f"RCALL({' '.join(sets)} g_cpu->lr = DRET_; {call};, {get})", rt

    # ---- statements
    def stmt(self, n, ind):
        p = "    " * ind
        if n is None:
            return [p + ";"]
        if isinstance(n, c_ast.Compound):
            out = [p + "{"]
            for s in n.block_items or []:
                out += self.stmt(s, ind + 1)
            return out + [p + "}"]
        if isinstance(n, c_ast.Decl):
            return self.decl(n, p)
        if isinstance(n, c_ast.If):
            c, _ = self.expr(n.cond)
            out = [p + f"if ({c})"] + self.stmt(n.iftrue, ind + 1)
            if n.iffalse is not None:
                out += [p + "else"] + self.stmt(n.iffalse, ind + 1)
            return out
        if isinstance(n, c_ast.While):
            c, _ = self.expr(n.cond)
            return [p + f"while ({c})", p + "{", p + "    DPOLL();"] + self.stmt(n.stmt, ind + 1) + [p + "}"]
        if isinstance(n, c_ast.DoWhile):
            c, _ = self.expr(n.cond)
            return [p + "do", p + "{", p + "    DPOLL();"] + self.stmt(n.stmt, ind + 1) + [p + f"}} while ({c});"]
        if isinstance(n, c_ast.For):
            i = self.expr(n.init)[0] if n.init is not None and not isinstance(n.init, c_ast.DeclList) else ""
            c = self.expr(n.cond)[0] if n.cond is not None else ""
            s = self.expr(n.next)[0] if n.next is not None else ""
            return [p + f"for ({i}; {c}; {s})", p + "{", p + "    DPOLL();"] + self.stmt(n.stmt, ind + 1) + [p + "}"]
        if isinstance(n, c_ast.Return):
            if n.expr is None:
                return [p + "return;"]
            c, _ = self.expr(n.expr)
            return [p + f"return {c};"]
        if isinstance(n, c_ast.Switch):
            c, _ = self.expr(n.cond)
            return [p + f"switch ({c})"] + self.stmt(n.stmt, ind + 1)
        if isinstance(n, c_ast.Case):
            out = [p + f"case {self.expr(n.expr)[0]}:"]
            for s in n.stmts or []:
                out += self.stmt(s, ind + 1)
            return out
        if isinstance(n, c_ast.Default):
            out = [p + "default:"]
            for s in n.stmts or []:
                out += self.stmt(s, ind + 1)
            return out
        if isinstance(n, c_ast.Label):
            self.labels_seen.add(n.name)
            return [p + f"{n.name}:"] + self.stmt(n.stmt, ind)
        if isinstance(n, c_ast.Goto):
            if n.name in self.labels_seen:   # backward: a loop
                return [p + f"{{ DPOLL(); goto {n.name}; }}"]
            return [p + f"goto {n.name};"]
        if isinstance(n, c_ast.Break):
            return [p + "break;"]
        if isinstance(n, c_ast.Continue):
            return [p + "continue;"]
        if isinstance(n, c_ast.EmptyStatement):
            return [p + ";"]
        c, _ = self.expr(n)
        return [p + c + ";"]

    def decl(self, n, p):
        t = type_from_decl(n.type)
        if n.name in self.float8 and t[0] == "i" and t[1] == 8:
            t = ("f", 8)   # an undefined8 that holds a float call result (see translate)
        self.vars[n.name] = t
        m = re.match(r"^(in|unaff)_([rf])(\d+)$", n.name)
        if m:   # a register the function reads before writing: its value at entry
            return [p + f"{ctype(t)} {n.name} = ({ctype(t)})g_cpu->{m.group(2)}[{m.group(3)}];"]
        if re.match(r"^extraout_[rf]\d+(?:_\d+)?$", n.name):
            self.extraout.add(n.name)
            return []
        if n.name in self.mem_locals:
            return []   # lives in guest memory
        if t[0] == "a":
            raise Fail(f"array local {n.name} not in memory")
        if n.init is not None:
            c, _ = self.expr(n.init)
            return [p + f"{ctype(t)} {n.name} = ({ctype(t)})({c});"]
        return [p + f"{ctype(t)} {n.name};"]


def find_mem_locals(fdef, local_meta):
    """locals whose address is taken, arrays, and piece-accessed locals live in guest memory"""
    names = set()

    class V(c_ast.NodeVisitor):
        def visit_UnaryOp(self, n):
            if n.op == "&" and isinstance(n.expr, c_ast.ID):
                names.add(n.expr.name)
            self.generic_visit(n)

        def visit_ID(self, n):
            if n.name.startswith("_") and n.name[1:] in local_meta:   # _local_.., _sStack_90: a wider
                names.add(n.name[1:])                                  # access at that local

        def visit_StructRef(self, n):
            if isinstance(n.name, c_ast.ID):
                names.add(n.name.name)
            self.generic_visit(n)

        def visit_Decl(self, n):
            if isinstance(n.type, c_ast.ArrayDecl):
                names.add(n.name)
            self.generic_visit(n)
    V().visit(fdef)

    class First(c_ast.NodeVisitor):
        """a local read before anything assigns it (in program order) holds what the stack slot held:
        0xC4C9C's local_28 = f(local_28, 0) passes its slot r31 + 40, uninitialised the first time"""
        def __init__(self):
            self.written = set()

        def visit_Assignment(self, a):
            self.visit(a.rvalue)
            if isinstance(a.lvalue, c_ast.ID):
                if a.op != "=" and a.lvalue.name in local_meta and a.lvalue.name not in self.written:
                    names.add(a.lvalue.name)
                self.written.add(a.lvalue.name)
            else:
                self.visit(a.lvalue)

        def visit_Decl(self, n):
            if n.init is not None:
                self.visit(n.init)
                self.written.add(n.name)

        def visit_ID(self, n):
            if n.name in local_meta and n.name not in self.written:
                names.add(n.name)
    First().visit(fdef.body)
    names = {n for n in names if n in local_meta}
    if names:
        # a callee given one local's address may write past it into its neighbours (a struct
        # Ghidra split into pieces): then every stack local lives at its offset in guest memory
        names = set(local_meta)
    return names


def load_meta(addr):
    path = os.path.join(HAND, f"{addr:08X}.txt")
    if not os.path.exists(path):
        path = os.path.join(META, f"{addr:08X}.txt")
    if not os.path.exists(path):
        return None
    out = []
    for line in open(path).read().splitlines():
        q = line.split(" ", 2)
        if q[0] in ("GLOBAL", "LOCAL") and len(q) > 2:   # names as Ghidra's C prints them: characters
            line = f"{q[0]} {re.sub(r'[^A-Za-z0-9_<>]', '_', q[1])} {q[2]}"   # outside identifiers become _ (<...> is stripped later)
        out.append(line)                                 # (PTR_s_BATTERY_..._2.3_0017107c)
    return out


def signature(meta):
    """(return type, [(param type, storage)], return storage)"""
    ret, rstor, params = ("v",), "-", []
    for line in meta:
        p = line.split()
        if p[0] == "SIG":
            ret = type_from_name(p[1]) if p[1] not in ("void",) else ("v",)
            if re.match(r"^undefined\d$", p[1]):
                ret = ("i", int(p[1][9:]), False)
            rstor = p[2]
            swapped = "r4:4,r3:4" in rstor   # r4 holds the high half
            if swapped or "r3:4,r4:4" in rstor:
                ret = ("i", 8, False)
            rstor = "r4r3" if swapped else rstor.split(":")[0].split(",")[-1]
        elif p[0] == "PARAM":
            t = type_from_name(p[3])
            if p[5].startswith("f") and t[0] != "f":   # untyped value in a float register: a double
                t = ("f", 8)
            params.append((t, p[5]))
    return ret, params, rstor


def preprocess(src):
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//.*", "", src)
    return src


_RAM = None
def prologue(addr):
    """the original function's stack frame: (frame size, [(offset from the new r1, kind, register)])
    from its PowerPC prologue (stwu r1,-N(r1); mflr r0; stw/stfd/stmw into the frame), so the
    decompiled version can lay out its stack exactly as the original (later calls then run at the
    same stack addresses, and code that reads stale stack sees the same bytes)"""
    global _RAM
    if _RAM is None:
        path = os.path.join(ROOT, "build", "ram.bin")
        _RAM = open(path, "rb").read() if os.path.exists(path) else b""
    if addr + 4 > len(_RAM):
        return 0, []
    size, stores, lr_in_r0, fp = 0, [], False, False
    for k in range(24):
        a = addr + 4 * k
        if a + 4 > len(_RAM):
            break
        x = int.from_bytes(_RAM[a:a + 4], "big")
        op, rs, ra, d = x >> 26, (x >> 21) & 31, (x >> 16) & 31, x & 0xFFFF
        d = d - 0x10000 if d & 0x8000 else d
        if op == 37 and rs == 1 and ra == 1 and not size:     # stwu r1,-N(r1)
            size = -d
        elif x == 0x7C0802A6:                                 # mflr r0
            lr_in_r0 = True
        elif op == 36 and ra == 1 and size:                   # stw rS,d(r1)
            if rs == 0 and lr_in_r0:
                stores.append((d, "lr", 0))
            elif rs >= 13:
                stores.append((d, "r", rs))
            else:
                break
        elif x == 0x7C3F0B78 and size:                        # mr r31,r1 (frame pointer)
            fp = True
        elif op == 36 and ra == 31 and fp and 3 <= rs <= 10:  # stw rN,d(r31): an argument spilled
            stores.append((d, "arg", rs))                     # (unoptimised code; callees' stale
        elif op == 54 and ra == 31 and fp and 1 <= rs <= 8:   # stack reads see it: 0xC4C9C)
            stores.append((d, "farg", rs))
        elif op == 47 and ra == 1 and size:                   # stmw rS,d(r1)
            for r in range(rs, 32):
                stores.append((d + 4 * (r - rs), "r", r))
        elif op == 54 and ra == 1 and size and rs >= 14:      # stfd fS,d(r1)
            stores.append((d, "f", rs))
        else:
            break
    return size, stores


def gsave_desc(size, stores):
    """(lr saved, GPR run, FPR run) for GSAVE_FRAME when the prologue's stores are LR at size + 4, one
    run of consecutive GPRs at consecutive words and one of consecutive FPRs at consecutive doubles
    (offsets word-aligned, inside the frame); None otherwise (the stores are written out one by one)"""
    g = sorted((r, o) for o, k, r in stores if k == "r")
    f = sorted((r, o) for o, k, r in stores if k == "f")
    lr = [o for o, k, _ in stores if k == "lr"]
    if any(k not in ("r", "f", "lr") for _, k, _ in stores) or lr not in ([], [size + 4]) or size >= 0x10000:
        return None
    def run(x, step):
        if not x:
            return 0
        if any(x[i + 1][0] != x[i][0] + 1 or x[i + 1][1] != x[i][1] + step for i in range(len(x) - 1)):
            return None
        if x[0][1] < 4 or x[0][1] % 4 or x[-1][1] + step > size:
            return None
        return (x[0][0] << 24) | (len(x) << 16) | x[0][1]
    gd, fd = run(g, 4), run(f, 8)
    if gd is None or fd is None:
        return None
    return (1 if lr else 0), gd, fd


# ---- the machine code itself (build/ram.bin), not the generated C: build/gen changes with every
# build (a hybrid build leaves out the decompiled functions), so lookups there were not repeatable
_RAM = None
_FUNCS = None
def _code():
    global _RAM, _FUNCS
    if _RAM is None:
        _RAM = open(os.path.join(ROOT, "build", "ram.bin"), "rb").read()
        _FUNCS = sorted(int(x, 16) for x in open(os.path.join(ROOT, "build", "funcs.txt")).read().split())
    return _RAM, _FUNCS


def double_constants(addr):
    """the values of the 8-byte floating-point loads at constant addresses in a function"""
    import struct
    ram, _ = _code()
    out = set()
    for a, ks in const_access_widths(addr, kinds=True).items():
        if (8, True) in ks and a + 8 <= len(ram):
            out.add(struct.unpack(">d", ram[a:a + 8])[0])
    return out


def stack_conversions(addr):
    """(stack offsets relative to the entry r1 that an lfs loads straight into an fctiw / fctiwz,
    number of fctiws explained that way): the conversions of float stack slots (0x1A494:
    (int)local_c8 of a float a callee wrote). The frame is the entry stwu r1, -n(r1)."""
    words = with_tail_calls(addr)
    if not words:
        return set(), 0
    w0 = words[0][1]
    if w0 >> 26 != 37 or ((w0 >> 16) & 31) != 1 or ((w0 >> 21) & 31) != 1:
        return set(), 0
    frame = -((w0 & 0xFFFF) - 0x10000 if w0 & 0x8000 else (w0 & 0xFFFF))
    loaded, out, n = {}, set(), 0
    for _, w in words[1:]:
        op = w >> 26
        if op == 48 and ((w >> 16) & 31) == 1:   # lfs fD, d(r1)
            d = (w & 0xFFFF) - 0x10000 if w & 0x8000 else (w & 0xFFFF)
            loaded[(w >> 21) & 31] = d - frame
            continue
        if op == 63 and ((w >> 1) & 0x3FF) in (14, 15):   # fctiw / fctiwz fD, fB
            b = (w >> 11) & 31
            if b in loaded:
                out.add(loaded[b])
                n += 1
            loaded.pop((w >> 21) & 31, None)
            continue
        if op in (48, 49, 50, 51) or op in (59, 63):   # other writes of an FPR
            loaded.pop((w >> 21) & 31, None)
    return out, n


_JT = None
def _jump_tables():
    """{bctr address: [case targets]} from build/jumptables.txt (written by tools/ppc2c.py)"""
    global _JT
    if _JT is None:
        _JT = {}
        path = os.path.join(ROOT, "build", "jumptables.txt")
        if os.path.exists(path):
            for line in open(path):
                f = line.split()
                if len(f) > 1:
                    _JT[int(f[0], 16)] = [int(x, 16) for x in f[1:]]
    return _JT


_BODY = {}
def func_words(addr):
    """(address, instruction word) of a function's body, in address order: the code reachable from its
    entry (branches followed; a path ends at blr / bctr / rfi or a branch into another function). The
    span to the next function entry can hold other code (0x6F778's runs on to 0x73E58)."""
    if addr in _BODY:
        return _BODY[addr]
    import struct
    ram, funcs = _code()
    fs = set(funcs)
    seen, todo = set(), [addr]
    def rd(a):
        return struct.unpack(">I", ram[a:a + 4])[0] if 0 <= a < len(ram) - 3 else 0
    while todo and len(seen) < 0x4000:
        a = todo.pop()
        while a not in seen and 0 <= a < len(ram) - 3:
            if a != addr and a in fs:
                break   # ran into another function (fall-through: with_tail_calls adds it)
            seen.add(a)
            w = rd(a)
            op = w >> 26
            if w == 0x4E800420 and a in _jump_tables():   # bctr of a switch: its cases (ppc2c's tables)
                todo.extend(t for t in _jump_tables()[a] if t not in fs)
                break
            if w in (0x4E800020, 0x4E800420, 0x4C000064):   # blr, bctr, rfi
                break
            if op == 18:   # b / bl
                d = w & 0x03FFFFFC
                if d & 0x02000000:
                    d -= 0x04000000
                t = (a + d) & 0xFFFFFFFF if not w & 2 else d & 0xFFFFFFFF
                if w & 1:   # bl: a call, continue after it
                    a += 4
                    continue
                if t not in fs:
                    todo.append(t)
                break
            if op == 16:   # bc: both ways
                d = w & 0xFFFC
                if d & 0x8000:
                    d -= 0x10000
                t = (a + d) & 0xFFFFFFFF if not w & 2 else d & 0xFFFFFFFF
                if not w & 1 and t not in fs:
                    todo.append(t)
                if ((w >> 21) & 0x14) == 0x14:   # branch always
                    break
            a += 4
    _BODY[addr] = [(a, rd(a)) for a in sorted(seen)]
    return _BODY[addr]


def rom_mirror_value(addr, v):
    """a function symbol used as a value. Ghidra names a small constant after the boot-ROM function
    at 0xFFF00000 + it (0x54DA8 / 0x8A810: li r3,0x1400 became f_FFF01400; 0x127F8 / 0xD337C /
    0xD33D0: 0x1300): the value is the constant, unless the function's own code builds the
    0xFFF0xxxx address (lis rD,0xFFF0)"""
    if 0xFFF00000 <= v < 0xFFF10000:
        if not any(w >> 26 == 15 and (w >> 16) & 31 == 0 and w & 0xFFFF == 0xFFF0 for _, w in func_words(addr)):
            return f"0x{v - 0xFFF00000:X}u"
    return f"0x{v:08X}u"


def materialises(addr, value):
    """does the function build value in a register (lis rD,hi then addi / ori rD,rD,lo)?"""
    hi = {}
    for _, w in func_words(addr):
        op, d, a, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        if op == 15 and a == 0:
            hi[d] = imm << 16
        elif op in (14, 24) and a in hi:
            v = (hi[a] + (imm - 0x10000 if op == 14 and imm & 0x8000 else imm)) & 0xFFFFFFFF if op == 14 else hi[a] | imm
            if v == value:
                return True
    return False


def with_tail_calls(addr, depth=4):
    """the function's words plus those of functions it branches into at its end (b, not bl):
    Ghidra's draft of 0x9A318 includes 0x9A33C, which it runs into"""
    _, funcs = _code()
    fs = set(funcs)
    out, seen, todo = [], set(), [addr]
    while todo and len(seen) < depth:
        a = todo.pop(0)
        if a in seen:
            continue
        seen.add(a)
        ws = func_words(a)
        out += ws
        for la, lw in ws:
            # an instruction that does not end its path and is followed by another function's entry:
            # it runs into that function
            if la + 4 in fs and la + 4 not in seen and not (
                    lw in (0x4E800020, 0x4E800420, 0x4C000064) or (lw >> 26 == 18 and not lw & 1)):
                todo.append(la + 4)
        for ia, w in ws:
            if w >> 26 == 18 and not (w & 3):   # b (relative, no link)
                d = w & 0x03FFFFFC
                if d & 0x02000000:
                    d -= 0x04000000
                t = (ia + d) & 0xFFFFFFFF
                if t in fs and t not in seen:
                    todo.append(t)
    return out


_DFORM = {34: 1, 35: 1, 40: 2, 41: 2, 42: 2, 43: 2, 32: 4, 33: 4, 38: 1, 39: 1, 44: 2, 45: 2, 36: 4, 37: 4,
          48: 4, 49: 4, 50: 8, 51: 8, 52: 4, 53: 4, 54: 8, 55: 8}   # loads/stores: bytes
_XFORM = {23: 4, 151: 4, 87: 1, 215: 1, 279: 2, 407: 2, 343: 2, 534: 4, 662: 4, 790: 2, 918: 2,
          535: 4, 663: 4, 599: 8, 727: 8}   # indexed (op 31) loads/stores, incl. byte-reversed: bytes


def has_fctiw(addr):
    """the function (with what it branches into) converts float to int (fctiw / fctiwz)"""
    return any(w >> 26 == 63 and ((w >> 1) & 0x3FF) in (14, 15) for _, w in with_tail_calls(addr))


def const_access_widths(addr, kinds=False):
    """{address: {bytes}} of the loads and stores at constant addresses (a register set by lis/addi/ori/mr,
    then an access at it plus an offset or indexed by another constant): the widths of Ghidra's
    RamXXXXXXXX references, which have no GLOBAL line (addresses in the volatile I/O blocks)"""
    regs, out = {}, {}
    for a, w in with_tail_calls(addr):
        op = w >> 26
        rd, ra, rb = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
        simm = w & 0xFFFF
        simm = simm - 0x10000 if simm & 0x8000 else simm
        if op == 15:   # addis / lis
            base = 0 if ra == 0 else regs.get(ra)
            if base is None:
                regs.pop(rd, None)
            else:
                regs[rd] = (base + (simm << 16)) & 0xFFFFFFFF
            continue
        if op == 14:   # addi / li
            base = 0 if ra == 0 else regs.get(ra)
            if base is None:
                regs.pop(rd, None)
            else:
                regs[rd] = (base + simm) & 0xFFFFFFFF
            continue
        if op == 24:   # ori: rA = rS | uimm
            if rd in regs:
                regs[ra] = regs[rd] | (w & 0xFFFF)
            else:
                regs.pop(ra, None)
            continue
        if op == 31 and ((w >> 1) & 0x3FF) == 444 and rd == rb:   # mr rA, rS
            if rd in regs:
                regs[ra] = regs[rd]
            else:
                regs.pop(ra, None)
            continue
        if op in _DFORM:
            base = 0 if ra == 0 else regs.get(ra)
            if base is not None:   # kinds: (bytes, a floating-point load or store)
                out.setdefault((base + simm) & 0xFFFFFFFF, set()).add((_DFORM[op], op >= 48) if kinds else _DFORM[op])
            if op % 2 == 1 or op in (35, 41, 43, 33, 39, 45, 37, 49, 51, 53, 55):   # update forms change rA
                regs.pop(ra, None)
            if op in (34, 35, 40, 41, 42, 43, 32, 33):   # integer loads write rD
                regs.pop(rd, None)
            continue
        if op == 31 and ((w >> 1) & 0x3FF) in _XFORM:
            xo = (w >> 1) & 0x3FF
            base = 0 if ra == 0 else regs.get(ra)
            if base is not None and rb in regs:
                out.setdefault((base + regs[rb]) & 0xFFFFFFFF, set()).add(
                    (_XFORM[xo], xo in (535, 663, 599, 727)) if kinds else _XFORM[xo])
            if xo in (23, 87, 279, 343, 534, 790):   # integer loads write rD
                regs.pop(rd, None)
            continue
        if op in (18, 16, 19):   # branches: no register writes (bl clobbers volatile regs: forget them)
            if w & 1:
                for r in list(regs):
                    if 3 <= r <= 12 or r == 0:
                        regs.pop(r)
            continue
        # anything else may write rD or rA: forget both (conservative)
        regs.pop(rd, None)
        regs.pop(ra, None)
    return out


def store_bits64(fs, a, rv):
    """a store; WRF64(a, BITS2D(x)) (64 bits put together as a double, e.g. the int-to-float trick's
    0x43300000:x) stores the bits themselves: the same bytes on the host, and on the Dreamcast (where
    doubles are kept as floats) the original's bytes instead of a float's double, read back as the
    same value; no conversion, no double store"""
    if fs == "WRF64" and rv.startswith("BITS2D(") and rv.endswith(")") and _balanced(rv[7:-1]):
        return f"WR64({a}, {rv[7:-1]})"
    return f"{fs}({a}, {rv})"


def _balanced(x):
    """x is one expression: parentheses balance and never close below the start"""
    d = 0
    for ch in x:
        d += (ch == "(") - (ch == ")")
        if d < 0:
            return False
    return d == 0


_BB_SIZE = {"RD8": 1, "RD8S": 1, "RD16": 2, "RD16S": 2, "RD32": 4, "RD32S": 4, "RDF32": 4,
            "WR8": 1, "WR16": 2, "WR32": 4, "WRF32": 4}
_BB_CALL = re.compile(r"\b(RDF32|RD32S|RD32|RD16S|RD16|RD8S|RD8|WRF32|WR32|WR16|WR8)\(")


def _bb_args(text, i):
    """the arguments of the call whose '(' is at text[i]: (list of argument strings, index after ')')"""
    d, start, args = 0, i + 1, []
    for j in range(i, len(text)):
        ch = text[j]
        if ch == "(":
            d += 1
        elif ch == ")":
            d -= 1
            if d == 0:
                args.append(text[start:j])
                return args, j + 1
        elif ch == "," and d == 1:
            args.append(text[start:j])
            start = j + 1
    return None, len(text)


def _bb_addr(a):
    """'param_N' plus a constant offset, through casts and parentheses: (name, offset) or None"""
    a = a.strip()
    while True:
        if a.startswith("(uint32_t)"):
            a = a[len("(uint32_t)"):].strip()
        elif a.startswith("(") and a.endswith(")") and _balanced(a[1:-1]):
            a = a[1:-1].strip()
        else:
            break
    m = re.fullmatch(r"(param_\d+|[a-z]+Var\d+)", a)
    if m:
        return m.group(1), 0
    m = re.fullmatch(r"(param_\d+|[a-z]+Var\d+) ([+-]) (0x[0-9a-fA-F]+|\d+)u?", a)
    if m:
        v = int(m.group(3), 0)
        return m.group(1), v if m.group(2) == "+" else -v
    m = re.fullmatch(r"(param_\d+|[a-z]+Var\d+) \+ \(uint32_t\)\((-?0x[0-9a-fA-F]+|-?\d+)\) \* (\d+)u", a)
    if m:
        return m.group(1), int(m.group(2), 0) * int(m.group(3))
    return None


def basebind(text):
    """Base binding (decomp_rt.h GBASE / BRD* / BWR*): accesses at constant offsets from a parameter
    the d_ function never assigns go through one pointer resolved at entry. A parameter needs two
    such accesses; offsets must keep the access aligned (the pointer requires a word-aligned base)."""
    if os.environ.get("DECOMP_NO_BASEBIND"):
        return text
    m = re.search(r"^[^\s/*#].*\bd_[0-9A-F]{8}\((.*)\)$", text, re.M)
    if not m:
        return text
    params = re.findall(r"\b(param_\d+)\b", m.group(1))
    body_end = text.find("void DECOMP_BRIDGE")
    body_end = len(text) if body_end < 0 else body_end
    body = text[m.end():body_end]
    sites = []   # (start, end, kind, name, off, args)
    i = 0
    while True:
        c = _BB_CALL.search(body, i)
        if not c:
            break
        args, end = _bb_args(body, c.end() - 1)
        i = c.end()
        if not args or len(args) != (2 if c.group(1).startswith("WR") else 1):
            continue
        r = _bb_addr(args[0])
        if not r or (r[0] not in params and not r[0].endswith(tuple("0123456789"))):
            continue
        size = _BB_SIZE[c.group(1)]
        if size > 1 and r[1] % size:
            continue
        sites.append((c.start(), end, c.group(1), r[0], r[1], args))
    use = {}
    for s in sites:
        use.setdefault(s[3], []).append(s)
    bound, after = {}, {}   # after: a local's assignment line (its GBASE follows it)
    for p, ss in use.items():
        if len(ss) < 2:
            continue
        assigns = list(re.finditer(rf"(\b{p}\s*([-+*/%&|^]|<<|>>)?=(?!=))|((\+\+|--)\s*{p}\b)|(\b{p}\s*(\+\+|--))|(&\s*{p}\b)", body))
        if p in params:
            if assigns:
                continue   # assigned (or its address taken) somewhere in the function
        else:
            # a local: one plain assignment, as a statement of the function's outermost block (the
            # indentation of the local's declaration), before every access, with no goto before it
            d = re.search(rf"^(\s+)(?:int32_t|uint32_t) {p};$", body, re.M)
            a = re.search(rf"^(\s+)\({p} = .*\);$", body, re.M)
            if (not d or not a or len(assigns) != 1 or assigns[0].start() != a.start() + len(a.group(1)) + 1
                    or a.group(1) != d.group(1) or re.search(r"\bgoto\b", body[:a.start()])
                    or min(s[0] for s in ss) < a.end()):
                continue
            after[p] = a.group(0)
        bound[p] = (min(s[4] for s in ss), max(s[4] + _BB_SIZE[s[2]] for s in ss))
    if not bound:
        return text
    for p, line in after.items():   # before the rewrite below changes the lines
        ind = re.match(r"\s+", line).group(0)
        body = body.replace(line + "\n", line + "\n" + ind + f"GBASE({p}, {bound[p][0]}, {bound[p][1]});\n", 1)
    def rw(t):   # the text with bound accesses replaced, inner ones (in arguments) first
        out, i = [], 0
        while True:
            c = _BB_CALL.search(t, i)
            if not c:
                out.append(t[i:])
                return "".join(out)
            args, end = _bb_args(t, c.end() - 1)
            if not args:
                out.append(t[i:])
                return "".join(out)
            kind = c.group(1)
            r = _bb_addr(args[0])
            out.append(t[i:c.start()])
            a2 = [rw(x) for x in args]
            if (r and r[0] in bound and len(args) == (2 if kind.startswith("WR") else 1)
                    and not (_BB_SIZE[kind] > 1 and r[1] % _BB_SIZE[kind])):
                out.append(f"B{kind}(bp_{r[0]}, {r[1]}, " + ",".join(a2) + ")")
            else:
                out.append(f"{kind}(" + ",".join(a2) + ")")
            i = end
    body = rw(body)
    decl = "".join(f"\n    GBASE({p}, {lo}, {hi});" for p, (lo, hi) in sorted(bound.items()) if p not in after)
    e = re.search(r"enum \{ DFUNC_ = [^}]*\};", body)
    if not e:
        return text
    body = body[:e.end()] + decl + body[e.end():]
    return text[:m.end()] + body + text[body_end:]


_HOT_LIST = set()
if os.path.exists(os.path.join(ROOT, "dc", "game", "hot.txt")):
    for _l in open(os.path.join(ROOT, "dc", "game", "hot.txt")):
        _l = _l.split("#")[0].strip()
        if _l:
            _HOT_LIST.add(int(_l, 16))
_PC_CALL = re.compile(r"\b(RDF32|RD32S|RD32)\(")


def cursors(text, addr):
    """Page cursors (decomp_rt.h PCUR32): 32-bit reads through a pointer variable that base binding
    left (the variable is reassigned: a loop walking a table) go through one cursor per variable, which
    keeps the host address of the last 64 KB RAM page it read from. A read in the same page is a plain
    load; otherwise (another page, ROM, MMIO, an unallocated page) the accessor as before. Not in the hot
    functions (dc/game/hot.txt), whose accessors are inline already. Off unless DECOMP_CURSORS=1: on
    stage 1 it turned 1,594 reads in 426 functions into cursor reads, cost 56 KB of code and changed
    neither the accessors' share (13.6 -> 13.5% of the game thread) nor the speed."""
    if not os.environ.get("DECOMP_CURSORS") or addr in _HOT_LIST:
        return text
    m = re.search(r"^[^\s/*#].*\bd_[0-9A-F]{8}\((.*)\)$", text, re.M)
    if not m:
        return text
    body_end = text.find("void DECOMP_BRIDGE")
    body_end = len(text) if body_end < 0 else body_end
    body = text[m.end():body_end]
    count = collections.Counter()
    i = 0
    while True:
        c = _PC_CALL.search(body, i)
        if not c:
            break
        args, end = _bb_args(body, c.end() - 1)
        i = c.end()
        if args and len(args) == 1:
            r = _bb_addr(args[0])
            if r:
                count[r[0]] += 1
    use = {v for v, n in count.items() if n >= 2}
    if not use:
        return text
    def rw(t):   # inner reads (in arguments) first
        out, i = [], 0
        while True:
            c = _PC_CALL.search(t, i)
            if not c:
                out.append(t[i:])
                return "".join(out)
            args, end = _bb_args(t, c.end() - 1)
            if not args:
                out.append(t[i:])
                return "".join(out)
            out.append(t[i:c.start()])
            a2 = [rw(x) for x in args]
            r = _bb_addr(args[0]) if len(args) == 1 else None
            if r and r[0] in use:
                fn = {"RD32": "PCUR32", "RD32S": "PCUR32S", "RDF32": "PCURF32"}[c.group(1)]
                out.append(f"{fn}(&pc_{r[0]}, (uint32_t)({a2[0]}))")
            else:
                out.append(f"{c.group(1)}(" + ",".join(a2) + ")")
            i = end
    body = rw(body)
    e = re.search(r"enum \{ DFUNC_ = [^}]*\};", body)
    if not e:
        return text
    decl = "".join(f"\n    pcur_t pc_{v} = PCUR_INIT;" for v in sorted(use))
    body = body[:e.end()] + decl + body[e.end():]
    return text[:m.end()] + body + text[body_end:]


def _fuse_overrides():
    """decomp/fuse-override.txt: ADDR CANDIDATES [REGEX]. Products whose C text matches REGEX are not
    fused (the compiler kept them apart, e.g. vector temporaries stored to the stack, which Ghidra's
    draft no longer shows); fusion applies when the remaining candidates number CANDIDATES (a site the
    compiler emits once per branch is one candidate but several fused instructions)."""
    out = {}
    path = os.path.join(ROOT, "decomp", "fuse-override.txt")
    if os.path.exists(path):
        for line in open(path):
            line = line.split("#", 1)[0].strip()
            if line:
                f = line.split(None, 2)
                out[int(f[0], 16)] = (int(f[1]), re.compile(f[2]) if len(f) > 2 else None)
    return out


FUSE_OVR = _fuse_overrides()
_GEN = c_generator.CGenerator()


FUSE_SINGLE = set()


def fused_count(addr, single=False):
    """fmadd / fmsub / fnmadd / fnmsub (single and double; single only: the fmadds class, opcode 59)
    in the function's machine code"""
    ops = (59,) if single else (59, 63)
    return sum(1 for _, w in with_tail_calls(addr) if w >> 26 in ops and ((w >> 1) & 0x1F) in (28, 29, 30, 31))


DCALL_LEAF = set()   # direct-call targets that call nothing (main(): after the first round)


def _strip_rcalls(t):
    """the text with each RCALL(...) replaced by a marker (its argument setup writes registers and
    its result part reads the callee's r3 / f1: neither is a stray register read)"""
    out, i = [], 0
    while True:
        j = t.find("RCALL(", i)
        if j < 0:
            out.append(t[i:])
            return "".join(out)
        out.append(t[i:j])
        d, k = 0, j + 5
        while True:
            c = t[k]
            if c == "(":
                d += 1
            elif c == ")":
                d -= 1
                if d == 0:
                    break
            k += 1
        out.append(" @CALL@ ")
        i = k + 1


def reg_reads(texts):
    """(functions reading a volatile register or LR before any call, functions reading one after a
    call): r0, r3-r12, f0-f13, LR. r1 / r2 / r13 / r15 and f20-f31 (the matrix) are global state."""
    entry, after = set(), set()
    pat = re.compile(r"@CALL@|DCALL\(|call_indirect\(|g_cpu->(r|f)\[(\d+)\](\s*=(?!=))?|g_cpu->lr\b(\s*=(?!=))?")
    for a, text in texts.items():
        t = _strip_rcalls(text.split("void DECOMP_BRIDGE")[0])
        seen = False
        for m in pat.finditer(t):
            g = m.group(0)
            if g in ("@CALL@", "DCALL(", "call_indirect("):
                seen = True
                continue
            if g.startswith("g_cpu->lr"):
                if not m.group(4):
                    entry.add(a)
                continue
            if m.group(3):
                continue
            k, n = m.group(1), int(m.group(2))
            if (k == "r" and n in (1, 2, 13, 15)) or (k == "f" and n >= 20):
                continue
            (after if seen else entry).add(a)
    return entry, after


def translate(addr, sigs, converted):
    """Ghidra prints fmadds a, b, c as a*b + c (fmsubs: a*b - c). When the draft's float a*b +- c
    expressions are exactly as many as the fused instructions, they are those instructions: emit them
    with one rounding (0xDAFC4, 0x2D318: last-bit differences; 0xB2B18: cross products whose sign
    flipped at the boundary). Otherwise (plain fmuls + fadds also print as a*b + c) leave them."""
    text, F = _translate(addr, sigs, converted, None, False)
    want = FUSE_OVR[addr][0] if addr in FUSE_OVR else fused_count(addr)
    fuse = bool(F.fuse_cands) and F.fuse_cands == want
    if fused_count(addr, single=True) == fused_count(addr):
        FUSE_SINGLE.add(addr)   # every fused instruction is fmadds-class: round each site to single
    # (int) casts of float values the draft computes account for every fctiw: casts of float slots read
    # straight from memory are then integer loads (0x6F778's grid sizes; 0xA3C78's one fctiw is its
    # one computed conversion of a float read, so it is not)
    direct_int = bool(F.conv_direct) and F.fctiw_count <= F.conv_computed
    if fuse or direct_int:
        text, F = _translate(addr, sigs, converted, True if fuse else False, direct_int)
    return text


def _translate(addr, sigs, converted, fuse, direct_int):
    raw = open(draft_path(addr)).read()
    raw = re.sub(r"\b(s_\w*)<[^<>\s]*>(\w*)", r"\1\2", raw)   # string labels with <...> in the name
    meta = load_meta(addr)
    if meta is None or "decompile failed" in raw:
        raise Fail("no draft")
    if re.search(r"\bin_MSR\b", raw):
        # mfmsr: Ghidra declares in_MSR and prints no mtmsr, so the C would read an uninitialised
        # local and never change the MSR (0xCD708 irq_off left interrupts on around the EEPROM
        # writes); such a function stays recompiled from its machine code, or gets a hand file
        raise Fail("reads the MSR (the draft drops mtmsr)")
    known = {l.split()[1] for l in meta if l.startswith("GLOBAL")}
    # s_..._XXXXXXXX: Ghidra's labels for strings (error messages): their address, as a char array
    strs = sorted(set(re.findall(r"\b(s_\w*_([0-9a-f]{8}))\b", raw)) - {(n, n[-8:]) for n in known})
    if strs:
        meta = list(meta)
        for name, h in strs:
            meta.append(f"GLOBAL {name} {h.upper()} 1 char[1]")
        known |= {n for n, _ in strs}
    # _f_XXXXXXXX: data at an address that is (mis)listed as a function entry, read as a value
    # (0x19D7C: (double)_f_000F38F4, a float constant); a float when the draft casts it as one
    fdata = sorted(set(re.findall(r"\b_f_([0-9A-F]{8})\b", raw)) - {n[3:] for n in known if n.startswith("_f_")})
    if fdata:
        meta = list(meta)
        fw = const_access_widths(addr, kinds=True)
        for h in fdata:
            k = fw.get(int(h, 16), set())
            if k == {(8, True)}:   # lfd: a double (0x29E5C: the int-to-double magic 0x4330000080000000)
                meta.append(f"GLOBAL _f_{h} {h} 8 double")
                continue
            # lfs (0x29E5C's divisor _f_000F6FF4, used without a cast), or cast as a float
            isf = k == {(4, True)} or re.search(rf"\((?:double|float)\)\s*_f_{h}\b", raw) is not None
            meta.append(f"GLOBAL _f_{h} {h} 4 {'float' if isf else 'undefined4'}")
        known |= {f"_f_{h}" for h in fdata}
    # f_XXXXXXXX used as a value (not called) where this function loads floats: a constant inside a
    # bogus "function" (an entry in read-only data). Ghidra names the load by the containing entry,
    # not by its address (0x29E5C: f_000F6FF4 stands for the 0.9 at 0xF6FF8; 0xF6FF4 holds 10.0)
    fvals = sorted(set(re.findall(r"\bf_([0-9A-F]{8})\b(?!\s*\()", raw)) - set(re.findall(r"\bf_([0-9A-F]{8})\s*\(", raw)))
    fdata_f = {}
    if fvals:
        fw = const_access_widths(addr, kinds=True)
        for h in fvals:
            if any(isfl for _, isfl in fw.get(int(h, 16), set())):
                # a bare f_X used as a value is the word after X, which the function loads as a
                # float (traced through the machine code: 0x72CD4 / 0x72E34 / 0x2AF90 / 0x731C4).
                # Not when it lands in a pointer variable: 0x1ABE8's is a register still holding
                # the address X, passed on to a call (hand-edited)
                x4 = int(h, 16) + 4
                dests = re.findall(rf"(\w+|\)) = f_{h}\b(?!\s*\()", raw)   # ")": a store (0x731C4)
                uses = len(re.findall(rf"(?<![\w])f_{h}\b(?!\s*\()", raw))
                if ((4, True) not in fw.get(x4, set()) or len(dests) != uses
                        or any(v.startswith("p") for v in dests)):   # only plain assignments (0x29E5C's
                    # uses inside arithmetic broke its frames: hand-edit it)
                    raise Fail(f"constant data inside a bogus function entry (f_{h})")
                isf = all(v.startswith("f") for v in dests) and dests or not dests
                meta = list(meta) + [f"GLOBAL f_{h} {x4:08X} 4 {'float' if isf else 'undefined4'}"]
                fdata_f[f"f_{h}"] = x4
    # an 8-byte global this function loads with lfd is a double here, whatever Ghidra typed it
    # (0x5370C: DAT_001175d0, the int-to-double magic, typed undefined8 because it is also read as ints)
    lfd = None
    for i, l in enumerate(meta):
        q = l.split()
        if q[0] == "GLOBAL" and len(q) >= 5 and q[3] == "8" and q[4] in ("undefined8", "longlong", "ulonglong"):
            if lfd is None:
                lfd = const_access_widths(addr, kinds=True)
            if (8, True) in lfd.get(int(q[2], 16), set()):
                meta = list(meta)
                meta[i] = f"GLOBAL {q[1]} {q[2]} 8 double"
    rams = sorted(set(re.findall(r"\b([a-z]{0,2}Ram)([0-9a-f]{8})\b", raw)) - {(n[:-8], n[-8:]) for n in known})
    if rams:
        widths = const_access_widths(addr)
        meta = list(meta)
        taken = {}   # widths Ghidra's own symbols at the same address already stand for
        for l in meta:
            q = l.split()
            if q[0] == "GLOBAL":
                taken.setdefault(int(q[2], 16), set()).add(int(q[3]))
        for pre, h in rams:
            ws = widths.get(int(h, 16), set())
            ws = (ws - taken.get(int(h, 16), set())) or ws
            if not ws and pre in ("dRam", "fRam"):   # no constant-address access found (the base set in
                ws = {8 if pre == "dRam" else 4}      # another block): Ghidra's prefix says the type
            if len(ws) != 1:
                raise Fail(f"no single access width for {pre}{h}")
            w = next(iter(ws))
            t = "float" if pre.startswith("f") and w == 4 else "double" if pre == "dRam" and w == 8 else f"undefined{w}"
            meta.append(f"GLOBAL {pre}{h} {h.upper()} {w} {t}")
    if "UNRECOVERED_JUMPTABLE" in raw or "halt_baddata" in raw or "software_" in raw:
        raise Fail("unrecovered control flow")
    if "Removing unreachable block" in raw:
        raise Fail("Ghidra removed code (a wait on memory changed by interrupts)")
    if "Do nothing block with infinite loop" in raw:
        # fine when they are error halts (b . : a branch to itself, after printing a fatal error):
        # the draft keeps them as empty infinite loops, which is what they are; a spin on a flag an
        # interrupt changes is not (Ghidra dropped its load)
        halts = sum(1 for _, w in func_words(addr) if w >> 26 == 18 and not w & 3 and (w & 0x03FFFFFC) == 0)
        if raw.count("Do nothing block with infinite loop") > halts:
            raise Fail("Ghidra removed code (a wait on memory changed by interrupts)")
    if addr in (0xB5508, 0xB5538, 0x9A948):
        raise Fail("frame sync (pacing watches its loop address)")
    ast = c_parser.CParser().parse(PRELUDE + preprocess(raw), filename=f"{addr:08X}.c")
    fdef = [e for e in ast.ext if isinstance(e, c_ast.FuncDef)][0]
    F = Func(addr, meta, sigs, converted)
    F.fdata = fdata_f
    temps = []

    class _Temps(c_ast.NodeVisitor):   # local = (double)(longlong)(int)E: Ghidra's view of an fctiw
        def visit_Assignment(self, a):
            r = a.rvalue
            ok = True
            if isinstance(r, c_ast.Cast) and _GEN.visit(r.to_type).strip() == "double":
                r = r.expr   # (double) is optional: 0xA4DAC's local_d8 = (longlong)(int)x
            for want in ("longlong", "int"):
                if not (isinstance(r, c_ast.Cast) and _GEN.visit(r.to_type).strip() == want):
                    ok = False
                    break
                r = r.expr
            if ok:
                temps.append(_GEN.visit(r))
            self.generic_visit(a)
    _Temps().visit(fdef)
    if temps and len(temps) == F.fctiw_count:
        F.conv_exprs = set(temps)
        # a temporary of a variable (local_d8 = (longlong)(int)uVar20): the conversion is the cast
        # assigned to that variable (0xA4DAC: uVar20 = (uint)((double)(float)x * k))
        names = {t for t in temps if re.match(r"^\w+$", t)}

        class _Conv(c_ast.NodeVisitor):
            def visit_Assignment(self, a):
                if isinstance(a.lvalue, c_ast.ID) and a.lvalue.name in names and isinstance(a.rvalue, c_ast.Cast):
                    F.conv_exprs.add(_GEN.visit(a.rvalue.expr))
                self.generic_visit(a)
        _Conv().visit(fdef)
    F.fuse = fuse
    # casts of computed values ((int)(...)) versus the function's fctiw count: if they account for all
    # of them, casts of plain float-slot reads are integer loads
    F.direct_int_reads = direct_int
    # undefined8 locals that receive a call's float result (f1): Ghidra's type for them is 64-bit
    # integer, so uses converted the value numerically (0xBE428: uVar5 = sin(a); passed on, -0.707 -> 0)
    for m in re.finditer(r"\b(\w+) = f_([0-9A-F]{8})\(", raw):
        callee = int(m.group(2), 16)
        if callee in sigs and sigs[callee][2].startswith("f"):
            F.float8.add(m.group(1))
    # ... and those assigned a (double) value: the int-to-float trick keeps its result in one
    # (0x2A88C: local_8 = (double)CONCAT44(0x43300000, x ^ 0x80000000); local_8 = local_8 - k: a
    # negative double converted to a 64-bit unsigned integer gave 0)
    for m in re.finditer(r"\b(\w+) = \(double\)", raw):
        F.float8.add(m.group(1))
    for m in re.finditer(r"\b(\w+) [!=]= (-?\d+\.\d+e-(?:3[89]|4\d))\b", raw):
        if abs(float(m.group(2))) < 1.17549435e-38:
            F.int_floats.add(m.group(1))
    F.mem_locals = find_mem_locals(fdef, F.local_meta)
    ret, params, rstor = sigs[addr]
    pdecls = fdef.decl.type.args.params if fdef.decl.type.args else []
    plist = []
    for k, pd in enumerate(pdecls):
        if isinstance(pd, c_ast.Typename):
            continue   # (void)
        t = type_from_decl(pd.type)
        if k < len(params) and params[k][0][0] == "f" and t[0] != "f":
            t = params[k][0]   # float-register parameter Ghidra left untyped (undefined8)
        F.vars[pd.name] = t
        plist.append(f"{ctype(t)} {pd.name}")
    body = F.stmt(fdef.body, 1)
    frame = need = 0
    for nm in F.mem_locals:
        off, sz, _ = F.local_meta[nm]
        frame = max(frame, -off + 16)
        need = max(need, -off)
    hdr = []
    psize, pstores = prologue(addr)
    # the original frame whenever it holds the locals: a bigger one moves every callee's frame
    # (0x134974: 64 for 48, and 0x77204 records an address in its frame in an object)
    if psize >= need and psize > 0:
        # the original frame, laid out as the original prologue leaves it
        hdr.append(f"    GFRAME({psize});   /* the original stack frame (prologue: back chain, saved registers) */")
        fast = gsave_desc(psize, pstores)
        if fast:   # one call for all the saves (rt.c gsave_frame)
            hdr.append(f"    GSAVE_FRAME({psize}u, {fast[0]}, 0x{fast[1]:08X}u, 0x{fast[2]:08X}u);")
        else:
            hdr.append(f"    WR32(sp0_ - {psize}u, sp0_);")
        for off, kind, r in ([] if fast else pstores):
            a = f"sp0_ - {psize}u + {off}u" if off >= 0 else f"sp0_ - {psize}u - {-off}u"
            if kind in ("arg", "farg"):   # an argument spill: the parameter it holds, if there is one
                pn = [pd.name for k, pd in enumerate(pdecls) if not isinstance(pd, c_ast.Typename)
                      and k < len(params) and params[k][1].split(":")[0] == ("r" if kind == "arg" else "f") + str(r)]
                if pn and kind == "arg" and F.vars.get(pn[0], ("i",))[0] != "f":
                    hdr.append(f"    WR32({a}, (uint32_t)({pn[0]}));")
                elif pn and kind == "farg":
                    hdr.append(f"    WRF64({a}, {pn[0]});")
                continue
            if kind == "lr":
                hdr.append(f"    WR32({a}, g_cpu->lr);")
            elif kind == "r":
                hdr.append(f"    WR32({a}, g_cpu->r[{r}]);")
            else:
                hdr.append(f"    WRF64({a}, g_cpu->f[{r}]);")
    elif F.mem_locals:
        hdr.append(f"    GFRAME({(frame + 15) & ~15});   /* locals in guest memory below the entry stack pointer */")
    for r in sorted(F.uses_unaff):
        hdr.append(f"    const uint32_t in_r{r}_ = g_cpu->r[{r}];")
    if not F.mem_locals:
        hdr.append("    (void)0;")
    # DRET_: the return address callees see. Misaligned, so never a function entry or a return point
    # of recompiled code: a callee that returns through lr_jump (a shared epilogue, a landing) unwinds
    # back to this frame, where RCALL takes it as a normal return (an entry address would be called)
    hdr.insert(0, f"    enum {{ DFUNC_ = 0x{addr:X}, DRET_ = 0x{addr | 2:X} }};")
    # a non-local return (lr_jump: g_unwind) passing through: return at once, the recompiled caller unwinds on
    hdr.insert(0, "#undef DUNW_RET\n#define DUNW_RET return" + ("" if ret[0] == "v" else " 0"))
    # DECOMP_NOFRAME=1 (experiment, off): a function that keeps nothing in guest memory (no locals
    # there, no address of its frame taken) leaves r1 alone; its frame is made only with -DECA_GSAVE.
    # Frame tests pass (2,577 functions), course 0 ~2% faster, but a stage 1 drive crashed at Real3D
    # 36,198 with r1 = 0x3F800000: GFRAME's cleanup (r1 back to its entry value on every return) hides
    # a stack pointer that something leaves wrong
    if os.environ.get("DECOMP_NOFRAME") and not F.mem_locals and not any(
            t in "\n".join(body) for t in ("sp0_", "gfp_", "gfsz_", "r[1]", "register0x00000004")):
        fl = [h for h in hdr if h.lstrip().startswith(("GFRAME(", "GSAVE_FRAME(", "WR32(sp0_"))]
        if fl and all(h.lstrip().startswith(("GFRAME(", "GSAVE_FRAME(")) for h in fl):
            hdr = [h for h in hdr if h not in fl]
            hdr.append("#ifdef ECA_GSAVE\n" + "\n".join(fl) + "\n#endif")
    body = [body[0]] + hdr + body[1:]
    rtype = ctype(ret) if ret[0] != "v" else "void"
    text = [f"{rtype} d_{addr:08X}({', '.join(plist) or 'void'})"] + body
    # bridge for the recompiled code
    args = []
    for (pt, stor), pd in zip(params, [p for p in pdecls if not isinstance(p, c_ast.Typename)]):
        m = re.match(r"([rf])(\d+)", stor)
        st = re.match(r"Stack\[0x([0-9a-fA-F]+)\]", stor)
        if st and F.vars[pd.name][0] != "f":   # a ninth+ integer parameter: at the entry r1 + offset
            args.append(f"({ctype(F.vars[pd.name])})mem_r32(c->r[1] + 0x{st.group(1)}u)")
            continue
        if not m:
            raise Fail(f"parameter storage {stor}")
        vt = F.vars[pd.name]
        if m.group(1) == "r" and vt[0] == "f" and vt[1] == 4:   # a float passed in an integer register:
            args.append(f"BITS2F(c->r[{m.group(2)}])")           # its bits (0xB6320 stores r4-r6 raw)
        else:
            args.append(f"({ctype(vt)})c->{m.group(1)}[{m.group(2)}]")
    call = f"d_{addr:08X}({', '.join(args)})"
    if ret[0] == "v":
        store = f"{call};"
    elif rstor.startswith("f"):
        store = f"c->f[1] = (fpr_t){call};"
    elif ret[0] == "i" and ret[1] == 8:
        hi, lo = (4, 3) if rstor == "r4r3" else (3, 4)
        store = f"{{ uint64_t v_ = (uint64_t){call}; c->r[{hi}] = (uint32_t)(v_ >> 32); c->r[{lo}] = (uint32_t)v_; }}"
    else:
        store = f"c->r[3] = (uint32_t){call};"
    bridge = [f"void DECOMP_BRIDGE(f_{addr:08X})(cpu_t *c)", "{", f"    TRACE_ENTER(c, 0x{addr:X}u);", f"    {store}", "}"]
    return "\n".join(text) + "\n\n" + "\n".join(bridge) + "\n", F


def main():
    funcs = [int(x, 16) for x in open(os.path.join(ROOT, "build", "funcs.txt")).read().split()]
    only = [int(a, 16) for a in sys.argv[1:]]
    nm = namemap.NameMap()   # readable names: the C is kept by address here and named as it is written
    if nm.errors:
        sys.exit("\n".join(nm.errors))

    def named(text, a):
        text = nm.to_names(text, a)
        if a in nm.by_addr and nm.by_addr[a][2]:
            text = text.replace('#include "decomp_rt.h"\n', f'#include "decomp_rt.h"\n/* 0x{a:X} {nm.by_addr[a][0]}: {nm.by_addr[a][2]} */\n', 1)
        return text
    sigs = {}
    for a in funcs:
        m = load_meta(a)
        if m is not None:
            sigs[a] = signature(m)
    targets = only or funcs
    # callees whose result some caller uses although their own draft returns nothing: Ghidra missed
    # a return value, so they stay recompiled (their real r3 reaches callers through the bridge)
    value_used = set()
    for a in funcs:
        path = draft_path(a)
        if not os.path.exists(path):
            continue
        for line in open(path):
            for m in re.finditer(r"f_([0-9A-F]{8})\(", line):
                if int(m.group(1), 16) == a:
                    continue   # the definition
                if line[:m.start()].strip():   # not at the start of a statement
                    value_used.add(int(m.group(1), 16))
    void_used = {a for a in value_used if a in sigs and sigs[a][0][0] == "v"}
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        os.remove(os.path.join(OUT, f))
    # two rounds: first find what converts, then emit with direct calls between converted functions
    converted, report, dcall = set(), {}, set()
    texts0 = {}       # round 0's C (direct-call safety, below)
    bridge_callers = set()
    for rnd in range(2):
        ok = set()
        for a in targets:
            if a not in sigs:
                report[a] = "no draft"
                continue
            if a in (0xCB494, 0xCC3EC):   # native replacements in tools/ppc2c.py (HLE, HLE_PRE)
                report[a] = "native replacement"
                continue
            if a in void_used:
                report[a] = "returns void but callers use r3"
                continue
            final = os.path.join(HAND, f"{a:08X}.final.c")
            if a not in NO_FINAL and os.path.exists(final):   # hand-written C (d_ function + bridge), used as is
                ok.add(a)
                if rnd == 0:
                    texts0[a] = open(final).read()
                if rnd == 1:   # (named in its source; to addresses and back: names added since apply)
                    open(os.path.join(OUT, f"{a:08X}.c"), "w").write(nm.to_names(nm.to_addrs(open(final).read()), a))
                continue
            try:
                text = cursors(basebind(translate(a, sigs, set() if a in bridge_callers else dcall)), a)
                ok.add(a)
                if rnd == 0:
                    texts0[a] = text
                if rnd == 1:
                    open(os.path.join(OUT, f"{a:08X}.c"), "w").write(named('#include "decomp_rt.h"\n\n' + text, a))
            except Fail as e:
                report[a] = str(e)
            except Exception as e:   # parser errors
                report[a] = f"parse: {str(e)[:80]}"
        converted = ok
        dcall = ok if not os.environ.get("DECOMP_BRIDGE_ONLY") else set()
        if os.environ.get("DECOMP_DCALL"):   # direct calls only into this set (the functions in use)
            dcall = dcall & {int(x, 16) for x in open(os.environ["DECOMP_DCALL"]).read().split()}
        if rnd == 0 and dcall:
            # a direct call passes only the C arguments and returns only the C result; the guest
            # registers stay as they were. So no direct call into a function that reads registers
            # at entry beyond its parameters (hidden inputs) or reads LR, and no direct calls at all
            # from a function that reads registers a callee left behind (in_rN after a call)
            entry_rd, after_rd = reg_reads(texts0)
            # nor into hand-written functions (decomp/hand/*.final.c): many keep register conventions
            # of their own (interrupt vectors, results in several registers)
            hand = {int(f[:8], 16) for f in os.listdir(HAND) if f.endswith(".final.c")} - NO_FINAL
            dcall = dcall - entry_rd - hand
            # callees that make no call at all need no arguments in registers
            DCALL_LEAF.update(a for a, t in texts0.items() if "RCALL(" not in t and "call_indirect(" not in t)
            bridge_callers = after_rd
            print(f"direct calls: {len(dcall)} targets ({len(entry_rd)} excluded: hidden inputs or LR), "
                  f"{len(after_rd)} functions keep the bridge for all their calls")
    with open(LISTS + "converted.txt", "w") as f:
        f.write("".join(f"{a:08X}\n" for a in sorted(converted)))
    with open(LISTS + "report.txt", "w") as f:
        for a, why in sorted(report.items()):
            if a not in converted:
                f.write(f"{a:08X} {why}\n")
    with open(LISTS + "protos.h", "w") as f:
        f.write('#pragma once\n#include "decomp_rt.h"\n')
        for a in sorted(converted):
            text = nm.to_addrs(open(os.path.join(OUT, f"{a:08X}.c")).read())
            m = re.search(rf"^[^\s/*#].*\bd_{a:08X}\(.*\)$", text, re.M)   # the definition line
            f.write(nm.to_names(m.group(0), a) + ";\n")
    gen = os.path.join(ROOT, "build", "gen")
    os.makedirs(gen, exist_ok=True)
    with open(os.path.join(gen, "names.h"), "w") as f:   # included by decomp_rt.h
        f.write(nm.header())
    print(f"{len(converted)} of {len(targets)} functions converted")
    reasons = {}
    for a, why in report.items():
        if a in converted:
            continue
        k = re.sub(r"\b(f_)?[0-9A-F]{8}\b|\d+", "#", why)[:60]
        reasons[k] = reasons.get(k, 0) + 1
    for k, v in sorted(reasons.items(), key=lambda x: -x[1])[:25]:
        print(f"  {v:5d} {k}")


if __name__ == "__main__":
    main()
