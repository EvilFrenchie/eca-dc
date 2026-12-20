#!/usr/bin/env python3
"""Rebuild Emergency Call Ambulance's Model 3 memory regions from the individual chip images
(the "eca" set: epr-/mpr- files), verifying every chip by CRC32 first.

Output, one file per region in <outdir> (gitignored: never commit these), each laid out the way
the PowerPC sees it (big-endian, as Supermodel maps it):
    crom.bin (8 MB program), banked_crom.bin (bank-switched data), vrom.bin (Real3D models),
    sound_program.bin (68000), sound_samples.bin
Interleave per Games.xml: chips contribute `chunk` bytes every `stride` bytes; byte_swap regions
swap each 16-bit chunk.
    python3 tools/build_regions.py <chip-dir> [outdir=gamedata]
"""
import os
import sys
import zlib

sys.path.insert(0, os.path.dirname(__file__))
from find_roms import REGIONS  # noqa: E402

BYTE_SWAP = {"crom": True, "banked_crom": True, "vrom": False, "sound_program": True, "sound_samples": True,
             "driveboard_program": False}


def build(chipdir: str, region: str) -> bytes:
    stride, chunk, chips = REGIONS[region]
    total = max((o - o % stride) + (s // chunk) * stride if stride > 1 else o + s for o, s, _c, _n in chips)
    out = bytearray(total)
    for off, size, crc, name in chips:
        data = open(os.path.join(chipdir, name), "rb").read()
        if len(data) != size or zlib.crc32(data) != crc:
            raise SystemExit(f"{name}: wrong size or CRC32 (expected {size:#x}, {crc:08X})")
        if BYTE_SWAP[region]:
            sw = bytearray(data)
            sw[0::2], sw[1::2] = data[1::2], data[0::2]
            data = bytes(sw)
        if stride == 1:
            out[off:off + size] = data
            continue
        bank, lane = off - off % stride, off % stride
        n = size // chunk
        for k in range(n):
            dst = bank + lane + k * stride
            out[dst:dst + chunk] = data[k * chunk:(k + 1) * chunk]
    return bytes(out)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    chipdir = os.path.expanduser(sys.argv[1])
    outdir = sys.argv[2] if len(sys.argv) > 2 else "gamedata"
    os.makedirs(outdir, exist_ok=True)
    for region in ("crom", "banked_crom", "vrom", "sound_program", "sound_samples"):
        data = build(chipdir, region)
        path = os.path.join(outdir, region + ".bin")
        open(path, "wb").write(data)
        print(f"{path}: {len(data):#x} bytes")


if __name__ == "__main__":
    main()
