#!/usr/bin/env python3
"""Corrected signatures for Ghidra (docs/DECOMP.md): build/decomp/sigfix.txt, read by
tools/ghidra/EcaSigs.java. Two fixes the drafts show:
  - inputs Ghidra left as in_rN / in_fN (hand-written assembly passes values in r6-r12, f4-f13):
    they become parameters, so callers' drafts pass them
  - functions whose draft returns nothing while callers use r3: they return int in r3
Register-save helpers (in_r11 as a frame pointer storing unaff_ registers) are left alone.
Line format: ADDR RET PARAM... with RET 'r3', 'f1' or '-', and PARAM a register name.
decomp/sig-override.txt (same format, hand-checked against the machine code) replaces any of these.
--all: every function's signature as Ghidra inferred it when decompiling that function (Ghidra does
not store those, so callers' drafts guessed arguments and sometimes dropped them, e.g. free()
called with no pointer in 19 functions); printf-style float-only guesses are skipped."""
import os, re, sys
ALL = "--all" in sys.argv   # commit every function's inferred signature (callers then pass all arguments)
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
D = os.path.join(ROOT, "build", "decomp")
def opt(name, default):   # --meta DIR / --raw DIR / --out FILE (dry runs against other exports)
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
META = opt("--meta", os.path.join(D, "meta"))
RAW = opt("--raw", os.path.join(D, "raw"))
OUT = opt("--out", os.path.join(D, "sigfix.txt"))
HID = re.compile(r"\bin_(r(?:[3-9]|1[0-2])|f(?:[1-9]|1[0-3]))\b")
funcs = [int(x, 16) for x in open(os.path.join(ROOT, "build", "funcs.txt")).read().split()]
meta = {}
for a in funcs:
    p = os.path.join(META, f"{a:08X}.txt")
    if os.path.exists(p):
        meta[a] = open(p).read().split("\n")
# value-used void callees (as tools/decomp2c.py finds them)
used = set()
RAWDIR = sys.argv[sys.argv.index("--callsites") + 1] if "--callsites" in sys.argv else os.path.join(D, "raw")
for a in funcs:
    p = os.path.join(RAWDIR, f"{a:08X}.c")   # call sites from --callsites drafts (before any commits)
    if not os.path.exists(p):
        continue
    for line in open(p):
        for m in re.finditer(r"f_([0-9A-F]{8})\(", line):
            t = int(m.group(1), 16)
            if t != a and line[:m.start()].strip():
                used.add(t)
# most arguments any call site passes to each function (in --callsites drafts): a signature with
# fewer parameters is not committed (a function that only forwards r3.. has no inferred parameters,
# and committing that made its callers drop the arguments)
maxargs = {}
if "--callsites" in sys.argv:
    cdir = sys.argv[sys.argv.index("--callsites") + 1]
    for f in os.listdir(cdir):
        src = open(os.path.join(cdir, f)).read()
        for m in re.finditer(r"\bf_([0-9A-F]{8})\(([^()]*(?:\([^()]*\)[^()]*)*)\)", src):
            n = 0 if not m.group(2).strip() else m.group(2).count(",") + 1
            t = int(m.group(1), 16)
            maxargs[t] = max(maxargs.get(t, 0), n)
