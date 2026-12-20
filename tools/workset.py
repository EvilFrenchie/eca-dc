#!/usr/bin/env python3
"""Geometry working set over time, for designing Dreamcast streaming.

Input: a Supermodel trace made with SM_TRACE_ENTRIES=1 (one "E <frame> cam <12 floats> | <entry>:<n> ..."
line per frame: the static culling-RAM subtrees the frame reaches) and a memory dump of the same
run (SM_TRACE_DUMP) for the subtree contents. Each subtree's size is the Real3D size of its
distinct models; the converted size is estimated with the measured pack/Real3D ratio (1.42).

Reports: per-frame working set, distinct data over the run, how much new data arrives per
second, and an LRU cache simulation (cache size -> bytes loaded, worst second) at 57.5 fps.
    python3 tools/workset.py <trace> <dump-prefix> [gamedata/vrom.bin]
Frames before SKIP (60) are boot: the start-up pass touches all 4096 objects once.
"""
import collections
import struct
import sys

sys.path.insert(0, __file__.rsplit("/", 1)[0] + "/../eca-decomp/tools")   # the Real3D decoder (eca-decomp)
import r3d  # noqa: E402

trace, dump = sys.argv[1], sys.argv[2]
vrom_path = sys.argv[3] if len(sys.argv) > 3 else "gamedata/vrom.bin"
FPS = 57.5
SKIP = 60
PACK_RATIO = 1.42


def words_be(path):
    b = open(path, "rb").read()
    return struct.unpack(f">{len(b) // 4}I", b)


lo = words_be(dump + ".culllo")
poly = words_be(dump + ".poly")
vb = open(vrom_path, "rb").read()
vrom = struct.unpack(f"<{len(vb) // 4}I", vb)
sys.setrecursionlimit(50000)

frames = []
for line in open(trace, errors="replace"):
    if not line.startswith("E "):
        continue
    head, _, ents = line.partition("|")
    f = head.split()
    cam = [float(x) for x in f[3:15]]
    e = [int(tok.split(":")[0], 16) for tok in ents.split()]
    if int(f[1]) >= SKIP:
        frames.append((int(f[1]), cam, e))
print(f"{len(frames)} frames ({len(frames) / FPS:.0f} s at {FPS} fps)")

msize = {}


def model_bytes(a):
    if a not in msize:
        mem, i = (poly, a) if a < 0x100000 else (vrom, a)
        j = i
        while j + 7 <= len(mem):
            h = mem[j:j + 7]
            if h[6] == 0:
                break
            nv = 4 if h[0] & 0x40 else 3
            j += 7 + (nv - r3d.SHARED[h[0] & 15]) * 4
            if h[1] & 4:
                break
        msize[a] = (j - i) * 4
    return msize[a]


def subtree_models(entry):
    models, seen = set(), set()

    def node(a):
        if a >= 0x100000 or a in seen:
            return
        seen.add(a)
        n = lo[a:a + 10]
        if (n[0] & 3) == 0 or (n[0] & 0x300) == 0x300:
            return
        child, sib = n[7] & 0x7FFFFFF, n[8] & 0x1FFFFFF
        if ((n[0] & 7) != 6 or n[0] & 0x10000000) and sib and not (sib & 0x1000000):
            node(sib)
        if n[0] & 8:
            for k in range(4):   # all LOD levels belong to the entry
                e = lo[(child & 0xFFFFF) + k] & 0xFFFFFF
                models.add(e) if child & 0x1000000 else node(e)
        else:
            ptr(child)

    def ptr(p):
        a, t = p & 0xFFFFFF, (p >> 24) & 5
        if a == 0:
            return
        if t == 0:
            node(a)
        elif t == 1:
            models.add(a)
        elif t == 4:
            i = a
            while i < len(lo):
                if not (lo[i] & 0x1000000):
                    node(lo[i] & 0xFFFFFF)
                if lo[i] & 0x2000000:
                    break
                i += 1

    ptr(entry)
    return models


entry_models = {}
for _, _, es in frames:
    for e in es:
        if e not in entry_models:
            entry_models[e] = subtree_models(e)


