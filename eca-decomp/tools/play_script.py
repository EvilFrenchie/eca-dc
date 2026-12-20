#!/usr/bin/env python3
"""ECA_INPUT script for coverage runs: coin and start, then repeated games with full accelerator
and a slow weave; start pressed regularly to get through briefings and the ambulance select, and
coins inserted again to continue.   python3 tools/play_script.py [frames]"""
import sys
n = int(sys.argv[1]) if len(sys.argv) > 1 else 12000
items = []
for g in range(400, n, 3000):          # a new credit and start every 3000 frames (continues)
    items += [f"{g}-{g + 8}:coin", f"{g + 60}-{g + 68}:start"]
for f in range(500, n, 90):            # start taps through briefings / selection screens
    items.append(f"{f}-{f + 4}:start")
for k, f in enumerate(range(600, n, 120)):   # weave
    items.append(f"{f}-{f + 119}:steer={70 if k % 2 else 186}")
items.append(f"600-{n}:accel=255")
for f in range(1000, n, 700):          # brake now and then
    items.append(f"{f}-{f + 30}:brake=255")
print(";".join(items))
