#!/usr/bin/env python3
"""The name map, decomp/names.txt: readable names for the game's functions, keyed by address.

One function a line:

    ADDR NAME[(PARAM, PARAM, ...)]   # what it does

- NAME is the decompiled function and NAME_ppc its PowerPC-convention entry (the recompiled code,
  or the bridge into the decompiled one, called with the registers in g_cpu). The symbols stay
  keyed by address, d_XXXXXXXX and f_XXXXXXXX: the recompiler's tables, recompiled code, switch
  builds, profiles and lists all name functions that way. build/gen/names.h maps the names onto
  them (#define), so the C reads with names and compiles to exactly what it did before.
- PARAMs name the function's parameters in order (param_1, param_2, ... in Ghidra's drafts).
- The bridge definition keeps its address: DECOMP_BRIDGE(f_XXXXXXXX).

Global data at fixed addresses:

    DATA ADDR NAME   # what it holds

- NAME (capitals) replaces the address where it is a memory accessor's address argument
  (RD32(0x1F036Cu) -> RD32(GAME_MODE)); names.h defines it as that address.

tools/decomp2c.py applies the map to everything it writes (build/decomp/c, protos.h) and writes
names.h. Hand-written functions (decomp/hand/*.final.c) carry the names in their source (apply).

    python3 tools/names.py check                  the map is well formed, and no name clashes
    python3 tools/names.py header [FILE]          names.h (default build/gen/names.h)
    python3 tools/names.py apply FILE...          rewrite C files with the names (in place)
    python3 tools/names.py unapply FILE...        back to addresses (in place)
    python3 tools/names.py show ADDR|NAME         a line of the map
"""
import glob
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
MAP = os.path.join(ROOT, "decomp", "names.txt")
IDENT = re.compile(r"^[a-z][a-z0-9_]*$")
DATA_IDENT = re.compile(r"^[A-Z][A-Z0-9_]*$")
ACCESS = re.compile(r"\b((?:RD|WR)[A-Z0-9]*\()0[xX]([0-9A-Fa-f]+)u\b")   # a memory accessor's address argument
# C keywords, the runtime's own vocabulary and common library names: never a function's name
RESERVED = set("""auto break case char const continue default do double else enum extern float for goto
if inline int long register restrict return short signed sizeof static struct switch typedef union
unsigned void volatile while bool true false main memcpy memset memmove memcmp strlen strcmp printf
sqrt sqrtf sin cos atan2 abs fabs floor ceil exit malloc free setjmp longjmp""".split())


