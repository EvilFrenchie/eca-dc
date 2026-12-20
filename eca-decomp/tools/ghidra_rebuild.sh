#!/bin/bash
# tools/ghidra_rebuild.sh: rebuild the Ghidra project from scratch and re-export every draft.
#   1. import build/ram.bin with tools/ghidra/EcaSetup.java (memory map, r13, functions from
#      build/funcs.txt), analyse, add the volatile I/O blocks (EcaIoBlocks.java: after analysis, so
#      float constants are not taken for pointers into them; EcaIoPtrs.java checks), and export the
#      drafts as Ghidra infers them (kept as build/decomp/raw-pre/: the call sites sigfix judges by)
#   2. tools/sigfix.py --all --callsites build/decomp/raw-pre (plus decomp/sig-override.txt)
#   3. commit the signatures (EcaSigs.java) and export again: build/decomp/raw/ and meta/
#   4. a second sigfix round on the committed drafts (more hidden inputs show then), commit, export
# The previous project and drafts are kept as build/ghidra-prev, build/decomp/{raw,meta}-prev.
# Progress lines are timestamped (shown live in task panels). About 8 minutes on the Mac.
set -euo pipefail
cd "$(dirname "$0")/.."
G="${GHIDRA:?set GHIDRA to the Ghidra install folder (12.2 or newer)}/support/analyzeHeadless"
D=build/decomp
log() { echo "$(date +%H:%M:%S) $*"; }
count() { ls "$1" 2>/dev/null | wc -l | tr -d ' '; }
watch_export() {   # print the draft count every minute while Ghidra runs
    while sleep 60; do log "  ... $(count $D/raw) drafts"; done
}

log "saving the previous project and drafts"
rm -rf build/ghidra-prev $D/raw-prev $D/meta-prev $D/raw-pre $D/meta-pre
[ -d build/ghidra ] && mv build/ghidra build/ghidra-prev
[ -d $D/raw ] && mv $D/raw $D/raw-prev
[ -d $D/meta ] && mv $D/meta $D/meta-prev
mkdir -p build/ghidra

log "1. import, analysis and first export"
watch_export & W=$!
ECA_ROOT=$PWD $G build/ghidra eca -import build/ram.bin -processor "PowerPC:BE:32:default" \
    -loader BinaryLoader -loader-baseAddr 0 -scriptPath tools/ghidra -preScript EcaSetup.java -postScript EcaIoBlocks.java -postScript EcaIoPtrs.java -postScript EcaJumpTables.java \
    -postScript EcaExport.java > build/ghidra/rebuild.log 2>&1 || { kill $W; log "import failed (build/ghidra/rebuild.log)"; exit 1; }
kill $W 2>/dev/null || true
log "  $(count $D/raw) drafts"
cp -R $D/raw $D/raw-pre; cp -R $D/meta $D/meta-pre

log "2. signatures"
python3 tools/sigfix.py --all --callsites $D/raw-pre

log "3. commit the signatures and export again"
watch_export & W=$!
ECA_ROOT=$PWD $G build/ghidra eca -process ram.bin -noanalysis -scriptPath tools/ghidra \
    -postScript EcaSigs.java -postScript EcaExport.java > build/ghidra/sigs.log 2>&1 || { kill $W; log "commit failed (build/ghidra/sigs.log)"; exit 1; }
kill $W 2>/dev/null || true
# 4. a second round: committed signatures make the decompiler show more hidden inputs (0x79F34's
#    float arguments f1-f4 appeared only once r3-r7 were parameters), so judge the committed drafts again
hidden() { grep -lE "\bin_(r([3-9]|1[0-2])|f([1-9]|1[0-3]))\b" $D/raw/000*.c 2>/dev/null | wc -l | tr -d ' '; }
log "4. second round ($(hidden) drafts still read hidden argument registers)"
python3 tools/sigfix.py --all --callsites $D/raw-pre
watch_export & W=$!
ECA_ROOT=$PWD $G build/ghidra eca -process ram.bin -noanalysis -scriptPath tools/ghidra \
    -postScript EcaSigs.java -postScript EcaExport.java > build/ghidra/sigs2.log 2>&1 || { kill $W; log "second round failed (build/ghidra/sigs2.log)"; exit 1; }
kill $W 2>/dev/null || true
log "  $(hidden) drafts still read hidden argument registers"
log "done: $(count $D/raw) drafts; failed: $(grep -l 'decompile failed' $D/raw/*.c 2>/dev/null | wc -l | tr -d ' ')"