def bytes_of(models):
    return sum(model_bytes(m) for m in models)


# models can be shared between entries: the cache unit below is the model
per_frame = [set().union(*(entry_models[e] for e in es)) if es else set() for _, _, es in frames]
ws = [bytes_of(s) for s in per_frame]
allm = set().union(*per_frame)
print(f"distinct entries {len(entry_models)}, distinct models {len(allm)}, "
      f"{bytes_of(allm) / 1048576:.2f} MB Real3D (~{bytes_of(allm) * PACK_RATIO / 1048576:.1f} MB converted)")
print(f"per-frame working set: median {sorted(ws)[len(ws) // 2] / 1048576:.2f} MB, max {max(ws) / 1048576:.2f} MB "
      f"Real3D (~{max(ws) * PACK_RATIO / 1048576:.1f} MB converted)")
for win in (1, 5, 30):
    n = int(win * FPS)
    best = 0
    for k in range(0, max(1, len(per_frame) - n), max(1, n // 4)):
        best = max(best, bytes_of(set().union(*per_frame[k:k + n])))
    print(f"  max data touched in any {win:2d} s window: {best / 1048576:.2f} MB Real3D")

# first-use arrival rate (an infinite cache)
seen, arrivals = set(), collections.Counter()
for k, s in enumerate(per_frame):
    new = s - seen
    seen |= new
    arrivals[int(k / FPS)] += bytes_of(new)
secs = sorted(arrivals)
print("first-use data per second after the first second: max %.0f KB, mean %.0f KB" % (
    max(arrivals[s] for s in secs[1:]) / 1024, sum(arrivals[s] for s in secs[1:]) / max(1, len(secs) - 1) / 1024))

print("LRU cache of converted data (model granularity): size -> loaded after warm-up, worst second")
for mb in (2, 3, 4, 6, 8, 10):
    cap = mb * 1048576 / PACK_RATIO     # in Real3D bytes
    cache, used = collections.OrderedDict(), 0
    loaded, persec = 0, collections.Counter()
    for k, s in enumerate(per_frame):
        for m in s:
            if m in cache:
                cache.move_to_end(m)
                continue
            b = model_bytes(m)
            cache[m] = b
            used += b
            if k > FPS:
                loaded += b
                persec[int(k / FPS)] += b
            while used > cap and len(cache) > 1:
                _, ob = cache.popitem(last=False)
                used -= ob
    worst = max(persec.values()) if persec else 0
    print(f"  {mb:2d} MB: {loaded * PACK_RATIO / 1048576:7.2f} MB loaded, worst second {worst * PACK_RATIO / 1024:7.0f} KB")

# ---------------------------------------------------------------- scenes and preload lists
# A scene is a run of frames without a cut: a cut is an empty frame or a frame sharing less than
# 30% of its models with the previous one. Each scene's preload list is the union of its models.
import json  # noqa: E402

scenes, cur, prev = [], None, None
for (fno, _, _), s in zip(frames, per_frame):
    cut = not s or (prev is not None and len(s & prev) < 0.3 * len(s | prev))
    if cut and cur:
        scenes.append(cur)
        cur = None
    if s:
        if cur is None:
            cur = dict(first=fno, last=fno, models=set())
        cur["last"] = fno
        cur["models"] |= s
    prev = s if s else None
if cur:
    scenes.append(cur)
print("scenes (cut = empty frame or <30% overlap):")
out = []
for sc in scenes:
    if sc["last"] - sc["first"] < 10:
        continue
    b = bytes_of(sc["models"])
    print(f"  frames {sc['first']:5d}-{sc['last']:5d} ({(sc['last'] - sc['first']) / FPS:5.1f} s): "
          f"{len(sc['models']):5d} models, {b * PACK_RATIO / 1048576:5.2f} MB converted")
    out.append(dict(first=sc["first"], last=sc["last"], bytes=int(b * PACK_RATIO),
                    models=sorted(sc["models"])))
json.dump(out, open("build/scenes.json", "w"))
print("preload lists -> build/scenes.json")
