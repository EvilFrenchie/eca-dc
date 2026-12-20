#!/bin/sh
# tools/dcall_list.sh <use list>: the functions decompiled code may call directly (decomp2c's
# DECOMP_DCALL): those in use, minus decomp/exclude.txt and decomp/native.txt (taken from elsewhere,
# as tools/decomp_use.py does)
cd "$(dirname "$0")/.."
python3 - "$1" <<'PY'
import sys
want = {int(x, 16) for x in open(sys.argv[1]).read().split()}
for f in ("decomp/exclude.txt", "decomp/native.txt"):
    try:
        want -= {int(x, 16) for x in open(f).read().split()}
    except FileNotFoundError:
        pass
print("\n".join(f"{a:08X}" for a in sorted(want)))
PY
