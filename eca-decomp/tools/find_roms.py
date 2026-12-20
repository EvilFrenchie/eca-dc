#!/usr/bin/env python3
"""Find Emergency Call Ambulance's Model 3 ROM images in files extracted from the user's own
copy of the game, by CRC32 against the per-chip values of the arcade set (as Supermodel's
Config/Games.xml lists them for "eca").

A file can hold a ROM in several shapes; for each file this checks:
  - the whole file (a single chip image), as is and 16-bit byte-swapped;
  - the file as one of the arcade's regions, interleaved the way the board wires the chips:
    split into the region's chips (stride/chunk as in Games.xml), as is and byte-swapped;
  - fixed-size windows of the file (a container holding several images back to back).
    python3 tools/find_roms.py <file-or-dir> [...]
"""
import os
import sys
import zlib

# region: (stride, chunk, [(offset within region, size, crc, name)])
REGIONS = {
    "crom": (8, 2, [
        (0, 0x200000, 0x7F6426FC, "epr-22906.20"), (2, 0x200000, 0x9755DD8C, "epr-22905.19"),
        (4, 0x200000, 0x0FF828A8, "epr-22904.18"), (6, 0x200000, 0x53882217, "epr-22903.17")]),
    "banked_crom": (8, 2, [
        (0x0000000, 0x400000, 0xDD406330, "mpr-22873.4"), (0x0000002, 0x400000, 0x4FDE63A1, "mpr-22872.3"),
        (0x0000004, 0x400000, 0xCF5BB5B5, "mpr-22871.2"), (0x0000006, 0x400000, 0x52054043, "mpr-22870.1"),
        (0x1000000, 0x400000, 0xE53B8764, "mpr-22877.8"), (0x1000002, 0x400000, 0xA7561249, "mpr-22876.7"),
        (0x1000004, 0x400000, 0x1BB5C018, "mpr-22875.6"), (0x1000006, 0x400000, 0x5E990497, "mpr-22874.5"),
        (0x3000000, 0x400000, 0x3525B46D, "epr-22885.16"), (0x3000002, 0x400000, 0x254C3B63, "epr-22884.15"),
        (0x3000004, 0x400000, 0x86D90148, "epr-22883.14"), (0x3000006, 0x400000, 0xB161416F, "epr-22882.13")]),
    "vrom": (32, 2, [(2 * k, 0x400000, crc, name) for k, (name, crc) in enumerate([
        ("mpr-22854.26", 0x97A23D16), ("mpr-22855.27", 0x7249CDC9), ("mpr-22856.28", 0x9C0D1D1B),
        ("mpr-22857.29", 0x44E6CE2B), ("mpr-22858.30", 0x0AF40AAE), ("mpr-22859.31", 0xC64F0158),
        ("mpr-22860.32", 0x053AF14B), ("mpr-22861.33", 0xD26343DA), ("mpr-22862.34", 0x38347C14),
        ("mpr-22863.35", 0x28B558E6), ("mpr-22864.36", 0x31ED02F6), ("mpr-22865.37", 0x3E3A211A),
        ("mpr-22866.38", 0xA863A3C8), ("mpr-22867.39", 0x1CE6C7B2), ("mpr-22868.40", 0x2DB40CF8),
        ("mpr-22869.41", 0xC6D62634)])]),
    "sound_program": (1, 1, [(0, 0x80000, 0x374EC1C6, "epr-22886.21")]),
    "sound_samples": (1, 1, [
        (0x000000, 0x400000, 0x7D04A867, "mpr-22887.22"), (0x400000, 0x400000, 0x4F9BA45D, "mpr-22889.24"),
        (0x800000, 0x400000, 0x018FCF22, "mpr-22888.23"), (0xC00000, 0x400000, 0xB638BD7C, "mpr-22890.25")]),
    "driveboard_program": (1, 1, [(0, 0x10000, 0xC9FAC464, "epr-19338a.bin")]),
}
BY_CRC = {crc: (region, name, size) for region, (_s, _c, chips) in REGIONS.items() for _o, size, crc, name in chips}


def swap16(b: bytes) -> bytes:
    a = bytearray(b)
    a[0::2], a[1::2] = b[1::2], b[0::2]
    return bytes(a)


def chips_of_region(data: bytes, stride: int, chunk: int, chips):
    """Undo the board's interleave: each chip contributes `chunk` bytes every `stride` bytes,
    starting at its offset within its bank (offsets above the stride select a bank)."""
    out = []
    for off, size, crc, name in chips:
        bank, lane = off - off % stride, off % stride
        if stride == 1:
            piece = data[off:off + size]
        else:
            n = size // chunk
            region = data[bank:bank + n * stride]
            if len(region) < n * stride:
                out.append((name, crc, None))
                continue
            piece = b"".join(region[lane + k * stride:lane + k * stride + chunk] for k in range(n))
        out.append((name, crc, piece))
    return out


def check(path: str):
    data = open(path, "rb").read()
    hits = []
    for variant, d in (("", data), (" (byte-swapped)", swap16(data) if len(data) % 2 == 0 else None)):
        if d is None:
            continue
        crc = zlib.crc32(d)
        if crc in BY_CRC:
            region, name, _size = BY_CRC[crc]
            hits.append(f"whole file = {region} chip {name}{variant}")
        for region, (stride, chunk, chips) in REGIONS.items():
            total = max(o - o % stride + (s // chunk) * stride for o, s, _c, _n in chips) if stride > 1 \
                else max(o + s for o, s, _c, _n in chips)
            if len(d) < min(s for _o, s, _c, _n in chips) or len(d) > total * 2:
                continue
            got = chips_of_region(d, stride, chunk, chips)
            ok = [n for n, c, p in got if p is not None and zlib.crc32(p) == c]
            if ok:
                hits.append(f"as region {region}{variant}: {len(ok)}/{len(chips)} chips match ({', '.join(ok)})")
    # back-to-back chip images inside a bigger container
    if not hits and len(data) > 0x10000:
        sizes = sorted({s for _r, _n, s in BY_CRC.values()})
        for size in sizes:
            for start in range(0, len(data) - size + 1, 0x10000):
                c = zlib.crc32(data[start:start + size])
                if c in BY_CRC:
                    hits.append(f"at 0x{start:X}: {BY_CRC[c][0]} chip {BY_CRC[c][1]}")
    return hits


def main(args):
    files = []
    for a in args:
        if os.path.isdir(a):
            files += [os.path.join(dp, f) for dp, _d, fs in os.walk(a) for f in fs]
        else:
            files.append(a)
    found = 0
    for p in sorted(files):
        if os.path.getsize(p) < 0x10000:
            continue
        hits = check(p)
        for h in hits:
            print(f"{p}: {h}")
        found += bool(hits)
    print(f"{found} of {len(files)} files hold known ECA ROM data")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    main(sys.argv[1:])
