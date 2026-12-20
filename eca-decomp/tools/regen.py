#!/usr/bin/env python3
"""Files in decomp/hand that are a tool's output plus a few hand edits are kept as the edits only:
decomp/regen/<kind>/<ADDR>.ed holds whole replacement lines at line numbers of the generated text
(nothing of the lines they replace) and a checksum of the result. The build regenerates the files
from the player's own ROM, so no machine-generated text of the game's code is kept here.

    kind      base text                                          result
    translit  the recompiled C of the function (translit.py)     decomp/hand/<ADDR>.final.c
    draft     Ghidra's draft, build/decomp/raw/<ADDR>.c           decomp/hand/<ADDR>.c
    conv      the converter's C, build/decomp/base/<ADDR>.c       decomp/hand/<ADDR>.final.c
              (decomp2c.py with DECOMP_NO_FINAL=decomp/regen/conv.txt DECOMP_OUT=build/decomp/base)

    python3 tools/regen.py apply <kind>     decomp/regen/<kind>/*.ed -> decomp/hand
    python3 tools/regen.py save <kind>      decomp/hand -> decomp/regen/<kind>/*.ed
    python3 tools/regen.py check <kind>     apply, comparing with decomp/hand (no writes)

save takes its files from: translit, the files marked "transliteration of the machine code"; draft,
every decomp/hand/<ADDR>.c; conv, the addresses in decomp/regen/conv.txt. translit needs build/gen
of an all-recompiled build (ppc2c.py with no build/decomp/use.txt): `make analyse` and `make gen`
run each kind where its base exists."""
import difflib
import glob
import hashlib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import translit  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
HAND = os.path.join(ROOT, "decomp", "hand")
REGEN = os.path.join(ROOT, "decomp", "regen")
GEN = os.path.join(ROOT, "build", "gen")
MARK = "transliteration of the machine code"
CONV_LIST = os.path.join(REGEN, "conv.txt")


def read(path):
    return open(path).read() if os.path.exists(path) else None


def base(kind, addr):
    if kind == "translit":
        return translit.generate(addr, GEN)
    if kind == "draft":
        return read(os.path.join(ROOT, "build", "decomp", "raw", f"{addr:08X}.c"))
    return read(os.path.join(ROOT, "build", "decomp", "base", f"{addr:08X}.c"))


def target(kind, addr):
    return os.path.join(HAND, f"{addr:08X}.c" if kind == "draft" else f"{addr:08X}.final.c")


def sources(kind):
    """the addresses save takes"""
    if kind == "conv":
        return sorted(int(x, 16) for x in (read(CONV_LIST) or "").split())
    out = []
    for path in sorted(glob.glob(os.path.join(HAND, "*.c"))):
        name = os.path.basename(path)
        if kind == "draft" and re.fullmatch(r"[0-9A-F]{8}\.c", name):
            out.append(int(name[:8], 16))
        if kind == "translit" and name.endswith(".final.c") and MARK in open(path).read().split("\n", 1)[0]:
            out.append(int(name[:8], 16))
    return out


def sha(text):
    return hashlib.sha256(text.encode()).hexdigest()


def make_ed(gen_text, final_text):
    a, b = gen_text.split("\n"), final_text.split("\n")
    out = [f"sha256 {sha(final_text)}"]
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if op == "equal":
            continue
        out.append(f"@ {i1} {i2} {j2 - j1}")   # generated lines i1..i2-1 become the next j2-j1 lines
        out += ["+" + l for l in b[j1:j2]]
    return "\n".join(out) + "\n"


def apply_ed(gen_text, ed_text):
    a = gen_text.split("\n")
    lines = ed_text.split("\n")
    want = lines[0].split()[1]
    res, pos, k = [], 0, 1
    while k < len(lines) and lines[k]:
        _, i1, i2, n = lines[k].split()
        i1, i2, n = int(i1), int(i2), int(n)
        res += a[pos:i1]
        res += [l[1:] for l in lines[k + 1:k + 1 + n]]
        pos, k = i2, k + 1 + n
    res += a[pos:]
    text = "\n".join(res)
    return text, sha(text) == want


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("apply", "save", "check") or \
            sys.argv[2] not in ("translit", "draft", "conv"):
        sys.exit(__doc__)
    mode, kind = sys.argv[1:]
    ed_dir = os.path.join(REGEN, kind)
    bad = n = 0
    if mode == "save":
        os.makedirs(ed_dir, exist_ok=True)
        keep = set()
        for addr in sources(kind):
            final, g = read(target(kind, addr)), base(kind, addr)
            if final is None or g is None:
                print(f"{addr:08X}: no {'file in decomp/hand' if final is None else 'base text'}"); bad += 1; continue
            ed = make_ed(g, final)
            if apply_ed(g, ed)[0] != final:
                print(f"{addr:08X}: does not round-trip"); bad += 1; continue
            open(os.path.join(ed_dir, f"{addr:08X}.ed"), "w").write(ed)
            keep.add(f"{addr:08X}.ed")
            n += 1
        for old in set(os.listdir(ed_dir)) - keep:
            os.remove(os.path.join(ed_dir, old))
        print(f"{n} {kind} files saved to decomp/regen/{kind}")
    else:
        for path in sorted(glob.glob(os.path.join(ed_dir, "*.ed"))):
            addr = int(os.path.basename(path)[:8], 16)
            g = base(kind, addr)
            if g is None:
                print(f"{addr:08X}: no base text"); bad += 1; continue
            text, ok = apply_ed(g, open(path).read())
            if not ok:
                print(f"{addr:08X}: the result differs from the expected one (another ROM set, or another "
                      f"version of capstone or Ghidra?)"); bad += 1; continue
            out = target(kind, addr)
            if mode == "check":
                if read(out) != text:
                    print(f"{addr:08X}: differs from decomp/hand"); bad += 1; continue
            else:
                open(out, "w").write(text)
            n += 1
        print(f"{n} {kind} files {'checked' if mode == 'check' else 'written to decomp/hand'}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
