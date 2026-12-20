#!/usr/bin/env python3
"""Convert Real3D models and texture tiles to a Dreamcast (PowerVR) pack.

Input: Supermodel trace-patch memory dumps (<prefix>.ram/.culllo/.poly/.tex) and gamedata/vrom.bin.
Model set: every model reachable from the draw-object table at RAM 0x3A4EAC (the loaded stage),
or with --frame only the models the dumped frame draws.

Output (build/, gitignored; game data never goes into the repository):
  <out>.models  little-endian pack, format below
  <out>.tex     texture tiles as PVR ARGB1555 / ARGB4444, twiddled, one per distinct tile+format

Pack format v1 (all little-endian, 4-byte aligned):
  header:  'EMDL' u32 version=1, u32 model_count, u32 texture_count, u32 model_dir_offset
  model directory: model_count x { u32 real3d_address, u32 colour_table, u32 offset, u32 size }
           (a model drawn under two colour tables is converted twice)
  model:   f32 centre[3], f32 radius, u32 group_count, then groups
  group:   u32 texture (0xFFFFFFFF = none), u32 flags, u32 vertex_count, then vertices
           flags: bit0 lit, bit1 double sided, bit2 translucent (alpha < 1), bit3 punch-through
                  (alpha test / 1-bit or keyed texture), bit4 high priority, bits 8-15 alpha (0-255),
                  bits 16-23 fog modifier (x16)
  vertex (24 bytes, PVR TA order): f32 x, y, z; u16 v_hi, u16 u_hi (upper halves of float u, v,
           PVR "16-bit UV"); u32 ARGB colour; s8 nx, ny, nz; u8 end_of_strip
  texture directory in <out>.tex: 'ETEX' u32 count, then count x { u16 width, u16 height,
           u16 pvr_format (0 = ARGB1555, 2 = ARGB4444), u16 mirror flags (bit0 U, bit1 V), u32 offset }
           followed by twiddled texel data.

    python3 tools/dcconvert.py <dump-prefix> build/eca [--frame] [--max-tex=N] [gamedata/vrom.bin]
"""
import collections
import struct
import sys

import numpy as np

sys.path.insert(0, __file__.rsplit("/", 1)[0] + "/../eca-decomp/tools")   # the Real3D decoder (eca-decomp)
import r3d  # noqa: E402

args = [a for a in sys.argv[1:] if not a.startswith("--")]
prefix, out = args[0], args[1]
vrom_path = args[2] if len(args) > 2 else "gamedata/vrom.bin"
frame_only = "--frame" in sys.argv
merge_strips = "--no-merge" not in sys.argv   # join polygons that share an edge into longer strips
max_tex = 2048
for a in sys.argv:
    if a.startswith("--max-tex="):
        max_tex = int(a.split("=")[1])   # subsample larger tiles (a stopgap until palettes / VQ)


def words_be(path):
    b = open(path, "rb").read()
    return struct.unpack(f">{len(b) // 4}I", b)


ram = words_be(prefix + ".ram")
cull_lo = words_be(prefix + ".culllo")
cull_hi = words_be(prefix + ".cullhi")
poly_ram = words_be(prefix + ".poly")
vb = open(vrom_path, "rb").read()
vrom = struct.unpack(f"<{len(vb) // 4}I", vb)
tex_ram = np.frombuffer(open(prefix + ".tex", "rb").read(), dtype=">u2").reshape(2048, 2048).astype(np.uint16)


def cull(addr):
    addr &= 0xFFFFFF
    if 0x800000 <= addr < 0x840000:
        return cull_hi, addr & 0x3FFFF
    if addr < 0x100000:
        return cull_lo, addr
    return None, 0


# ------------------------------------------------------------------ collect (model, colour table)
models = set()   # (address, colour table address)


