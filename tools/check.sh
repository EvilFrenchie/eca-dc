#!/bin/bash
# tools/check.sh: eca-dc's regression check, headless (no emulator, no screen). Run from the
# repository root after make setup, with the player's own ROMs in gamedata/ (never committed):
#
#     tools/check.sh            # everything (~5-10 minutes)
#     tools/check.sh --quick    # frame tests and the Dreamcast image
#
# 1. The decompilation's own check (eca-decomp/tools/check.sh: frame tests byte-identical to the
#    all-recompiled build; long runs unless --quick), with this port's hot list (dc/game/hot.txt),
#    which leaves the hybrid game code in eca-decomp/build/gen.
# 2. Builds the Dreamcast image from it (if the KallistiOS toolchain is installed) and checks its size.
# Prints PASS/FAIL per item; exit status 1 if anything failed. Work files: build/check/.
set -u
cd "$(dirname "$0")/.."
ROOT=$PWD; C=$ROOT/build/check; mkdir -p $C
D=$ROOT/eca-decomp
[ -f $D/tools/check.sh ] || { echo "check: no eca-decomp submodule (make setup)" >&2; exit 2; }
[ -e $D/gamedata ] || { echo "check: eca-decomp/gamedata is missing (make setup links ../gamedata)" >&2; exit 2; }
fail=0
say() { printf '%-44s %s\n' "$1" "$2"; [ "$2" = PASS ] || [ "${2#SKIP}" != "$2" ] || fail=1; }

ECA_DIRECT_CALLS=${ECA_DIRECT_CALLS-1} ECA_HOT_LIST=$ROOT/dc/game/hot.txt $D/tools/check.sh "$@" || fail=1

echo "== Dreamcast build"
if [ -f "$HOME/dreamcast/toolchain/kos/environ.sh" ]; then
    ( set +u; source "$HOME/dreamcast/toolchain/kos/environ.sh" > /dev/null 2>&1
      export PATH=/opt/homebrew/bin:$PATH
      cd "$ROOT" && rm -rf build/dc-obj && gmake -f dc/game/Makefile.dc -j10 build/eca-dc.elf > $C/make-dc.log 2>&1 ) \
      && sz=$(set +u; source "$HOME/dreamcast/toolchain/kos/environ.sh" > /dev/null 2>&1; sh-elf-size "$ROOT/build/eca-dc.elf" | tail -1 | awk '{print $1 + $2 + $3}') \
      && { [ "$sz" -lt 7000000 ] && say "Dreamcast image ($sz bytes)" PASS || say "Dreamcast image ($sz bytes)" "FAIL (over 7 MB)"; } \
      || say "Dreamcast build" "FAIL ($C/make-dc.log)"
else
    say "Dreamcast build" "SKIP (no KallistiOS toolchain)"
fi

[ $fail = 0 ] && echo "check (eca-dc): all passed" || echo "check (eca-dc): FAILED"
exit $fail
