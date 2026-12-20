#!/usr/bin/env python3
"""Pre-converted Dreamcast textures for the game's Real3D texture tiles.

The game fills its texture sheet with 256x256 cells copied from VROM (48 at boot, more at each
stage load); polygons then use tiles of that sheet in one of 12 texel formats. This tool converts
every tile the models use, for each sheet state given, into the PowerVR format that fits it:

  T1RGB5 / RGBA4 colour     ->  ARGB1555 / ARGB4444, VQ-compressed when square and >= 64x64
  A4L4 (4 nibble planes)    ->  8 bpp paletted, palette bank "A4L4" (exact)
  L8 (2 byte planes)        ->  8 bpp paletted, palette bank "L8" (exact)
  L4 contour (4 planes)     ->  4 bpp paletted, palette bank "L4" (exact)

A texture is keyed by its tile descriptor (as dc/game/render.c builds it from the polygon header)
and the VROM word address of the uploaded cell at the tile's origin, which the runtime knows from
its upload records: the same key always means the same texels.

Input: host dumps made with ECA_DUMP_FRAME (<prefix>.texups/.ram/.culllo/.cullhi/.poly) after
eca-decomp/tools/texsheet.py. Output (build/, never committed):
  <out>.texpack   'ETP1', u32 count, then count x { u32 desc, u32 cell, u32 offset, u32 size,
                  u16 w, u16 h, u8 format, u8 pad[3] } sorted by (desc, cell), then the data
  formats: 0 ARGB1555 twiddled, 1 ARGB4444 twiddled, 2 VQ ARGB1555, 3 VQ ARGB4444,
           4 PAL8 bank A4L4, 5 PAL8 bank L8, 6 PAL4 bank L4 (paletted data is twiddled too)

    python3 tools/texpack.py build/eca <dump-prefix> [<dump-prefix> ...]
"""
import collections
import struct
import sys

import numpy as np

out, prefixes = sys.argv[1], sys.argv[2:]
rng = np.random.default_rng(1)


def tile_list(prefix):
    """(x, y, w, h, page, fmt, mirror_u, mirror_v) of every tile the dump's models use"""
    saved = sys.argv
    sys.argv = ["dcconvert", prefix, "/dev/null"]
    src = open(__file__.rsplit("/", 1)[0] + "/dcconvert.py").read()
    head = src[:src.index("# ------------------------------------------------------------------ textures")]
    env = {"__file__": __file__.rsplit("/", 1)[0] + "/dcconvert.py", "__name__": "dcconvert_head"}
    exec(compile(head, "dcconvert-head", "exec"), env)
    sys.argv = saved
    r3d, tiles = env["r3d"], set()
    for addr, ctab in env["models"]:
        mem, i = (env["poly_ram"], addr) if addr < 0x100000 else (env["vrom"], addr)
        try:
            polys = r3d.decode_model(mem, i, ctab, env["poly_ram"])
        except Exception:
            continue
        for p in polys:
            if p.tex:
                tiles.add(tuple(int(v) for v in p.tex))
    return tiles


_tw = {}