def node(a, ctab, d, seen):
    mem, i = cull(a)
    if mem is None or d > 200 or (a, ctab) in seen:
        return
    seen.add((a, ctab))
    n = mem[i:i + 10]
    if (n[0] & 3) == 0 or (n[0] & 0x300) == 0x300:
        return
    child, sib = n[7] & 0x7FFFFFF, n[8] & 0x1FFFFFF
    if ((n[0] & 7) != 6 or n[0] & 0x10000000) and sib and not (sib & 0x1000000):
        node(sib, ctab, d + 1, seen)
    if n[0] & 4:
        ctab = (((n[3] >> 19) << 0) | ((n[7] >> 28) << 13) | ((n[8] >> 25) << 17)) & 0xFFFFF
    if n[0] & 8:
        lm, li = cull(child)
        if lm is not None:
            for k in range(4):
                e = lm[li + k] & 0xFFFFFF
                if child & 0x1000000:
                    models.add((e, ctab))
                else:
                    node(e, ctab, d + 1, seen)
    else:
        ptr(child, ctab, d + 1, seen)


def ptr(p, ctab, d, seen):
    if (p & 0xFFFFFF) == 0:
        return
    t = (p >> 24) & 5
    if t == 0:
        node(p, ctab, d, seen)
    elif t == 1:
        models.add((p & 0xFFFFFF, ctab))
    elif t == 4:
        mem, i = cull(p)
        while mem is not None and i < len(mem):
            if not (mem[i] & 0x1000000):
                node(mem[i] & 0xFFFFFF, ctab, d + 1, seen)
            if mem[i] & 0x2000000:
                break
            i += 1


sys.setrecursionlimit(50000)
seen = set()
if frame_only:
    addr, vps = 0x800000, set()
    while addr and addr not in vps and addr != 0x01000000:
        vps.add(addr)
        mem, i = cull(addr)
        v = mem[i:i + 0x26]
        if not v[0] & 0x20:
            ptr(v[2], 0, 0, seen)
        addr = v[1]
