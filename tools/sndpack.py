#!/usr/bin/env python3
"""tools/sndpack.py: the Dreamcast build's sound, build/disc/data/eca.sndpack (docs/SOUND.md).

The game drives the Model 3 sound board with MIDI-like commands (A0 <group> <number>, A8 70 <rpm>);
the board's 68000 driver streams samples from 16 MB of ROM through the SCSP. Nothing of that can run
on the Dreamcast, so this tool plays every command on the real driver offline (tools/sndrender:
Supermodel's 68000 and SCSP, the player's own sound ROMs) and stores what it plays as AICA ADPCM:
music tracks with their loops, effects (one-shots and loops), the engine at a ladder of RPM levels.
The pack also holds the command table: what each command does (play, stop, exclusive channels), as
measured on the driver (docs/SOUND.md "The command protocol").

    make -C tools/sndrender all     # build/sndrender, build/adpcm (needs a built Supermodel tree)
    python3 tools/sndpack.py        # renders into build/snd/ (kept: later runs reuse them)

Needs numpy and scipy. Everything it writes is derived from the player's ROMs: build/ only, never
committed."""
import os, sys, struct, subprocess, wave, collections
import numpy as np
from scipy.signal import resample_poly, butter, lfilter, fftconvolve

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
GD = os.path.join(ROOT, 'gamedata')
W = os.path.join(ROOT, 'build', 'snd')
OUT = os.path.join(ROOT, 'build', 'disc', 'data', 'eca.sndpack')
SNDRENDER = os.path.join(ROOT, 'build', 'sndrender')
ADPCM = os.path.join(ROOT, 'build', 'adpcm')
SR = 44100                    # the board's output rate
FPS = 57.524                  # Model 3 frames (the game sends its commands frame by frame)

# ---- the command protocol (measured with sndrender: docs/SOUND.md) ----
# The game's start-up: the board's reset (FF), then the set-up the game sends before anything plays.
PREFIX = [(0, 0xFF)] + [(900, b) for m in ((0xA0, 0x00, 0x02), (0xA0, 0x12, 0x00), (0xA0, 0x14, 0x01),
                                           (0xA0, 0x14, 0x03), (0xA0, 0x11, 0x04), (0xA0, 0x12, 0x00)) for b in m]
# Starting one of these stops whichever other is playing (one channel of the driver). Loops (the
# first three) and one-shots alike; measured by playing each pair.
EXCLUSIVE = [
    [0x1400, 0x1402], [0x1500, 0x1502, 0x1504, 0x1506, 0x1508, 0x150A], [0x1D06, 0x1D08, 0x1D0A],
    [0x1700, 0x1701], [0x1800, 0x1801], [0x1A00, 0x1A01], [0x1A09, 0x1A0A, 0x1A0B], [0x1C0B, 0x1C0C, 0x1C0D, 0x1C0E],
    [0x1D00, 0x1D01, 0x1D02, 0x1D03, 0x1D04, 0x1D05], [0x1F06, 0x1F07],
    list(range(0x2900, 0x2906)), list(range(0x3000, 0x3020)),
]
# The effects the game was seen to use (the host runner's logs: attract, scripted play, the
# autopilot through all four stages to the ending). They stay in sound RAM; every other sound (and
# all voices, groups 20-3F) streams from the disc when asked for, a disc read later.
HOT = {0x1400, 0x1401, 0x1402, 0x1403, 0x1404, 0x1405, 0x1406, 0x1407, 0x1500, 0x1501, 0x1502, 0x1503, 0x1504,
       0x1505, 0x1506, 0x1507, 0x1508, 0x1509, 0x150A, 0x150B, 0x150C, 0x150D, 0x150E, 0x150F, 0x1510, 0x1511,
       0x1512, 0x1513, 0x1514, 0x1515, 0x1516, 0x1517, 0x151B, 0x1600, 0x1601, 0x1602, 0x1603, 0x1604, 0x1605,
       0x1606, 0x1609, 0x160A, 0x160C, 0x160D, 0x160E, 0x160F, 0x1700, 0x1701, 0x1703, 0x1800, 0x1801, 0x1901,
       0x1A00, 0x1A01, 0x1A02, 0x1A03, 0x1A04, 0x1A05, 0x1A06, 0x1A07, 0x1A08, 0x1A09, 0x1A0A, 0x1A0B, 0x1A0C,
       0x1A0D, 0x1B02, 0x1B06, 0x1B07, 0x1B0A, 0x1B0B, 0x1B0C, 0x1B0D, 0x1B0E, 0x1B0F, 0x1C05, 0x1C07, 0x1C08,
       0x1C09, 0x1C0A, 0x1C0B, 0x1C0C, 0x1C0D, 0x1C0E, 0x1C0F, 0x1C10, 0x1C11, 0x1C12, 0x1D00, 0x1D01, 0x1D02,
       0x1D03, 0x1D04, 0x1D05, 0x1D06, 0x1D07, 0x1D08, 0x1D09, 0x1D0C, 0x1D0D, 0x1D0E, 0x1E04, 0x1E05, 0x1E07,
       0x1E08, 0x1F00, 0x1F01, 0x1F03, 0x1F04, 0x1F05, 0x1F06, 0x1F07}
