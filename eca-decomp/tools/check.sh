#!/bin/bash
# tools/check.sh: the project's regression check, headless and deterministic (no emulator, no
# screen). Run from the repository root with the player's own ROMs in gamedata/ (never committed):
#
#     tools/check.sh            # frame tests and long runs (~5-10 minutes)
#     tools/check.sh --quick    # frame tests only
#
# A port builds on this (eca-dc's tools/check.sh: then the Dreamcast image). ECA_HOT_LIST=<file> passes
# a port's hot-function list to the generators (tools/ppc2c.py); ECA_PYTHON=<python> picks the Python
# with capstone and pycparser (default: .venv/bin/python, else python3).
#
# 1. Builds the all-recompiled host runner (the reference) and the hybrid one (decompiled C from
#    decomp/verified-run.txt, native replacements) and compares their Real3D culling/polygon RAM and
#    2D layers byte for byte at attract frames 1200, 2400, 3900 and scripted play frame 6000.
# 2. Long runs: the attract to frame 20000 (exact, and with the Dreamcast's fast math, MATHLIB_FAST:
#    sh4zam's portable versions) and play to 8100 must complete (catches crashes on paths the frame
#    tests do not reach: the hybrid once crashed at attract frame ~6600).
# Prints PASS/FAIL per item; exit status 1 if anything failed. Work files: build/check/.
set -u
cd "$(dirname "$0")/.."
QUICK=0; [ "${1:-}" = "--quick" ] && QUICK=1
ROOT=$PWD; C=$ROOT/build/check; mkdir -p $C
PY=python3; [ -x .venv/bin/python ] && PY=.venv/bin/python          # ppc2c (its dependencies)
[ -n "${ECA_PYTHON:-}" ] && PY=$ECA_PYTHON
PYC=python3; $PYC -c "import pycparser" 2>/dev/null || PYC=$PY        # decomp2c needs pycparser
$PYC -c "import pycparser" 2>/dev/null || { echo "check: no Python with pycparser (pip install pycparser)" >&2; exit 2; }
KOSPORTS=${KOSPORTS:-$HOME/dreamcast/toolchain/kos-ports/include}
fail=0
say() { printf '%-44s %s\n' "$1" "$2"; [ "$2" = PASS ] || [ "${2#SKIP}" != "$2" ] || fail=1; }
die() { echo "check: $*" >&2; exit 2; }
[ -f gamedata/crom.bin ] || die "gamedata/ is missing (the player's own ROM files)"

gen() {   # gen <use list|none> [env...]: regenerate build/gen
    # ECA_DIRECT_CALLS=1: direct C calls between the decompiled functions in use (tools/dcall_list.sh)
    if [ -n "${ECA_DIRECT_CALLS:-}" ] && [ "$1" != none ]; then
        tools/dcall_list.sh "$1" > build/decomp/dcall.txt
        DECOMP_DCALL=build/decomp/dcall.txt $PYC tools/decomp2c.py > $C/decomp2c.log 2>&1 || die "decomp2c failed ($C/decomp2c.log)"
    else
        DECOMP_BRIDGE_ONLY=1 $PYC tools/decomp2c.py > $C/decomp2c.log 2>&1 || die "decomp2c failed ($C/decomp2c.log)"
    fi
    if [ "$1" = none ]; then python3 tools/decomp_use.py none > /dev/null
    else python3 tools/decomp_use.py file "$1" > /dev/null; fi
    $PY tools/ppc2c.py > $C/ppc2c.log 2>&1 || die "ppc2c failed ($C/ppc2c.log)"
}
host() {   # host <output name> [EXTRA flags]: build the host runner
    make -f host/Makefile.host -j8 EXTRA="${2:-}" > $C/make-$1.log 2>&1 || die "host build failed ($C/make-$1.log)"
    cp build/eca-host build/$1
}
dump() {   # dump <binary> <attract|play> <frame> <prefix>
    if [ "$2" = play ]; then
        ECA_INPUT="$(python3 tools/play_script.py $(( $3 + 200 )))" ECA_BENCH=$(( $3 - 200 )) ECA_DUMP_FRAME=$3 \
            ECA_DUMP_PREFIX=$4 timeout 600 build/$1 gamedata > $4.log 2>&1
    else
        env -u ECA_INPUT ECA_BENCH=$(( $3 - 200 )) ECA_DUMP_FRAME=$3 ECA_DUMP_PREFIX=$4 \
            timeout 600 build/$1 gamedata > $4.log 2>&1
    fi
}
same() { local k; for k in cullhi poly 2d0 2d1; do cmp -s $1.$k $2.$k || return 1; done; }

echo "== building (reference and hybrid host runners)"
gen none;                       host eca-ref
gen decomp/verified-run.txt;    host eca-hybrid
[ $QUICK = 1 ] || host eca-fastmath "-DMATHLIB_FAST -I$KOSPORTS"

echo "== frame tests (byte-identical to the all-recompiled build)"
for t in attract:1200 attract:2400 attract:3900 play:6000; do
    m=${t%:*}; f=${t#*:}
    dump eca-ref $m $f $C/ref-$m-$f
    dump eca-hybrid $m $f $C/hy-$m-$f
    if ! grep -q dumped $C/hy-$m-$f.log; then say "frame test $m $f" "FAIL (no frame: see $C/hy-$m-$f.log)"
    elif same $C/ref-$m-$f $C/hy-$m-$f; then say "frame test $m $f" PASS
    else say "frame test $m $f" "FAIL (differs)"; fi
done

if [ $QUICK = 0 ]; then
    echo "== long runs (exact and with the fast math)"
    env -u ECA_INPUT ECA_BENCH=20000 timeout 300 build/eca-hybrid gamedata > $C/long-attract-exact.log 2>&1
    grep -q "trigger #20100" $C/long-attract-exact.log && say "long run attract 20000 (exact)" PASS || say "long run attract 20000 (exact)" "FAIL ($C/long-attract-exact.log)"
    env -u ECA_INPUT ECA_BENCH=20000 timeout 300 build/eca-fastmath gamedata > $C/long-attract.log 2>&1
    grep -q "trigger #20100" $C/long-attract.log && say "long run attract 20000 (fast math)" PASS || say "long run attract 20000 (fast math)" "FAIL ($C/long-attract.log)"
    ECA_INPUT="$(python3 tools/play_script.py 8200)" ECA_BENCH=8000 timeout 600 build/eca-fastmath gamedata > $C/long-play.log 2>&1
    grep -q "trigger #8100" $C/long-play.log && say "long run play 8100" PASS || say "long run play 8100" "FAIL ($C/long-play.log)"
fi

[ $fail = 0 ] && echo "check: all passed" || echo "check: FAILED"
exit $fail
