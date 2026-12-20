#!/usr/bin/env python3
"""Transliterations (decomp/hand/*.final.c marked "transliteration of the machine code") are the
recompiled C of a function (tools/translit.py) plus a few hand edits. Rather than keep that
machine-code-level text, decomp/translit/<ADDR>.ed keeps only what was written by hand: whole
replacement lines at line numbers of the generated text (nothing of the lines they replace) and a
checksum of the result. The build regenerates the files from the player's own ROM:

    python3 tools/translit_build.py apply [GEN_DIR]   decomp/translit/*.ed -> decomp/hand/*.final.c
    python3 tools/translit_build.py save [GEN_DIR]    decomp/hand transliterations -> decomp/translit
    python3 tools/translit_build.py check [GEN_DIR]   apply, comparing with decomp/hand (no writes)

GEN_DIR: build/gen of an all-recompiled build (tools/ppc2c.py with no build/decomp/use.txt, as
`make analyse` runs it)."""
import difflib
import glob
import hashlib
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import translit  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
HAND = os.path.join(ROOT, "decomp", "hand")
ED = os.path.join(ROOT, "decomp", "translit")
MARK = "transliteration of the machine code"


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
    mode = sys.argv[1] if len(sys.argv) > 1 else "apply"
    gen = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "build", "gen")
    bad = 0
    if mode == "save":
        os.makedirs(ED, exist_ok=True)
        n = 0
        for path in sorted(glob.glob(os.path.join(HAND, "*.final.c"))):
            final = open(path).read()
            if MARK not in final.split("\n", 1)[0]:
                continue
            addr = int(os.path.basename(path)[:8], 16)
            g = translit.generate(addr, gen)
            if g is None:
                print(f"{addr:08X}: not in {gen}"); bad += 1; continue
            ed = make_ed(g, final)
            if apply_ed(g, ed)[0] != final:
                print(f"{addr:08X}: does not round-trip"); bad += 1; continue
            open(os.path.join(ED, f"{addr:08X}.ed"), "w").write(ed)
            n += 1
        print(f"{n} transliterations saved to decomp/translit")
    else:
        n = 0
        for path in sorted(glob.glob(os.path.join(ED, "*.ed"))):
            addr = int(os.path.basename(path)[:8], 16)
            g = translit.generate(addr, gen)
            if g is None:
                print(f"{addr:08X}: not in {gen} (is it an all-recompiled build/gen?)"); bad += 1; continue
            text, ok = apply_ed(g, open(path).read())
            if not ok:
                print(f"{addr:08X}: the result differs from the expected one (another ROM set, or "
                      f"another capstone version?)"); bad += 1; continue
            out = os.path.join(HAND, f"{addr:08X}.final.c")
            if mode == "check":
                if not os.path.exists(out) or open(out).read() != text:
                    print(f"{addr:08X}: differs from decomp/hand"); bad += 1; continue
            else:
                open(out, "w").write(text)
            n += 1
        print(f"{n} transliterations {'checked' if mode == 'check' else 'written to decomp/hand'}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
