#!/bin/sh
# tools/make_assets.sh (make assets): the disc's data from gamedata/, on this machine. Everything it
# writes is derived from the player's ROMs: build/ only, never committed.
#
#   build/disc/data/models.pack, models.route   the models in the order a drive first shows them,
#                                               and where along each course they first appear: the
#                                               host runner records a whole game played by the
#                                               autopilot (dc/game/modelpack.c, ECA_ROUTEPACK)
#   build/eca.texpack (copied to build/disc/data) the textures that game and an attract loop draw
#                                               (ECA_TEXKEYS), converted by tools/texpack_add.py
#   build/disc/data/eca.sndpack                 the sound board's music and effects, rendered offline
#                                               (tools/sndrender: needs SUPERMODEL=<a Supermodel
#                                               source checkout>; without it the disc is silent)
#
# About 30 minutes, most of it the recording. Logs go to build/assets/.
set -eu
cd "$(dirname "$0")/.."
A=build/assets
D=build/disc/data
PY=${PYTHON:-python3}
log() { echo "$(date +%H:%M:%S) $*"; }

for f in crom banked_crom vrom sound_program sound_samples; do
    [ -f gamedata/$f.bin ] || { echo "gamedata/$f.bin missing: python3 eca-decomp/tools/build_regions.py <rom folder> gamedata"; exit 1; }
done
mkdir -p $A $D

log "host runner with the model-pack writer"
make assets-runner > $A/runner.log 2>&1 || { tail -20 $A/runner.log; exit 1; }

log "recording a whole game played by the autopilot: models, route, texture keys"
ECA_ROUTEPACK=1 ECA_TEXKEYS=$A/texkeys-game.log ECA_WARP=1 ECA_AUTOPILOT=1 ECA_AP_KEEPHP=1200 ECA_INPUT_VBLANK=1 \
    ECA_INPUT="$($PY eca-decomp/tools/coverage_scenarios.py autopilot 80000)" ECA_FRAMES=80000 \
    build/eca-host-assets gamedata > $A/record-game.log 2>&1 || { tail -20 $A/record-game.log; exit 1; }
grep "modelpack:\|routepack:" $A/record-game.log | tail -3

log "recording an attract loop: texture keys"
env -u ECA_INPUT ECA_TEXKEYS=$A/texkeys-attract.log ECA_FRAMES=10500 \
    build/eca-host-assets gamedata > $A/record-attract.log 2>&1 || { tail -20 $A/record-attract.log; exit 1; }

log "texture pack"
printf 'ETP1\000\000\000\000' > $A/empty.texpack
$PY tools/texpack_add.py --bcrom gamedata/banked_crom.bin $A/empty.texpack build/eca.texpack gamedata/vrom.bin \
    $A/texkeys-game.log $A/texkeys-attract.log
cp build/eca.texpack $D/eca.texpack

if [ -n "${SUPERMODEL:-}" ]; then
    log "sound pack"
    SM=$(cd "$SUPERMODEL" && pwd) || { echo "SUPERMODEL: no such folder"; exit 1; }
    make -C tools/sndrender all SUPERMODEL="$SM" > $A/sndrender.log 2>&1 || { tail -20 $A/sndrender.log; exit 1; }
    $PY tools/sndpack.py
else
    log "SUPERMODEL not set: no sound pack (the disc will be silent)"
fi
log "done: $(ls $D | tr '\n' ' ')"
