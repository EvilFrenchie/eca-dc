#!/usr/bin/env python3
"""Add the textures a run looked for and did not find to a texture pack.

The pack (tools/texpack.py) is built from host dumps of a few sheet states: the attract and the
start of stage 1. Later courses upload other VROM cells over the same sheet positions, so their
tiles have the same descriptors and other keys, and were converted at run time as 16-bit textures
(stage 1, courses 1-2: ~580 keys, mostly colour tiles that the pack stores as VQ at a fifth of the
size). A build with EXTRA="-DECA_USELOG" logs each missed key once, with the upload it comes from:

    U Y <descriptor> <VROM word address of the upload> <x> <y> <w> <h> <one upload: 1/0> <frame>

This tool reads the tile's texels straight from VROM (the upload's 8x8-block layout, as
dc/game/render.c reads it), converts them with tools/texpack.py's converter and writes a pack with
the new textures after the old ones, in first-use order. Tiles that span several uploads are
skipped (counted).

    python3 tools/texpack_add.py [--bcrom <banked_crom.bin>] <in.texpack> <out.texpack> <vrom.bin> <serial log> [<log> ...]

e.g. build/disc/data/eca.texpack, gamedata/vrom.bin. Outputs are game data: never committed.
Uploads streamed from the banked CROM (render.c: from_vrom 2) are keyed by their word index with
bit 31 set, and bit 30 when their words arrive byte-swapped; their texels come from --bcrom
(default gamedata/banked_crom.bin, CPU words, big-endian), read as render.c's texel16 does.
"""
import os
import re
import struct
import sys

import numpy as np

args = sys.argv[1:]
bcrom_path = "gamedata/banked_crom.bin"
if args[:1] == ["--bcrom"]:
    bcrom_path, args = args[1], args[2:]
src_pack, dst_pack, vrom_path, logs = args[0], args[1], args[2], args[3:]

# texpack.py's converter (everything before its main loop)
here = os.path.dirname(os.path.abspath(__file__))
code = open(os.path.join(here, "texpack.py")).read()
code = code[:code.index("\nentries = {}")]
saved = sys.argv
sys.argv = ["texpack", "/dev/null"]
tp = {"__file__": os.path.join(here, "texpack.py"), "__name__": "texpack_lib"}
exec(compile(code, "texpack", "exec"), tp)
sys.argv = saved
convert = tp["convert"]

DEC8X8 = np.array([
    1, 0, 5, 4, 9, 8, 13, 12, 3, 2, 7, 6, 11, 10, 15, 14, 17, 16, 21, 20, 25, 24, 29, 28, 19, 18, 23, 22, 27, 26, 31, 30,
    33, 32, 37, 36, 41, 40, 45, 44, 35, 34, 39, 38, 43, 42, 47, 46, 49, 48, 53, 52, 57, 56, 61, 60, 51, 50, 55, 54, 59, 58, 63, 62])

pack = open(src_pack, "rb").read()
assert pack[:4] == b"ETP1"
count = struct.unpack_from("<I", pack, 4)[0]
entries = [list(struct.unpack_from("<IIIIHHB3x", pack, 8 + 24 * k)) for k in range(count)]
have = {(e[0], e[1]) for e in entries}

wanted, skipped = {}, 0
for path in logs:
    for m in re.finditer(rb"^U Y ([0-9A-F]+) ([0-9A-F]+) (\d+) (\d+) (\d+) (\d+) (\d) (\d+)", open(path, "rb").read(), re.M):
        desc, cell = int(m.group(1), 16), int(m.group(2), 16)
        ux, uy, uw, uh, one, frame = (int(m.group(k)) for k in range(3, 9))
        if (desc, cell) in have or (desc, cell) in wanted:
            continue
        if not one:
            skipped += 1
            continue
        wanted[(desc, cell)] = (ux, uy, uw, uh, frame)

vrom = np.memmap(vrom_path, dtype="<u4", mode="r")
bcrom = None   # banked CROM as CPU words (big-endian in the file), loaded when a key needs it
new, sizes = [], {}
for (desc, cell), (ux, uy, uw, uh, frame) in sorted(wanted.items(), key=lambda kv: kv[1][4]):
    x, y, page, fmt = (desc & 63) * 32, ((desc >> 6) & 31) * 32, (desc >> 11) & 1, (desc >> 12) & 15
    w, h = 32 << ((desc >> 16) & 7), 32 << ((desc >> 19) & 7)
    if w > 256 or h > 256:   # as texpack.py: larger tiles stay run-time conversions
        skipped += 1
        continue
    ly, lx = np.mgrid[y - uy:y - uy + h, x - ux:x - ux + w]
    k = ((ly >> 3) * (uw >> 3) + (lx >> 3)) * 64 + DEC8X8[(ly & 7) * 8 + (lx & 7)]
    if cell & 0x80000000:   # banked CROM: render.c takes the file's raw (little-endian) word and
        if bcrom is None:     # byte-swaps it unless the upload arrived swapped
            bcrom = np.memmap(bcrom_path, dtype=">u4", mode="r")
        idx = (cell & 0x3FFFFFFF) + (k >> 1)
        if idx.max() >= len(bcrom):
            skipped += 1
            continue
        words = bcrom[idx].astype(np.uint32)
        if cell & 0x40000000:
            words = words.byteswap()
    else:
        words = vrom[(cell + (k >> 1)) & 0xFFFFFF]
    tex = np.where(k & 1, words >> 16, words & 0xFFFF).astype(np.uint16)
    fcode, data = convert(tex, fmt)
    if fcode in (2, 3):
        w = h = max(w, h)   # VQ: stored square
    new.append([desc, cell, 0, len(data), w, h, fcode, data])
    sizes[fcode] = sizes.get(fcode, 0) + len(data)

# old data keeps its order; the new textures follow, in the order the run first wanted them
total = count + len(new)
off = 8 + 24 * total
blobs = []
for e in entries:
    blob = pack[e[2]:e[2] + e[3]]
    e[2] = off
    blobs.append(blob + b"\0" * (-len(blob) % 32))
    off += len(blobs[-1])
for e in new:
    blob = e.pop()
    e[2] = off
    blobs.append(blob + b"\0" * (-len(blob) % 32))
    off += len(blobs[-1])
index = sorted(entries + new, key=lambda e: (e[0], e[1]))
with open(dst_pack, "wb") as f:
    f.write(b"ETP1" + struct.pack("<I", total))
    for e in index:
        f.write(struct.pack("<IIIIHHB3x", *e))
    f.write(b"".join(blobs))
names = {0: "ARGB1555", 1: "ARGB4444", 2: "VQ 1555", 3: "VQ 4444", 4: "PAL8 A4L4", 5: "PAL8 L8", 6: "PAL4"}
print(f"{len(new)} textures added ({skipped} skipped: several uploads or larger than 256), {count} -> {total}; "
      + ", ".join(f"{names[c]} {n / 1024:.0f} KB" for c, n in sorted(sizes.items())))
