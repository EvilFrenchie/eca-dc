#!/usr/bin/env python3
"""Merge model packs (EMP2, dc/game/modelpack.c; all inputs in one format): models of the first pack in its file order, then
the models of the others that the first lacks, in their file order. Output in the same format.
    python3 tools/packmerge.py out.pack first.pack other.pack ..."""
import struct
import sys


def read(path):
    d = open(path, "rb").read()
    assert d[:4] in (b"EMP1", b"EMP2"), path
    global magic
    magic = d[:4]
    n = struct.unpack_from("<I", d, 4)[0]
    rows = [struct.unpack_from("<IIII", d, 8 + 16 * k) for k in range(n)]
    rows = [r for r in rows if r != (0, 0, 0, 0)]
    by_order = sorted(rows, key=lambda r: r[3])
    out = []
    for i, (a, c, off, order) in enumerate(by_order):
        end = by_order[i + 1][2] if i + 1 < len(by_order) else len(d)
        out.append(((a, c), d[off:end]))
    return out


out_path, paths = sys.argv[1], sys.argv[2:]
models, seen = [], set()
for p in paths:
    added = 0
    for key, blob in read(p):
        if key in seen:
            continue
        seen.add(key)
        models.append((key, blob))
        added += 1
    print(f"{p}: {added} models")
n = len(models)
off = 8 + 16 * n
idx = []
for k, (key, blob) in enumerate(models):
    assert len(blob) % 32 == 0
    idx.append((key[0], key[1], off, k))
    off += len(blob)
with open(out_path, "wb") as f:
    f.write(magic + struct.pack("<I", n))
    for r in sorted(idx):
        f.write(struct.pack("<IIII", *r))
    for key, blob in models:
        f.write(blob)
print(f"{n} models, {(off - 8 - 16 * n) / 1048576:.2f} MB -> {out_path}")