ENGINES = [0x1100, 0x1102]    # engine sounds; A8 70 <rpm 0-127> sets the revs, 11 04 stops
ENGINE_STOP = 0x1104
ENGINE_RPM = [0, 16, 32, 48, 64, 80, 96, 112, 127]   # rendered levels (the player crossfades and repitches)
# actions (dc/game/sound.c)
A_PLAY, A_STOP, A_MUSIC, A_MUSIC_STOP, A_MUSIC_FADE, A_ENGINE, A_ENGINE_STOP, A_STOP_FX = 1, 2, 3, 4, 5, 6, 7, 8
# clip flags
F_STEREO, F_STREAM, F_LOOP = 1, 2, 4
RES_MAX = 65534               # an AICA channel plays at most 65535 samples (16-bit loop end)
RES_BUDGET = int(os.environ.get('SNDPACK_RESIDENT_KB', '448')) * 1024   # sound RAM for the resident bank
# (what it does not take is the renderer's model cache: dc/game/render.c levels_init)
SECTOR = 2048

def log(*a):
    print(*a, flush=True)

# ---- rendering ----
def batch(lines, outdir, seconds, trace=None):
    """sndrender --batch: each (name, bytes) plays on a fresh copy of the board after PREFIX.
    Returns {name: (peak, length, tail)}; wavs go to outdir (None: statistics only)."""
    os.makedirs(W, exist_ok=True)
    pre = os.path.join(W, 'prefix.txt')
    with open(pre, 'w') as f:
        for fr, b in PREFIX: f.write(f"{fr} {b:02X}\n")
    lst = os.path.join(W, 'list.txt')
    with open(lst, 'w') as f:
        for name, seq in lines: f.write(f"{name} {seq}\n")
    env = dict(os.environ)
    if trace: env['SNDR_TRACE'] = trace
    else: env.pop('SNDR_TRACE', None)
    if outdir: os.makedirs(outdir, exist_ok=True)
    out = subprocess.run([SNDRENDER, GD, '--batch', pre, lst, outdir or '-', str(seconds)], env=env,
                         check=True, capture_output=True, text=True).stdout
    st = {}
    for l in out.splitlines():
        p = l.split()
        st[p[0]] = (float(p[2]), float(p[4]), float(p[6]))
    return st

def cmdseq(c):
    return f"A0 {c >> 8:02X} {c & 0xFF:02X}"

def load_wav(path):
    w = wave.open(path)
    return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2).astype(np.float64)

_hp = butter(2, 20 / (SR / 2), 'high')
def highpass(x):
    """no DC: silent slots of the driver leave constant offsets"""
    return lfilter(_hp[0], _hp[1], x, axis=0)

