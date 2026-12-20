#!/usr/bin/env python3
"""Coverage scenarios: ECA_INPUT scripts that start a game and leave a part of it unscripted.
   python3 tools/coverage_scenarios.py <name> [frames]   (idle left right selectleft buttons continue test service autopilot)
   run test with ECA_INPUT_VBLANK=1 (test screens draw no Real3D frames, which time scripts otherwise)
   autopilot: coin and start only, timed in vblanks; run with ECA_AUTOPILOT=1 ECA_INPUT_VBLANK=1, which
   drives (host/host_main.c; docs/DECOMP.md "Autopilot"). New credits every 3000 vblanks start new games;
   ECA_AP_KEEPHP=1200 as well gets each game to the ending (about 72,000 vblanks)."""
import sys
name = sys.argv[1]
n = int(sys.argv[2]) if len(sys.argv) > 2 else 15000
it = []
def credit(at):   # coin, then start
    it.extend([f"{at}-{at + 8}:coin", f"{at + 60}-{at + 68}:start"])
def taps(lo, hi, every=90, what="start"):
    it.extend(f"{f}-{f + 4}:{what}" for f in range(lo, hi, every))
if name == "idle":          # start, get through the briefings, then never drive: time over, game over, attract
    credit(400); taps(500, 3000)
elif name in ("left", "right"):   # the other ambulance choices / hard steering into walls
    credit(400); taps(500, n)
    it.append(f"500-{n}:steer={20 if name == 'left' else 236}")
    it.append(f"600-{n}:accel=255")
elif name == "selectleft":  # steer at the selection screens only, then drive straight
    credit(400)
    for f in range(500, 3000, 180):
        it.extend([f"{f}-{f + 40}:steer=20", f"{f + 60}-{f + 64}:start"])
    taps(3000, n); it.append(f"3000-{n}:accel=255")
elif name == "buttons":     # siren and view during play
    credit(400); taps(500, n); it.append(f"600-{n}:accel=200")
    taps(700, n, 150, "siren"); taps(760, n, 400, "view")
    it.extend(f"{f}-{f + 119}:steer={90 if (f // 120) % 2 else 166}" for f in range(600, n, 120))
elif name == "continue":    # play to game over, then continue with new credits
    for g in range(400, n, 2000):
        credit(g)
    taps(500, n); it.append(f"600-{n}:accel=255")
elif name == "test":        # test mode: test held briefly, service steps through items, test enters them
    it.append("300-310:test")
    taps(400, n, 40, "service"); taps(600, n, 500, "test")
elif name == "service":     # the service button (service credit) during attract and play
    taps(300, 3000, 200, "service"); credit(3200); taps(3300, n)
    it.append(f"3400-{n}:accel=255")
elif name == "autopilot":   # vblanks (about 2 per Real3D frame): starts get through briefings and results
    for g in range(800, n, 3000):
        it.append(f"{g}-{g + 16}:coin")
    it.extend(f"{f}-{f + 8}:start" for f in range(920, n, 180))
else:
    sys.exit(__doc__)
print(";".join(it))