def twiddle_order(w, h):
    """index into the twiddled stream for texel (y, x) of a w x h power-of-two texture"""
    if (w, h) not in _tw:
        m = min(w, h)
        bits = m.bit_length() - 1
        y, x = np.mgrid[0:h, 0:w]
        r = np.zeros((h, w), np.int64)
        for b in range(bits):
            r |= ((y % m >> b) & 1) << (2 * b) | ((x % m >> b) & 1) << (2 * b + 1)
        block = (x // m) if w > h else (y // m)
        _tw[(w, h)] = block * m * m + r
    return _tw[(w, h)]


def twiddled(a):
    h, w = a.shape[:2]
    o = np.zeros_like(a.reshape(h * w, *a.shape[2:]))
    o[twiddle_order(w, h).ravel()] = a.reshape(h * w, *a.shape[2:])
    return o


def vq(texels16, argb):
    """VQ: 256-entry codebook of 2x2 blocks (k-means in ARGB space), one index per block"""
    h, w = texels16.shape
    blocks = argb.reshape(h // 2, 2, w // 2, 2, 4).transpose(0, 2, 3, 1, 4).reshape(-1, 16)   # per block: x-major
    raw = texels16.reshape(h // 2, 2, w // 2, 2).transpose(0, 2, 3, 1).reshape(-1, 4)
    uniq, inv = np.unique(raw, axis=0, return_inverse=True)
    if len(uniq) <= 256:   # exact
        book = np.zeros((256, 4), np.uint16)
        book[:len(uniq)] = uniq
        idx = inv.reshape(h // 2, w // 2)
    else:
        centres = blocks[rng.choice(len(blocks), 256, replace=False)].astype(np.float32)
        b = blocks.astype(np.float32)
        for _ in range(10):
            d = (b * b).sum(1)[:, None] - 2 * b @ centres.T + (centres * centres).sum(1)[None]
            a = d.argmin(1)
            for k in range(256):
                sel = a == k
                if sel.any():
                    centres[k] = b[sel].mean(0)
                else:
                    centres[k] = b[rng.integers(len(b))]
        d = (b * b).sum(1)[:, None] - 2 * b @ centres.T + (centres * centres).sum(1)[None]
        a = d.argmin(1)
        book = None
        idx = a.reshape(h // 2, w // 2)
        cb = centres.reshape(256, 4, 4)   # 4 texels x ARGB
        book = cb
    return book, idx


def pack1555(argb):
    a, r, g, b = (np.clip(np.round(argb[..., k] * s), 0, s).astype(np.uint16) for k, s in ((0, 1), (1, 31), (2, 31), (3, 31)))
    return (a << 15) | (r << 10) | (g << 5) | b


def pack4444(argb):
    a, r, g, b = (np.clip(np.round(argb[..., k] * 15), 0, 15).astype(np.uint16) for k in range(4))
    return (a << 12) | (r << 8) | (g << 4) | b


def convert(tex, fmt):
    """tex: h x w uint16 sheet texels. Returns (format code, bytes)."""
    h, w = tex.shape
    v = tex.astype(np.uint32)
    if fmt in (1, 2, 3, 4):      # A4L4: palette index = alpha << 4 | luminance
        ls, as_ = {1: (0, 4), 2: (4, 0), 3: (8, 12), 4: (12, 8)}[fmt]
        idx = ((((v >> as_) & 15) << 4) | ((v >> ls) & 15)).astype(np.uint8)
        return 4, twiddled(idx).tobytes()
    if fmt in (5, 6):            # L8: palette index = luminance, 0xFF transparent
        idx = ((v >> (0 if fmt == 5 else 8)) & 0xFF).astype(np.uint8)
        return 5, twiddled(idx).tobytes()
    if fmt >= 8:                 # L4 contour: 4 bpp, two texels per byte (low nibble first)
        idx = twiddled(((v >> {8: 0, 9: 4, 10: 8, 11: 12}[fmt]) & 15).astype(np.uint8))
        return 6, (idx[0::2] | (idx[1::2] << 4)).astype(np.uint8).tobytes()
    if fmt == 0:                 # T1RGB5: bit 15 = transparent
        argb = np.stack([1.0 - ((v >> 15) & 1), ((v >> 10) & 31) / 31, ((v >> 5) & 31) / 31, (v & 31) / 31], -1)
        packf, base = pack1555, 0
        native = ((tex ^ 0x8000)).astype(np.uint16)
    else:                        # RGBA4 -> ARGB4444
        argb = np.stack([(v & 15) / 15, ((v >> 12) & 15) / 15, ((v >> 8) & 15) / 15, ((v >> 4) & 15) / 15], -1)
        packf, base = pack4444, 1
        native = (((v & 15) << 12) | (v >> 4)).astype(np.uint16)
    if w * h >= 4096:
        if w != h:   # VQ wants square: repeat along the short side (normalised UVs are unchanged)
            m = max(w, h)
            native = np.repeat(np.repeat(native, m // h, axis=0), m // w, axis=1)
            argb = np.repeat(np.repeat(argb, m // h, axis=0), m // w, axis=1)
        book, idx = vq(native, argb.astype(np.float32))
        if book.dtype != np.uint16:
            book = packf(book)   # 256 x 4 texels
        # codebook texel order within a block is twiddled: (x0,y0), (x0,y1), (x1,y0), (x1,y1)
        data = book.astype("<u2").tobytes() + twiddled(idx.astype(np.uint8)).tobytes()
        return base + 2, data
    return base, twiddled(native).astype("<u2").tobytes()


def desc_of(t):
    x, y, w, h, page, fmt, mu, mv = t
    code = lambda n: {32: 0, 64: 1, 128: 2, 256: 3, 512: 4, 1024: 5}[n]
    return ((x >> 5) | ((y >> 5) << 6) | (page << 11) | (fmt << 12) | (code(w) << 16) | (code(h) << 19)
            | ((1 << 22) if mu else 0) | ((1 << 23) if mv else 0))


entries = {}
stats = collections.Counter()
for prefix in prefixes:
    sheet = np.fromfile(prefix + ".tex", dtype=">u2").reshape(2048, 2048)
    cell = {}
    for line in sorted(open(prefix + ".texups"), key=lambda l: int(l.split()[0])):
        gen, page, x, y, w, h, sixteen, from_vrom = (int(v) for v in line.split()[:8])
        addr = int(line.split()[8], 16)
        for cy in range(y // 32, (y + h) // 32):
            for cx in range(x // 32, (x + w) // 32):
                cell[(page, cx, cy)] = addr
    tiles = tile_list(prefix)
    for t in sorted(tiles):
        x, y, w, h, page, fmt, mu, mv = t
        src = cell.get((page, x // 32, y // 32))
        if src is None or w > 256 or h > 256:
            stats["skipped (no upload / too large)"] += 1
            continue
        key = (desc_of(t) & 0x3FFFFF, src)   # mirror bits do not change the texels
        if key in entries:
            continue
        ys = (y + np.arange(h)) % 1024 + page * 1024
        xs = (x + np.arange(w)) % 2048
        code, data = convert(sheet[np.ix_(ys, xs)], fmt)
        if code in (2, 3):
            w = h = max(w, h)   # stored square
        entries[key] = (w, h, code, data)
        stats[code] += len(data)
    print(f"{prefix}: {len(tiles)} tiles, {len(entries)} textures so far", flush=True)

keys = sorted(entries)
with open(out + ".texpack", "wb") as f:
    f.write(b"ETP1" + struct.pack("<I", len(keys)))
    off = 8 + 24 * len(keys)
    for k in keys:
        w, h, code, data = entries[k]
        f.write(struct.pack("<IIIIHHB3x", k[0], k[1], off, len(data), w, h, code))
        off += (len(data) + 31) & ~31
    for k in keys:
        data = entries[k][3]
        f.write(data + b"\0" * (-len(data) % 32))
names = {0: "ARGB1555", 1: "ARGB4444", 2: "VQ 1555", 3: "VQ 4444", 4: "PAL8 A4L4", 5: "PAL8 L8", 6: "PAL4 L4"}
total = sum(v for k, v in stats.items() if isinstance(k, int))
for k, v in sorted(stats.items(), key=lambda kv: str(kv[0])):
    print(f"  {names.get(k, k)}: {v / 1048576:.2f} MB" if isinstance(k, int) else f"  {k}: {v}")
print(f"{len(keys)} textures, {total / 1048576:.2f} MB -> {out}.texpack")