# ---- encoding ----
def adpcm(x, state=None):
    """int16 mono -> (AICA ADPCM bytes, end state)"""
    x = np.clip(np.round(x), -32768, 32767).astype('<i2')
    src, dst = os.path.join(W, 'enc.s16'), os.path.join(W, 'enc.bin')
    x.tofile(src)
    args = [ADPCM, src, dst] + ([str(state[0]), str(state[1])] if state else [])
    st = tuple(int(v) for v in subprocess.run(args, check=True, capture_output=True, text=True).stdout.split())
    return open(dst, 'rb').read(), st

def encode_loop(chans, ls):
    """channels (int16 arrays) of intro [0, ls) + loop body [ls, end): ADPCM per channel, with the
    body repeated until the decoder states at the copy boundaries repeat (s_j == s_k): the loop is
    then copies j+1..k, entered and left with the same state, so the jump from its end back to its
    start is exact whether or not the AICA restores the state at the loop start (mode 2 does, the
    stream mode 3 does not). All channels share one (j, k). Returns (per-channel bytes, loop start
    sample, total samples)."""
    assert ls % 8 == 0 and (len(chans[0]) - ls) % 8 == 0
    body = len(chans[0]) - ls
    per = []
    for x in chans:
        data, s = adpcm(x[:ls])
        states, copies = [s], []
        for k in range(32):
            b, s = adpcm(x[ls:], s)
            copies.append(b)
            states.append(s)
        per.append((data, states, copies))
    for k in range(1, 33):
        for j in range(k):
            if all(st[j] == st[k] for _, st, _ in per):
                outs = [d + b''.join(c[:k]) for d, _, c in per]
                encode_loop.copies = (j, k)
                return outs, ls + j * body, ls + k * body
    raise RuntimeError("ADPCM loop state did not repeat in 32 copies")

def pick_rate(m, loop_len=None):
    """the lowest of 11025/16000/22050 Hz that keeps 99.5% of the energy (energy above 0.9 x
    Nyquist under 0.5%); a loop longer than one AICA channel can hold at 22050 Hz may go lower"""
    X = np.abs(np.fft.rfft(m * np.hanning(len(m)))) ** 2
    f = np.fft.rfftfreq(len(m), 1 / SR)
    tot = X.sum() + 1e-9
    for r in (11025, 16000, 22050):
        if X[f > 0.45 * r].sum() / tot < 0.005: return r
    return 22050

