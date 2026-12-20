#!/usr/bin/env python3
"""Start a hand-written transliteration of a function from its recompiled C (kernel assembly with
no C structure to recover: its own register conventions, CR tests, computed returns).

    python3 tools/translit.py ADDR [GEN_DIR] > decomp/hand-next/ADDR.final.c

GEN_DIR: a build/gen of an all-recompiled build (default build/gen). The result is the function's
statements as they are (labels, gotos, the unwind dispatch), wrapped as d_ADDR + its bridge, with a
header to fill in: what the function does and its register conventions. Check it like any hand
file (frame tests; the shadow test where callers go through the switch)."""
import glob
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def generate(addr, gen):
    """The transliteration's starting text (a string), or None if the function is not in gen."""
    name = f"{addr:08X}"
    body = None
    for path in sorted(glob.glob(os.path.join(gen, "ppc_*.c"))):
        text = open(path).read()
        m = re.search(rf"^void (?:r_)?f_{name}\(cpu_t \*c\)\n\{{\n(.*?)^\}}\n", text, re.S | re.M)
        if m and "/* " in m.group(1):
            body = m.group(1)
            break
    if body is None:
        return None
    lines = [l for l in body.split("\n") if not l.strip().startswith("TRACE_ENTER")]
    out = [f"/* hand-written (transliteration of the machine code): 0x{addr:X} TODO: what it does, its",
           "   register conventions and why it stays at this level. */",
           '#include "decomp_rt.h"', "",
           f"void d_{name}(void)", "{", "    cpu_t *c = g_cpu;"]
    out += [l for l in lines if l.strip()]
    out += ["}", "", f"void DECOMP_BRIDGE(f_{name})(cpu_t *c)", "{",
            f"    TRACE_ENTER(c, 0x{addr:X}u);", f"    d_{name}();", "}", ""]
    return "\n".join(out) + "\n"


def main():
    addr = int(sys.argv[1], 16)
    gen = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "build", "gen")
    text = generate(addr, gen)
    if text is None:
        sys.exit(f"f_{addr:08X} not found in {gen}")
    sys.stdout.write(text)


if __name__ == "__main__":
    main()
