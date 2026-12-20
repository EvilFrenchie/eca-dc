"""Real3D (Model 3 Step 2.x) data decoding, shared by the scene walker, the offline renderer and
the Dreamcast model converter. Formats follow Supermodel's New3D renderer (GPL; reimplemented
here from its documented field layout, no code copied verbatim beyond field definitions).

Memories are tuples of 32-bit words; texture RAM is a 2048x2048 array of 16-bit texels.
"""
import struct

import numpy as np

VERTEX_SCALE = 1.0 / 2048.0          # Step 2.x vertices: 13.11 fixed point
SHARED = [0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4]


def s32(w):
    return w - 0x100000000 if w & 0x80000000 else w


def s8(b):
    return b - 256 if b & 0x80 else b


def f32(w):
    return struct.unpack(">f", struct.pack(">I", w & 0xFFFFFFFF))[0]


class Poly:
    __slots__ = ("pos", "nrm", "uv", "colour", "alpha", "flags", "tex", "h")

    def __init__(self):
        self.pos = []     # n x (x, y, z) model space
        self.nrm = []     # n x (x, y, z)
        self.uv = []      # n x (u, v) in texels of the texture tile
        self.colour = (255, 255, 255)
        self.alpha = 255
        self.flags = {}
        self.tex = None   # (x, y, w, h, page, format, mirrorU, mirrorV) or None
        self.h = None     # raw 7-word header


def decode_model(mem, i, colour_table=None, poly_ram=None, limit=20000):
    """decode the model starting at word i of mem; returns a list of Poly"""
    polys = []
    prev = [((0.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 0.0))] * 4
    while len(polys) < limit:
        if i + 7 > len(mem):
            break
        h = mem[i:i + 7]
        if h[6] == 0:
            break
        nv = 4 if h[0] & 0x40 else 3
        p = Poly()
        p.h = h
        face_n = tuple(s32(h[k]) / 256 / 4194304.0 for k in (1, 2, 3))
        smooth = bool(h[1] & 0x08)
        uvscale = 1.0 if h[1] & 0x40 else 1.0 / 8.0
        verts = []
        for k in range(4):
            if h[0] & (1 << k):
                verts.append(prev[k])
        d = i + 7
        while len(verts) < nv:
            ix, iy, iz, it = mem[d:d + 4]
            pos = (s32(ix) / 256 * VERTEX_SCALE, s32(iy) / 256 * VERTEX_SCALE, s32(iz) / 256 * VERTEX_SCALE)
            nrm = (s8(ix & 0xFF) / 127.0, s8(iy & 0xFF) / 127.0, s8(iz & 0xFF) / 127.0) if smooth else face_n
            uv = ((it >> 16) * uvscale, (it & 0xFFFF) * uvscale)
            verts.append((pos, nrm, uv))
            d += 4
        if not smooth:
            verts = [(v[0], face_n, v[2]) for v in verts]
        if h[1] & 2:   # colour in the header
            p.colour = (h[4] >> 24, (h[4] >> 16) & 0xFF, (h[4] >> 8) & 0xFF)
        elif colour_table is not None and poly_ram is not None:
            c = poly_ram[(colour_table + ((h[4] >> 8) & 0xFFF)) & 0xFFFFF]
            p.colour = ((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF)
        p.alpha = 255 if h[6] & 0x800000 else (((h[6] >> 18) & 0x3F) * 255) // 32
        discard = (h[0] & 0x300) == 0x300
        if (h[0] & 0x200) and not (h[0] & 0x100):
            p.alpha //= 2
        p.flags = dict(double_sided=bool(h[1] & 0x10), smooth=smooth, fixed_shading=bool(h[1] & 0x20),
                       lit=not (h[6] & 0x10000), alpha_test=bool(h[6] & 0x80000000),
                       high_priority=bool(h[6] & 0x10), layered=bool(h[6] & 0x8), discard=discard,
                       fog=((h[6] >> 11) & 0x1F) / 16.0)
        if h[6] & 0x400:
            w = (h[3] >> 3) & 7
            hh = h[3] & 7
            w = 32 << (0 if w >= 6 else w)
            hh = 32 << (0 if hh >= 6 else hh)
            x = (32 * (((h[4] & 0x1F) << 1) | ((h[5] >> 7) & 1))) & 2047
            y = (32 * (h[5] & 0x1F)) & 2047
            fmt = (h[6] >> 7) & 7
            if p.flags["alpha_test"] and 1 <= fmt <= 4:
                fmt += 7
            p.tex = (x, y, w, hh, (h[4] & 0x40) >> 6, fmt, bool(h[2] & 2), bool(h[2] & 1))
        p.pos = [v[0] for v in verts]
        p.nrm = [v[1] for v in verts]
        p.uv = [v[2] for v in verts]
        if not discard:
            polys.append(p)
        for k in range(4):
            prev[k] = verts[k] if k < len(verts) else verts[-1]
        if h[1] & 4:
            break
        i = d
    return polys


def texel_rgba(value, fmt):
    """decode 16-bit texels (numpy uint16 array) of a Real3D format to float RGBA (0-1)"""
    v = value.astype(np.uint32)
    out = np.zeros(v.shape + (4,), np.float32)
    if fmt == 0:      # T1RGB5
        out[..., 0] = ((v >> 10) & 31) / 31
        out[..., 1] = ((v >> 5) & 31) / 31
        out[..., 2] = (v & 31) / 31
        out[..., 3] = 1.0 - ((v >> 15) & 1)
    elif fmt in (1, 2, 3, 4):   # A4L4 in one of four nibble pairs
        lum_shift, a_shift = {1: (0, 4), 2: (4, 0), 3: (8, 12), 4: (12, 8)}[fmt]
        out[..., 0:3] = (((v >> lum_shift) & 15) / 15)[..., None]
        out[..., 3] = ((v >> a_shift) & 15) / 15
    elif fmt in (5, 6):         # L8, 0xFF = transparent
        l8 = ((v >> (0 if fmt == 5 else 8)) & 0xFF)
        out[..., 0:3] = (l8 / 255)[..., None]
        out[..., 3] = np.where(l8 == 255, 0.0, 1.0)
    elif fmt == 7:    # RGBA4
        for c, sh in enumerate((12, 8, 4, 0)):
            out[..., c] = ((v >> sh) & 15) / 15
    else:             # 8-11: L4 contour, 0xF = transparent
        l4 = (v >> {8: 0, 9: 4, 10: 8, 11: 12}[fmt]) & 15
        out[..., 0:3] = (l4 / 15)[..., None]
        out[..., 3] = np.where(l4 == 15, 0.0, 1.0)
    return out


def matrix_from_table(cull_mem, base_index, n):
    """Real3D matrix n (12 floats: translation, then 3x3 rows) as a 4x4 numpy matrix"""
    s = [f32(w) for w in cull_mem[base_index + n * 12: base_index + n * 12 + 12]]
    m = np.identity(4)
    m[0, :3] = s[3:6]
    m[1, :3] = s[6:9]
    m[2, :3] = s[9:12]
    m[:3, 3] = s[0:3]
    return m