out = []
for a, lines in sorted(meta.items()):
    raw = open(os.path.join(RAW, f"{a:08X}.c")).read()
    sig = [l.split() for l in lines if l.startswith("SIG")][0]
    params = [l.split()[5].split(":")[0] for l in lines if l.startswith("PARAM")]
    if any(not re.match(r"^[rf]\d+$", p) for p in params):
        continue   # stack parameters: leave
    hidden = set(HID.findall(raw))
    if "in_r11" in raw and re.search(r"in_r11 \+ -?0x[0-9a-f]+\) = unaff_r", raw):
        hidden.discard("r11")   # register-save helper
    ret = sig[2].split(":")[0] if sig[1] != "void" else "-"
    if "," in sig[2] and "r3:" in sig[2]:
        ret = "r3"   # a register pair (Ghidra's r4:r3 guess for atan2 0xCC078, which returns its angle
                     # in r3 and leaves r4 set): the first register was taken, and callers lost r3
    fix_ret = sig[1] == "void" and a in used
    if fix_ret:
        ret = "r3"
        # a forwarder whose last call returns a float (e.g. 0x8FED8 -> 0x8FE5C, 0xCA49C -> atan2
        # 0xCC078) returns it in f1, not r3
        calls = [int(c, 16) for c in re.findall(r"\bf_([0-9A-F]{8})\(", raw)[1:]]
        if calls and calls[-1] in meta:
            last = [l.split() for l in meta[calls[-1]] if l.startswith("SIG")]
            if last and len(last[0]) > 2 and last[0][2].startswith("f1"):
                ret = "f1"
    if not hidden - set(params) and not fix_ret and not ALL:
        continue
    if ALL and len(params) < maxargs.get(a, 0) and not (hidden - set(params)) and not fix_ret:
        continue   # callers pass more than the inferred signature has: leave it to Ghidra
    if ALL and any(r.startswith("f") for r in params) and sig[1] in ("void",) and all(r.startswith("f") for r in params):
        continue   # float-only guesses on a void function: printf-style (variadic) routines, leave them
    regs = set(params) | hidden
    # arguments are positional: a hidden r6 means r3-r5 are arguments too (0x8C98C read r6-r8 and its
    # signature had only those, so callers dropped their first three arguments; 0x99328 the same)
    # (only within the argument registers r3-r10 / f1-f8: assembly passes r11/r12 on their own)
    # (not in the hand-written assembly kernel 0xC8CDC-0xD3700, docs/ANALYSIS.md: no C convention)
    for k, lo, hi in ((("r", 3, 10), ("f", 1, 8)) if not 0xC8CDC <= a < 0xD3700 else ()):
        top = max((int(r[1:]) for r in regs if r[0] == k and int(r[1:]) <= hi), default=0)
        regs |= {f"{k}{i}" for i in range(lo, top + 1)}
    regs = sorted(regs, key=lambda r: (r[0] == "f", int(r[1:])))
    out.append(f"{a:08X} {ret} {' '.join(regs)}".rstrip())
# hand-checked signatures (decomp/sig-override.txt, same line format) replace the inferred ones
ov = os.path.join(ROOT, "decomp", "sig-override.txt")
if os.path.exists(ov):
    hand = {l.split()[0]: l.strip() for l in open(ov) if l.strip() and not l.startswith("#")}
    # a parameter the function overwrites before reading it is not one (tools/regflow.py)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import regflow
    for line in hand.values():
        f = line.split()
        for r in f[2:]:
            if regflow.first_use(int(f[0], 16), r) == "write":
                print(f"WARNING: decomp/sig-override.txt: {f[0]} writes {r} before reading it: not a parameter")
    out = [l for l in out if l.split()[0] not in hand] + list(hand.values())
# pure forwarders (the whole body is one call with no arguments: values pass through in registers,
# e.g. 0xCC384 -> sqrt 0xCC3EC) take their callee's signature, after the hand-checked ones
final = {int(l.split()[0], 16): l.split()[1:] for l in out if l.strip()}
fwd = {}
for a in meta:
    body = open(os.path.join(RAW, f"{a:08X}.c")).read()
    m = re.search(r"\)\s*\{\s*(?:\w+ = )?f_([0-9A-F]{8})\(\);\s*(?:return(?: \w+)?;\s*)?\}\s*$", body)
    if m and int(m.group(1), 16) != a:
        fwd[a] = int(m.group(1), 16)
for _ in range(4):
    for a, t in fwd.items():
        if t in final and final.get(a) != final[t]:
            final[a] = final[t]
out = [f"{a:08X} {' '.join(v)}" for a, v in sorted(final.items())]
open(OUT, "w").write("\n".join(out) + "\n")
print(f"{len(out)} signatures corrected")