else:
    for w in ram[0x3A4EAC // 4:0x3A4EAC // 4 + 4096]:
        node(w & 0xFFFFFF, 0, 0, seen)
print(f"{len(models)} models ({'frame' if frame_only else 'stage'})")

# ------------------------------------------------------------------ textures


def twiddle_index(w, h):
    """PVR twiddled order for a w x h power-of-two texture: index of texel (x, y)"""
    def interleave(x, y, n):
        r = 0
        for b in range(n):
            r |= ((y >> b) & 1) << (2 * b) | ((x >> b) & 1) << (2 * b + 1)
        return r
    m = min(w, h)
    bits = m.bit_length() - 1
    idx = np.zeros((h, w), np.int64)
    for y in range(h):
        for x in range(w):
            # rectangular: square m x m blocks laid out along the longer side
            block = (x // m) if w > h else (y // m)
            idx[y, x] = block * m * m + interleave(x % m, y % m, bits)
    return idx


_twiddle = {}
textures = {}   # key -> index
tex_blobs = []


def texture_id(t):
    x, y, w, h, page, fmt, mu, mv = t
    key = (x, y, w, h, page, fmt, mu, mv)
    if key in textures:
        return textures[key]
    ys = ((y + np.arange(h)) & 1023) + page * 1024
    xs = (x + np.arange(w)) & 2047
    rgba = r3d.texel_rgba(tex_ram[np.ix_(ys, xs)], fmt)
    while w > max_tex or h > max_tex:
        if w > max_tex:
            rgba, w = rgba[:, ::2], w // 2
        if h > max_tex:
            rgba, h = rgba[::2], h // 2
    if fmt in (0, 5, 6, 8, 9, 10, 11):     # 1-bit alpha
        a = (rgba[..., 3] >= 0.5).astype(np.uint32)
        c = (np.round(rgba[..., :3] * 31).astype(np.uint32))
        texel = (a << 15) | (c[..., 0] << 10) | (c[..., 1] << 5) | c[..., 2]
        pvr = 0
    else:                                  # graded alpha
        c = np.round(rgba * 15).astype(np.uint32)
        texel = (c[..., 3] << 12) | (c[..., 0] << 8) | (c[..., 1] << 4) | c[..., 2]
        pvr = 2
    if (w, h) not in _twiddle:
        _twiddle[(w, h)] = twiddle_index(w, h)
    tw = np.zeros(w * h, np.uint16)
    tw[_twiddle[(w, h)].ravel()] = texel.ravel()
    textures[key] = len(tex_blobs)
    tex_blobs.append((w, h, pvr, (1 if mu else 0) | (2 if mv else 0), tw.tobytes()))
    return textures[key]


# ------------------------------------------------------------------ models


def f16hi(f):
    return struct.unpack("<I", struct.pack("<f", f))[0] >> 16


def convert_model(addr, ctab):
    mem, i = (poly_ram, addr) if addr < 0x100000 else (vrom, addr)
    polys = r3d.decode_model(mem, i, ctab, poly_ram)
    pts = np.array([p for q in polys for p in q.pos] or [(0, 0, 0)], np.float64)
    lo, hi = pts.min(0), pts.max(0)
    centre = (lo + hi) / 2
    radius = float(np.sqrt(((pts - centre) ** 2).sum(1)).max())
    groups = collections.OrderedDict()
    for pi, p in enumerate(polys):
        nxt = polys[pi + 1] if pi + 1 < len(polys) else None
        tid = 0xFFFFFFFF
        if p.tex:
            tid = texture_id(p.tex)
            tw, th = p.tex[2], p.tex[3]
        f = p.flags
        punch = f["alpha_test"] or (p.tex is not None and p.tex[5] in (0, 5, 6, 8, 9, 10, 11))
        translucent = p.alpha < 255 or (p.tex is not None and p.tex[5] in (1, 2, 3, 4, 7))
        flags = ((1 if f["lit"] else 0) | (2 if f["double_sided"] else 0) | (4 if translucent else 0)
                 | (8 if punch else 0) | (16 if f["high_priority"] else 0) | (p.alpha << 8)
                 | (min(255, int(f["fog"] * 16)) << 16))
        g = groups.setdefault((tid, flags), dict(strips=[], du=0.0, dv=0.0))
        argb = (0xFF << 24) | (p.colour[0] << 16) | (p.colour[1] << 8) | p.colour[2]
        pu = pv = 1
        if p.tex:
            pu = tw * (2 if p.tex[6] else 1)
            pv = th * (2 if p.tex[7] else 1)

        def vtuple(vi, du, dv):
            x, y, z = p.pos[vi]
            u, v = p.uv[vi]
            if p.tex:
                u, v = (u - du) / tw, (v - dv) / th
            n = p.nrm[vi]
            return (x, y, z, f16hi(v), f16hi(u), argb, int(max(-127, min(127, n[0] * 127))),
                    int(max(-127, min(127, n[1] * 127))), int(max(-127, min(127, n[2] * 127))),
                    abs(u) <= 2.0 and abs(v) <= 2.0)

        nv = len(p.pos)
        appended = False
        if merge_strips and g["strips"]:
            strip = g["strips"][-1]
            cyc = [vtuple(k, g["du"], g["dv"]) for k in range(nv)]
            if all(t[9] for t in cyc) and len(strip) >= 2:
                A, B = strip[-2], strip[-1]
                keys = [t[:9] for t in cyc]
                if A[:9] in keys and B[:9] in keys:
                    ia, ib = keys.index(A[:9]), keys.index(B[:9])
                    if nv == 3:
                        strip.append(cyc[3 - ia - ib])
                        appended = True
                    elif (ia - ib) % 4 in (1, 3):   # A, B adjacent in the quad
                        # append the vertex next to A (not B), then the one next to B (not A)
                        pa = (ia + (ia - ib)) % 4
                        pb = (ib + (ib - ia)) % 4
                        strip.append(cyc[pa])
                        strip.append(cyc[pb])
                        appended = True
        if not appended:
            # new strip: Real3D UVs often sit tens of thousands of texels from 0, and PVR 16-bit
            # UVs keep 7 mantissa bits, so start each strip near 0 by whole periods (one tile, or
            # two when mirrored), which leaves the sampled image unchanged
            du = dv = 0.0
            if p.tex:
                du = np.floor(min(uv[0] for uv in p.uv) / pu) * pu
                dv = np.floor(min(uv[1] for uv in p.uv) / pv) * pv
            g["du"], g["dv"] = du, dv
            order = [0, 1, 3, 2] if nv == 4 else [0, 1, 2]    # quad -> strip
            # lookahead: end the strip on the edge shared with the next polygon, so it can continue
            if merge_strips and nxt is not None:
                shared = [k for k in range(nv) if p.pos[k] in nxt.pos]
                edge = None
                if nv == 3 and len(shared) >= 2:
                    edge = shared[:2]
                elif nv == 4:
                    for a_, b_ in ((0, 1), (1, 2), (2, 3), (3, 0)):
                        if a_ in shared and b_ in shared:
                            edge = [a_, b_]
                            break
                if edge:
                    P, Q = edge
                    if nv == 3:
                        order = [3 - P - Q, P, Q]
                    else:
                        # s1, s2 must be opposite corners: strip (opp Q, opp P, P, Q)
                        order = [(Q + 2) % 4, (P + 2) % 4, P, Q]
            g["strips"].append([vtuple(k, du, dv) for k in order])
    blob = bytearray(struct.pack("<ffffI", *centre, radius, len(groups)))
    nverts = 0
    for (tid, flags), g in groups.items():
        verts = []
        for strip in g["strips"]:
            for k, t in enumerate(strip):
                verts.append(struct.pack("<fffHHIbbbB", *t[:9], 1 if k == len(strip) - 1 else 0))
        blob += struct.pack("<III", tid, flags, len(verts)) + b"".join(verts)
        nverts += len(verts)
    return bytes(blob), len(polys), nverts


blobs, total_polys, total_verts = [], 0, 0
for addr, ctab in sorted(models):
    b, np_, nv = convert_model(addr, ctab)
    blobs.append((addr, ctab, b))
    total_polys += np_
    total_verts += nv

with open(out + ".models", "wb") as f:
    hdr = 16
    dir_off = hdr
    data_off = dir_off + 16 * len(blobs)
    f.write(b"EMDL" + struct.pack("<III", 1, len(blobs), len(tex_blobs)))
    # model_dir_offset is implied (16); keep the header 16 bytes
    off = data_off
    for addr, ctab, b in blobs:
        f.write(struct.pack("<IIII", addr, ctab, off, len(b)))
        off += len(b)
    for addr, ctab, b in blobs:
        f.write(b)
models_size = off

with open(out + ".tiles", "w") as f:   # the Real3D tile behind each texture (for tools/texpack.py)
    for key, idx in sorted(textures.items(), key=lambda kv: kv[1]):
        f.write(" ".join(str(int(v)) for v in key) + "\n")

with open(out + ".tex", "wb") as f:
    f.write(b"ETEX" + struct.pack("<I", len(tex_blobs)))
    off = 8 + 12 * len(tex_blobs)
    for w, h, pvr, mir, data in tex_blobs:
        f.write(struct.pack("<HHHHI", w, h, pvr, mir, off))
        off += len(data)
    for w, h, pvr, mir, data in tex_blobs:
        f.write(data)
tex_size = off

print(f"models: {len(blobs)}, polygons {total_polys}, strip vertices {total_verts}, "
      f"{models_size / 1048576:.2f} MB -> {out}.models")
print(f"textures: {len(tex_blobs)} tiles, {tex_size / 1048576:.2f} MB (16-bit twiddled, before VQ) -> {out}.tex")