def resample(x, rate):
    if rate == SR: return x
    from math import gcd
    g = gcd(rate, SR)
    return resample_poly(x, rate // g, SR // g, axis=0)

def mono_pan(x):
    """stereo -> mono and an AICA DIPAN: the louder side full, the other attenuated in 3 dB steps"""
    el, er = np.sqrt((x[:, 0] ** 2).mean()) + 1e-9, np.sqrt((x[:, 1] ** 2).mean()) + 1e-9
    db = 20 * np.log10(max(el, er) / min(el, er))
    steps = min(15, int(round(db / 3)))
    m = x[:, 0] if el > er else x[:, 1]   # the louder side as is: the pan attenuates the other
    if steps == 0: m = x.mean(axis=1); pan = 0
    else: pan = (0x10 | steps) if el > er else steps   # bit 4: the right side is attenuated
    return m, pan

def trim(m, thr=40):
    """one-shot: from the first sample above thr to the last (plus 20 ms faded out)"""
    a = np.nonzero(np.abs(m) > thr)[0]
    if not len(a): return m[:0]
    s, e = max(0, a[0] - 32), min(len(m), a[-1] + int(0.02 * SR))
    y = m[s:e].copy()
    n = min(len(y), int(0.01 * SR))
    y[len(y) - n:] *= np.linspace(1, 0, n)
    return y

def best_period(m, sr, pmin, pmax, t0, win):
    seg = m[int(t0 * sr):int((t0 + win) * sr + pmax * sr)]
    a = seg[:int(win * sr)]
    c = fftconvolve(seg, a[::-1], mode='valid')
    e = np.sqrt(fftconvolve(seg * seg, np.ones(len(a)), mode='valid')) * np.linalg.norm(a) + 1e-9
    r = c / e
    lo, hi = int(pmin * sr), min(len(r) - 1, int(pmax * sr))
    mx = r[lo:hi].max()
    # the shortest period that is as good (a periodic sound matches at every multiple too)
    pk = [i for i in range(lo + 1, hi - 1) if r[i] >= mx - 0.01 and r[i] >= r[i - 1] and r[i] >= r[i + 1]]
    L = pk[0] if pk else lo + int(np.argmax(r[lo:hi]))
    return L, r[L]

def crossfade_body(x, ls, le, n):
    """make x[le-n:le] flow into x[ls]: mix in x[ls-n:ls]"""
    y = x.copy()
    w = np.sin(np.linspace(0, np.pi / 2, n)) ** 2
    y[le - n:le] = x[le - n:le] * (1 - w[:, None] if x.ndim == 2 else 1 - w) + \
                   x[ls - n:ls] * (w[:, None] if x.ndim == 2 else w)
    return y[:le]

# ---- the pack ----
class Clip:
    def __init__(self, name, rate, chans, loop=None, stream=False, pan=0, vol=0):
        self.name, self.rate, self.pan, self.vol = name, rate, pan, vol
        self.stereo = len(chans) == 2
        self.stream = stream or self.stereo
        n = len(chans[0]) & ~7   # multiples of 8 samples: 4-byte aligned ADPCM (dc/game/sound.c)
        chans = [c[:n] for c in chans]
        if loop is not None:
            ls = loop & ~7
            self.data, self.loop, self.n = encode_loop(chans, ls)
        else:
            self.data = [adpcm(c)[0] for c in chans]
            self.loop, self.n = None, n
        if not self.stream and self.n > RES_MAX: self.stream = True
        self.off = 0

    def flags(self):
        return (F_STEREO if self.stereo else 0) | (F_STREAM if self.stream else 0) | (F_LOOP if self.loop is not None else 0)

    def blob(self):
        """stream data: mono contiguous; stereo interleaved per sector (2048 bytes L, 2048 R)"""
        if not self.stereo: return self.data[0]
        L, R = self.data
        n = (max(len(L), len(R)) + SECTOR - 1) // SECTOR * SECTOR
        L, R = L.ljust(n, b'\x80'), R.ljust(n, b'\x80')
        return b''.join(L[i:i + SECTOR] + R[i:i + SECTOR] for i in range(0, n, SECTOR))

def main():
    for t in (SNDRENDER, ADPCM):
        if not os.path.exists(t): sys.exit(f"sndpack: {t} missing (make -C tools/sndrender all)")
    os.makedirs(W, exist_ok=True)

    # 1. every command that makes a sound: groups 10-3F, numbers 00-7F, 6 s each
    enum = os.path.join(W, 'enum.txt')
    if not os.path.exists(enum):
        log("enumerating the commands (6144 x 6 s on the driver)")
        st = batch([(f"c{g:02X}{n:02X}", cmdseq(g << 8 | n)) for g in range(0x10, 0x40) for n in range(0x80)], None, 6)
        with open(enum, 'w') as f:
            for k, v in sorted(st.items()): f.write(f"{k} {v[0]} {v[1]} {v[2]}\n")
    valid = sorted(int(l.split()[0][1:], 16) for l in open(enum) if float(l.split()[1]) > 200 and float(l.split()[2]) > 0)
    music = [c for c in valid if c >> 8 == 0x10]
    fx = [c for c in valid if c >> 8 != 0x10]
    log(f"{len(valid)} commands make a sound: {len(music)} music, {len(fx)} effects")

    # 2. renders: effects 30 s, music 420 s (with the driver's trace for the loops), engine levels
    fxdir, musdir, engdir = (os.path.join(W, d) for d in ('fx', 'mus', 'eng'))
    todo = [c for c in fx if not os.path.exists(os.path.join(fxdir, f"c{c:04X}.wav"))]
    if todo:
        log(f"rendering {len(todo)} effects (30 s each)")
        batch([(f"c{c:04X}", cmdseq(c)) for c in todo], fxdir, 30)
    todo = [c for c in music if not os.path.exists(os.path.join(musdir, f"c{c:04X}.wav"))]
    if todo:
        log(f"rendering {len(todo)} music tracks (420 s each)")
        os.makedirs(musdir, exist_ok=True)
        batch([(f"c{c:04X}", cmdseq(c)) for c in todo], musdir, 420, trace=os.path.join(musdir, 't'))
    todo = [(e, r) for e in ENGINES for r in ENGINE_RPM if not os.path.exists(os.path.join(engdir, f"e{e:04X}_{r}.wav"))]
    if todo:
        log(f"rendering {len(todo)} engine levels")
        # the revs ramp to the level, as the game sends them, then hold
        lines = []
        for e, r in todo:
            ramp = ' '.join(f"A8 70 {v:02X} R2" for v in np.linspace(0, r, 12).astype(int))
            lines.append((f"e{e:04X}_{r}", f"{cmdseq(e)} R2 {ramp} A8 70 {r:02X}"))
        batch(lines, engdir, 6)

    clips, cmds = [], {}
    def add(c):
        clips.append(c)
        return len(clips) - 1

    # 3. music: loops from the driver's note sequence (sndpack_loop)
    for c in music:
        x = highpass(load_wav(os.path.join(musdir, f"c{c:04X}.wav")))
        D, st = seq_loop(os.path.join(musdir, f"t.c{c:04X}"))
        if D is None:   # a jingle: plays once
            a = np.nonzero(np.abs(x).max(axis=1) > 40)[0]
            x = x[:a[-1] + int(0.05 * SR)] if len(a) else x[:SR // 10]
            y = resample(x, 22050)
            idx = add(Clip(f"music {c:04X}", 22050, [y[:, 0], y[:, 1]]))
            log(f"  music {c:04X}: jingle {len(y) / 22050:.1f} s")
        else:
            P0 = D * SR / FPS
            ls = int(st * SR / FPS + 5 * SR)   # loop start: 5 s into the repeating part (notes ringing from before)
            m = x.mean(axis=1)
            # the period to the sample: waveforms 4 s from the loop start, searched +-2 frames
            a = m[ls:ls + 4 * SR]
            slack = int(2 * SR / FPS)
            b = m[ls + int(P0) - slack:ls + int(P0) + 4 * SR + slack]
            cc = fftconvolve(b, a[::-1], mode='valid')
            P = int(P0) - slack + int(np.argmax(cc))
            y = crossfade_body(x, ls, ls + P, int(0.05 * SR))
            y = resample(y, 22050)
            ls2 = int(round(ls * 22050 / SR)) & ~7
            body = (len(y) - ls2) & ~7
            y = y[:ls2 + body]
            idx = add(Clip(f"music {c:04X}", 22050, [y[:, 0], y[:, 1]], loop=ls2))
            log(f"  music {c:04X}: loop {P / SR:.2f} s from {ls / SR:.2f} s")
        cmds[c] = (A_MUSIC, 0, idx, 0)

    # 4. effects
    excl = {}
    for k, grp in enumerate(EXCLUSIVE):
        for c in grp: excl[c] = k + 1
    loops = []
    for c in fx:
        x = highpass(load_wav(os.path.join(fxdir, f"c{c:04X}.wav")))
        tail = np.sqrt((x[-2 * SR:] ** 2).mean())
        m, pan = mono_pan(x)
        if tail > 60:   # still playing after 30 s: a loop
            L, r = best_period(m, SR, 0.2, 14.0, 4.0, 2.0)
            if r < 0.8:   # no period: noise; a 1.5 s loop with a long crossfade
                L, n = int(1.5 * SR), int(0.3 * SR)
            else:
                n = int(0.02 * SR)
            # the loop starts as soon as the sound repeats (the attack before it is the intro)
            ls = int(4.0 * SR)
            for t in range(max(n, int(0.05 * SR)), int(4.0 * SR), int(0.05 * SR)):
                a, b = m[t:t + L], m[t + L:t + 2 * L]
                if np.dot(a, b) / (np.linalg.norm(a) * np.linalg.norm(b) + 1e-9) > (0.95 * r if r >= 0.8 else 0.0) and \
                   abs(np.linalg.norm(a) / (np.linalg.norm(b) + 1e-9) - 1) < 0.1:
                    ls = t; break
            rate = pick_rate(m[ls:ls + L])
            if L * rate / SR > RES_MAX and rate > 11025:
                rate = 11025 if L * 11025 / SR <= RES_MAX else rate
            a = np.nonzero(np.abs(m) > 40)[0]
            s0 = min(max(0, (a[0] if len(a) else 0) - 32), ls - n)
            y = crossfade_body(m[s0:], ls - s0, ls - s0 + L, n)
            y = resample(y, rate)
            ls2 = int(round((ls - s0) * rate / SR)) & ~7
            y = y[:ls2 + ((len(y) - ls2) & ~7)]
            idx = add(Clip(f"loop {c:04X}", rate, [y], loop=ls2, pan=pan, stream=c not in HOT))
            loops.append(c)
            cmds[c] = (A_PLAY, excl.get(c, 0), idx, 0)
            log(f"  loop {c:04X}: {L / SR:.2f} s (corr {r:.2f}) from {ls / SR:.2f} s, copies {encode_loop.copies}, at {rate} Hz, {sum(len(d) for d in clips[idx].data) // 1024} KB{' streamed' if clips[idx].stream else ''}")
        else:
            y = trim(m)
            if len(y) < 64: continue
            rate = pick_rate(y)
            y = resample(y, rate)
            idx = add(Clip(f"sfx {c:04X}", rate, [y], pan=pan, stream=c not in HOT))
            cmds[c] = (A_PLAY, excl.get(c, 0), idx, 0)
    for c in loops:   # the next number stops a loop (when it is not a sound of its own)
        if c + 1 not in cmds: cmds[c + 1] = (A_STOP, 0, cmds[c][2], 0)

    # 5. the engines: a loop per RPM level
    for e_i, e in enumerate(ENGINES):
        first = len(clips)
        for r in ENGINE_RPM:
            x = highpass(load_wav(os.path.join(engdir, f"e{e:04X}_{r}.wav")))
            m = x.mean(axis=1)[int(3 * SR):]
            L, cr = best_period(m, SR, 0.15, 0.6, 0.2, 0.5)
            n = int(0.01 * SR) if cr > 0.8 else int(0.08 * SR)
            if cr <= 0.8: L = int(0.4 * SR)
            ls = int(0.1 * SR)
            y = crossfade_body(m, ls, ls + L, n)[ls:]
            rate = pick_rate(y)
            y = resample(y, rate)
            y = y[:len(y) & ~7]
            add(Clip(f"engine {e:04X} rpm {r}", rate, [y], loop=0))
        cmds[e] = (A_ENGINE, e_i, first, len(ENGINE_RPM))
        log(f"  engine {e:04X}: {len(ENGINE_RPM)} levels, {sum(len(clips[i].data[0]) for i in range(first, len(clips))) // 1024} KB")
    cmds[ENGINE_STOP] = (A_ENGINE_STOP, 0, 0xFFFF, 0)
    cmds[0x0002] = (A_MUSIC_STOP, 0, 0xFFFF, 0)
    cmds[0x0300] = (A_MUSIC_FADE, 0, 0xFFFF, 0)   # 03 vv: one entry, the player reads vv from the message
    cmds[0x1200] = (A_STOP_FX, 0, 0xFFFF, 0)   # every effect and voice

    # the resident bank's budget: engines, then the loops the game uses, then its one-shots, shortest
    # first (the longer a sound, the less a disc read's delay before it shows); the rest stream
    def size(c): return sum(len(d) for d in c.data)
    order = [c for c in clips if not c.stream and c.name.startswith('engine')] + \
            [c for c in clips if not c.stream and c.name.startswith('loop')] + \
            sorted((c for c in clips if not c.stream and c.name.startswith('sfx')), key=size)
    used = 0
    for c in order:
        if used + size(c) > RES_BUDGET and not c.name.startswith('engine'): c.stream = True
        else: used += size(c) + (-size(c) % 32)
    write_pack(clips, cmds)

def seq_loop(trace, tol=1):
    """a music track's loop from the driver's trace: the smallest lag D (frames) such that, from
    some frame on, the key-ons (pitch and level) repeat D frames later, both ways (+-1 frame: the
    driver's timer is not the video frame). Returns (D, start frame) or (None, None): a jingle."""
    by = collections.defaultdict(set)
    for l in open(trace):
        p = l.split()
        if p[0] == 'ON': by[int(p[1])].add((int(p[9]), int(p[10]), int(p[11])))
    if sum(len(v) for v in by.values()) < 200: return None, None
    frames = sorted(by)
    f0, maxf = frames[0], frames[-1]
    def near(f): return set().union(*[by.get(f + k, set()) for k in range(-tol, tol + 1)])
    def ok(f, D): return by[f] <= near(f + D) and by.get(f + D, set()) <= near(f)
    for D in range(int(FPS * 4), maxf - f0 - int(FPS * 20)):
        tail = [f for f in frames if f < maxf - D - tol]
        chk = tail[-80:]
        if len(chk) < 20 or sum(ok(f, D) for f in chk) < len(chk): continue
        bad = [f for f in tail if not ok(f, D)]
        if len(bad) > 0.02 * len(tail) and bad[-1] > tail[len(tail) // 2]: continue
        # the loop starts after the intro's mismatches; a stray late one (a note cut by the end of
        # the render) does not move it
        bad = [f for f in bad if f <= tail[len(tail) // 2]]
        return D, ((bad[-1] + 1) if bad else f0) - f0
    return None, None

def write_pack(clips, cmds):
    """'ESP1' header, command table, clip table, the resident bank (loaded whole into sound RAM),
    then each streamed clip, sector-aligned. Little-endian. dc/game/sound.c reads it."""
    res = [c for c in clips if not c.stream]
    bank = b''
    for c in res:
        c.off = len(bank)
        bank += c.data[0]
        bank += b'\x80' * (-len(bank) % 32)
    keys = sorted(cmds)
    hdr_size = 32
    tab = b''.join(struct.pack('<HBBHH', k, *cmds[k]) for k in keys)
    clip_tab_off = hdr_size + len(tab)
    clip_size = 20
    bank_off = (clip_tab_off + clip_size * len(clips) + SECTOR - 1) // SECTOR * SECTOR
    pos = (bank_off + len(bank) + SECTOR - 1) // SECTOR * SECTOR
    blobs = []
    for c in clips:
        if c.stream:
            b = c.blob()
            c.off = pos
            blobs.append((pos, b))
            pos = (pos + len(b) + SECTOR - 1) // SECTOR * SECTOR
    ctab = b''.join(struct.pack('<IIIHBBBBH', c.off, c.n, 0xFFFFFFFF if c.loop is None else c.loop, c.rate,
                                c.flags(), c.vol, c.pan, 0, 0) for c in clips)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'wb') as f:
        f.write(struct.pack('<4sIIIIIII', b'ESP1', len(keys), len(clips), bank_off, len(bank), 0, 0, 0))
        f.write(tab)
        f.write(ctab)
        f.seek(bank_off); f.write(bank)
        for p, b in blobs:
            f.seek(p); f.write(b)
        f.truncate((f.tell() + SECTOR - 1) // SECTOR * SECTOR)   # whole sectors: reads never come up short
    st = [c for c in clips if c.stream]
    by = collections.Counter()
    for c in res: by[c.name.split()[0] + ' ' + c.name.split()[1][:2]] += len(c.data[0])
    log("  resident by kind and group (KB):", ' '.join(f"{k}:{v // 1024}" for k, v in sorted(by.items())))
    log(f"sndpack: {len(keys)} commands, {len(clips)} clips: {len(res)} resident ({len(bank) // 1024} KB in sound RAM), "
        f"{len(st)} streamed; {os.path.getsize(OUT) / 1048576:.1f} MB -> {OUT}")

if __name__ == '__main__':
    main()
