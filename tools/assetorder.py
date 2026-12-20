#!/usr/bin/env python3
"""Lay out the Dreamcast's streamed data in the order the game first needs it.

Input: the serial log of a Flycast run of a build made with EXTRA="-DECA_USELOG" (optionally with
-DECA_INPUT_SCRIPT for scripted play): "U V <vrom block> <frame>" and "U T <pack entry> <frame>"
lines, in first-use order.

Output (build/disc/data, never committed):
  vrom_ordered.bin   the 4 KB VROM blocks the run used, in first-use order
  vrom_ordered.map   'EVOM' u32 count, then count x u16 VROM block numbers (file order)
  eca.texpack        build/eca.texpack with its texture data rewritten in first-use order (the
                     index stays sorted by key; offsets change); unused textures follow

Sequential first-use order means a scene's models and textures sit together on the disc: the
loader's read-ahead brings in what the next frames need with few seeks.

    python3 tools/assetorder.py <flycast serial log> [<log> ...]
"""
import os
import re
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "build", "disc", "data")
blocks, texs = [], []
seen_b, seen_t = set(), set()
for path in sys.argv[1:]:
    for m in re.finditer(rb"^U ([VT]) (\d+) (\d+)", open(path, "rb").read(), re.M):
        kind, n = m.group(1), int(m.group(2))
        if kind == b"V" and n not in seen_b:
            seen_b.add(n)
            blocks.append(n)
        elif kind == b"T" and n not in seen_t:
            seen_t.add(n)
            texs.append(n)

vrom = open(os.path.join(ROOT, "gamedata", "vrom.bin"), "rb").read()
with open(os.path.join(OUT, "vrom_ordered.bin"), "wb") as f:
    for b in blocks:
        f.write(vrom[b * 4096:(b + 1) * 4096])
with open(os.path.join(OUT, "vrom_ordered.map"), "wb") as f:
    f.write(b"EVOM" + struct.pack("<I", len(blocks)) + struct.pack(f"<{len(blocks)}H", *blocks))
print(f"VROM: {len(blocks)} blocks ({len(blocks) * 4 / 1024:.1f} MB) in first-use order")

src = open(os.path.join(ROOT, "build", "eca.texpack"), "rb").read()
assert src[:4] == b"ETP1"
count = struct.unpack_from("<I", src, 4)[0]
entries = [list(struct.unpack_from("<IIIIHHB3x", src, 8 + 24 * k)) for k in range(count)]
order = texs + [k for k in range(count) if k not in seen_t]
data, off = [], 8 + 24 * count
for k in order:
    e = entries[k]
    blob = src[e[2]:e[2] + e[3]]
    e[2] = off
    data.append(blob + b"\0" * (-len(blob) % 32))
    off += len(data[-1])
with open(os.path.join(OUT, "eca.texpack"), "wb") as f:
    f.write(b"ETP1" + struct.pack("<I", count))
    for e in entries:
        f.write(struct.pack("<IIIIHHB3x", *e))
    f.write(b"".join(data))
print(f"textures: {len(texs)} of {count} used, rewritten in first-use order")
