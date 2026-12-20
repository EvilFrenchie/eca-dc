#!/usr/bin/env python3
"""Choose which decompiled functions replace recompiled ones (docs/DECOMP.md).

Writes build/decomp/use.txt (tools/ppc2c.py leaves these out) and build/gen/decomp_NN.c (unity
files including build/decomp/c/<addr>.c); the hot ones (a port's profile, ECA_HOT_LIST=<file>: the
Dreamcast port's dc/game/hot.txt) go to decomp_hot.c, which it compiles at -O2 (the rest at -Os).
Run before tools/ppc2c.py, with the same ECA_HOT_LIST.

    python3 tools/decomp_use.py all                 every converted function
    python3 tools/decomp_use.py none
    python3 tools/decomp_use.py file <list>         addresses (hex) from a file
    python3 tools/decomp_use.py range <i> <j>       converted functions i..j-1 (for bisecting)
    ... --exclude <list>                            minus the addresses in a file
"""
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
D = os.path.join(ROOT, "build", "decomp")
GEN = os.path.join(ROOT, "build", "gen")
PER_FILE = 150

args = sys.argv[1:]
exclude = set()
if "--exclude" in args:
    k = args.index("--exclude")
    exclude = {int(x, 16) for x in open(args[k + 1]).read().split()}
    args = args[:k] + args[k + 2:]
conv = [int(x, 16) for x in open(os.path.join(D, "converted.txt")).read().split()]
mode = args[0] if args else "all"
if mode == "all":
    use = conv
elif mode == "none":
    use = []
elif mode == "file":
    want = {int(x, 16) for x in open(args[1]).read().split()}
    use = [a for a in conv if a in want]
elif mode == "range":
    use = conv[int(args[1]):int(args[2])]
else:
    sys.exit(__doc__)
# functions known to go wrong in decompiled form on paths the tests do not reach (docs/DECOMP.md)
bad = os.path.join(ROOT, "decomp", "exclude.txt")
if os.path.exists(bad):
    exclude |= {int(x, 16) for x in open(bad).read().split()}
# functions with native versions (tools/ppc2c.py HLE, runtime/mathlib.c) are never taken from here
native = os.path.join(ROOT, "decomp", "native.txt")
if os.path.exists(native) and not os.environ.get("ECA_NO_MATHLIB"):
    exclude |= {int(x, 16) for x in open(native).read().split()}
use = [a for a in use if a not in exclude]
os.makedirs(GEN, exist_ok=True)
for f in os.listdir(GEN):
    if f.startswith("decomp_"):
        os.remove(os.path.join(GEN, f))
with open(os.path.join(D, "use.txt"), "w") as f:
    f.write("".join(f"{a:08X}\n" for a in use))
hot = set()
hot_path = os.environ.get("ECA_HOT_LIST")
if hot_path:
    for line in open(hot_path):
        line = line.split("#")[0].strip()
        if line:
            hot.add(int(line, 16))
hot_use = [a for a in use if a in hot]
rest = [a for a in use if a not in hot]
with open(os.path.join(GEN, "decomp_hot.c"), "w") as f:
    f.write('#include "../decomp/protos.h"\n')
    for a in hot_use:
        f.write(f'#include "../decomp/c/{a:08X}.c"\n')
for n in range(0, max(len(rest), 1), PER_FILE):
    with open(os.path.join(GEN, f"decomp_{n // PER_FILE:02d}.c"), "w") as f:
        f.write('#include "../decomp/protos.h"\n')
        for a in rest[n:n + PER_FILE]:
            f.write(f'#include "../decomp/c/{a:08X}.c"\n')
print(f"{len(use)} decompiled functions in use ({len(hot_use)} hot, in decomp_hot.c)")