class NameMap:
    def __init__(self, path=MAP):
        self.by_addr = {}    # addr -> (name, [params], comment)
        self.by_name = {}
        self.data = {}       # addr -> (NAME, comment)
        self.data_by_name = {}
        self.errors = []
        if not os.path.exists(path):
            return
        for n, line in enumerate(open(path), 1):
            text, _, comment = line.partition("#")
            text = text.strip()
            if not text:
                continue
            m = re.match(r"^DATA\s+([0-9A-Fa-f]{1,8})\s+(\w+)$", text)
            if m:
                addr, name = int(m.group(1), 16), m.group(2)
                if not DATA_IDENT.match(name) or name in self.data_by_name or addr in self.data:
                    self.errors.append(f"{path}:{n}: not a usable data name (or a repeat): {line.rstrip()}")
                self.data[addr] = (name, comment.strip())
                self.data_by_name[name] = addr
                continue
            m = re.match(r"^([0-9A-Fa-f]{1,8})\s+([A-Za-z_]\w*)\s*(?:\(([^)]*)\))?\s*$", text)
            if not m:
                self.errors.append(f"{path}:{n}: cannot read: {line.rstrip()}")
                continue
            addr, name = int(m.group(1), 16), m.group(2)
            params = [p.strip() for p in m.group(3).split(",")] if m.group(3) else []
            for ident in [name] + params:
                if not IDENT.match(ident) or ident in RESERVED or ident.endswith("_ppc") \
                        or re.match(r"^(param|[iufdbcps]var|local|in|unaff|extraout)_?\d", ident) \
                        or re.match(r"^[a-z]_[0-9a-f]{8}$", ident):
                    self.errors.append(f"{path}:{n}: not a usable name: {ident}")
            if addr in self.by_addr:
                self.errors.append(f"{path}:{n}: {addr:08X} named twice")
            if name in self.by_name:
                self.errors.append(f"{path}:{n}: {name} used twice")
            if len(set(params)) != len(params):
                self.errors.append(f"{path}:{n}: a parameter name repeats")
            self.by_addr[addr] = (name, params, comment.strip())
            self.by_name[name] = addr

    # ---- text rewriting
    def to_names(self, text, addr=None):
        """Address-keyed C -> named C. addr: the function this text defines (its parameters)."""
        def d(m):
            a = int(m.group(1), 16)
            return self.by_addr[a][0] if a in self.by_addr else m.group(0)

        def f(m):
            a = int(m.group(1), 16)
            return self.by_addr[a][0] + "_ppc" if a in self.by_addr else m.group(0)
        text = re.sub(r"\bd_([0-9A-F]{8})\b", d, text)
        text = re.sub(r"(?<!DECOMP_BRIDGE\()\bf_([0-9A-F]{8})\b", f, text)
        if self.data:
            def g(m):
                a = int(m.group(2), 16)
                return m.group(1) + self.data[a][0] if a in self.data else m.group(0)
            text = ACCESS.sub(g, text)
        if addr is not None and addr in self.by_addr:
            for k, p in enumerate(self.by_addr[addr][1], 1):
                # also the identifiers the converter derives from it (bp_param_1: its base pointer)
                text = re.sub(rf"(?<![A-Za-z0-9])param_{k}\b", p, text)
        return text

    def to_addrs(self, text):
        """Named C -> address-keyed C (function and data names; parameter names stay)."""
        if self.data_by_name:
            dalt = "|".join(sorted(map(re.escape, self.data_by_name), key=len, reverse=True))
            text = re.sub(rf"\b((?:RD|WR)[A-Z0-9]*\()({dalt})\b", lambda m: f"{m.group(1)}0x{self.data_by_name[m.group(2)]:X}u", text)
        if not self.by_name:
            return text
        alt = "|".join(sorted(map(re.escape, self.by_name), key=len, reverse=True))

        def back(m):
            a = self.by_name[m.group(1)]
            return f"f_{a:08X}" if m.group(2) else f"d_{a:08X}"
        return re.sub(rf"\b({alt})(_ppc)?\b", back, text)

    def header(self):
        out = ["/* build/gen/names.h, from decomp/names.txt (tools/names.py): the decompiled C's names",
               "   for functions whose symbols stay keyed by address (d_: decompiled, f_: PowerPC-convention",
               "   entry). Included by decomp_rt.h. */", "#pragma once"]
        for a in sorted(self.by_addr):
            name, _, comment = self.by_addr[a]
            c = f"   /* {comment} */" if comment else ""
            out.append(f"#define {name} d_{a:08X}{c}")
            out.append(f"#define {name}_ppc f_{a:08X}")
        for a in sorted(self.data):
            name, comment = self.data[a]
            c = f"   /* {comment} */" if comment else ""
            out.append(f"#define {name} 0x{a:X}u{c}")
        return "\n".join(out) + "\n"

    def clashes(self):
        """names (and NAME_ppc, parameters) that already mean something in the runtime, the hand-written
        functions or the generated C (a #define would change them)"""
        files = (glob.glob(os.path.join(ROOT, "runtime", "*.[ch]")) + glob.glob(os.path.join(ROOT, "host", "*.c"))
                 + glob.glob(os.path.join(ROOT, "decomp", "hand", "*.c"))
                 + glob.glob(os.path.join(ROOT, "build", "decomp", "c", "*.c")))
        words = {}
        for path in files:
            text = open(path, errors="replace").read()
            text = self.to_addrs(text) if "/decomp/" in path else text
            for w in set(re.findall(r"\b[A-Za-z_][A-Za-z0-9_]*\b", text)):
                words.setdefault(w, path)
        out = []
        for a, (name, _) in sorted(self.data.items()):
            if name in words:
                out.append(f"DATA {a:08X} {name}: already an identifier in {os.path.relpath(words[name], ROOT)}")
        for a, (name, params, _) in sorted(self.by_addr.items()):
            for w in (name, name + "_ppc"):
                if w in words:
                    out.append(f"{a:08X} {w}: already an identifier in {os.path.relpath(words[w], ROOT)}")
            for p in params:   # a parameter name may not shadow a function name
                if p in self.by_name:
                    out.append(f"{a:08X} parameter {p} is also a function name")
        return out


def main():
    args = sys.argv[1:]
    nm = NameMap()
    if not args:
        sys.exit(__doc__)
    cmd = args[0]
    if cmd == "check":
        problems = nm.errors + nm.clashes()
        fpath = os.path.join(ROOT, "build", "funcs.txt")
        if os.path.exists(fpath):   # every named address is a function the recompiler knows
            funcs = {int(x, 16) for x in open(fpath).read().split()}
            problems += [f"{a:08X} {nm.by_addr[a][0]}: not a function in build/funcs.txt" for a in sorted(nm.by_addr) if a not in funcs]
        print("\n".join(problems) if problems else f"names.txt: {len(nm.by_addr)} functions named, no problems")
        sys.exit(1 if problems else 0)
    if nm.errors:
        sys.exit("\n".join(nm.errors))
    if cmd == "header":
        path = args[1] if len(args) > 1 else os.path.join(ROOT, "build", "gen", "names.h")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").write(nm.header())
    elif cmd in ("apply", "unapply"):
        for path in args[1:]:
            text = open(path).read()
            m = re.search(r"([0-9A-F]{8})\.(?:final\.)?c$", path)
            addr = int(m.group(1), 16) if m else None
            new = nm.to_names(nm.to_addrs(text), addr) if cmd == "apply" else nm.to_addrs(text)
            if new != text:
                open(path, "w").write(new)
                print(path)
    elif cmd == "show":
        for a, (name, params, comment) in sorted(nm.by_addr.items()):
            if args[1] in (name, f"{a:X}", f"{a:08X}", f"0x{a:X}"):
                print(f"{a:08X} {name}({', '.join(params)})  # {comment}")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
