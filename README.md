# Emergency Call Ambulance for Dreamcast

A native Sega Dreamcast port of Sega's 1999 Model 3 arcade game *Emergency Call Ambulance*,
whose own Dreamcast version was never released. The arcade's PowerPC program is recompiled and
decompiled to C and runs natively on the Dreamcast's SH-4 with
[KallistiOS](https://github.com/KallistiOS/KallistiOS). The Real3D scenes are drawn on the
PowerVR, the TileGen 2D layers are composed on top, and the sound board's music and effects
play on the AICA.

## Changes for Dreamcast

* **Controls:** analog stick = steering wheel, R trigger = accelerator, L trigger = brake,
  A = siren, B = view change, D-pad up / down = shift up / down, Y = coin, Start = start.
* **Models and textures** are converted to Dreamcast formats when you build, and streamed from
  the disc along the route as you drive.
* **Graphics:** 640x480, drawn by the PowerVR.

**No game data is included.** You need your own dump of the arcade ROM set (Model 3 Step 2.1,
set `eca`). The build checks every chip image against the set's CRC32s, then assembles five
files, which should match:

| file | size | MD5 |
|---|---|---|
| `crom.bin` | 8 MiB | `4660a7d9e486af5b1be2a117c4cfe6fc` |
| `banked_crom.bin` | 64 MiB | `42d8ec7532a6999f8da44e26307a8fac` |
| `vrom.bin` | 64 MiB | `a3b114b81cc8cff6476c83ca716c015f` |
| `sound_program.bin` | 512 KiB | `7ba0c9c606b9d17d1b06c2d4bd0cd4d1` |
| `sound_samples.bin` | 16 MiB | `280753bee777e49af10b238580b52ec0` |

## Requirements

* [KallistiOS](https://github.com/KallistiOS/KallistiOS) 2.2 or newer with its `sh-elf`
  toolchain, under `/opt/toolchains/dc`, and [SH4ZAM](https://github.com/gyrovorbis/sh4zam)
  from kos-ports
* [Ghidra](https://github.com/NationalSecurityAgency/ghidra) 12.2 and a Java 25 JDK, for the
  one-time analysis of the game's program (the build checks what it regenerates from Ghidra's
  output, so another version may be refused)
* `make`, `clang` and a C++17 compiler for the host tools
* Python 3 with `numpy`, `scipy`, `capstone` and `pycparser`
* [mkdcdisc](https://gitlab.com/simulant/mkdcdisc), for `.cdi` disc images
* For sound: a checkout of [Supermodel](https://github.com/trzy/Supermodel)'s source, whose sound
  board emulation renders the music and effects once at build time (it need not be built)

## Building

1. Get the code:

   ```bash
   git clone https://github.com/EvilFrenchie/eca-dc.git
   cd eca-dc
   ```

2. Put the ROM set's chip images (the `epr-` and `mpr-` files) in a folder, unzipped, and build
   the game's data from them. `find_roms.py` identifies chips by CRC32 if yours are named
   differently.

   ```bash
   python3 eca-decomp/tools/find_roms.py roms/
   python3 eca-decomp/tools/build_regions.py roms/ gamedata
   ```

3. Analyse the program once (about 10 minutes), generate the game code, build the disc's data
   (about 30 minutes: the build plays a whole game on your computer to learn the order the
   models and textures are needed in) and build the disc:

   ```bash
   export GHIDRA=/path/to/ghidra_12.2_PUBLIC
   make setup
   make analyse
   make gen
   make assets SUPERMODEL=/path/to/Supermodel   # a source checkout; without it the disc is silent
   source /opt/toolchains/dc/kos/environ.sh
   make cdi
   ```

4. Burn `build/eca-dc.cdi` to a CD-R, or open it in an emulator.

## Options

| variable | default | effect |
|---|---|---|
| `FASTTIER` | on | faster projection and character-mesh math (SH4ZAM); `FASTTIER=` for the exact math |
| `MVICTIM` | on | keeps models evicted from RAM in spare sound RAM; `MVICTIM=` turns it off |
| `SKIPDRAW` | on | skips draw-only work on frames that are not drawn; `SKIPDRAW=` turns it off |

## Layout

* `dc/game/`: the Dreamcast platform (boot and pacing, the Real3D and TileGen renderer, sound)
* `eca-decomp/`: the game: the decompiled and recompiled program, the runtime for the Model 3
  hardware it uses, a host runner and the code generators
* `tools/`: the asset converters and the disc layout

## Credits

* [Supermodel](https://github.com/trzy/Supermodel) and [MAME](https://github.com/mamedev/mame),
  whose documentation of the Model 3 hardware this port relies on; the 315-5881 decryption is
  Andreas Naive, Olivier Galibert and David Haywood's, from MAME (BSD-3-Clause).
* [KallistiOS](https://github.com/KallistiOS/KallistiOS) and
  [SH4ZAM](https://github.com/gyrovorbis/sh4zam), for their ongoing support of the Dreamcast
  community.

## License

MIT (`LICENSE`), except `tools/sndrender/` (GPLv3, as it is built against Supermodel's sound
emulation) and `eca-decomp/runtime/hw_crypto.c` (BSD-3-Clause, from MAME).

*Emergency Call Ambulance* and *Dreamcast* are trademarks of Sega. This project is not
affiliated with or endorsed by Sega, and contains no Sega game data.
