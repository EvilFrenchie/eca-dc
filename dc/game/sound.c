/* Sound: the game's sound-board commands played from the pre-rendered pack (tools/sndpack.py,
 * docs/SOUND.md) on the AICA's channels, driven from the SH-4 (no ARM program: all of sound RAM
 * stays ours).
 *
 * The game writes MIDI-like messages to the sound board's USART (rt.c): A0 <group> <number> plays,
 * stops or fades something, A8 70 <0-127> sets the engine's revs. The pack's command table says
 * what each one does. Short effects and loops live in sound RAM for good (the resident bank);
 * music, voices and long loops stream from the disc through ring buffers, refilled by a thread of
 * their own. The engine is a ladder of loops rendered at fixed revs: two channels crossfade between
 * the two levels around the revs and are repitched to them.
 *
 * Sound RAM (2 MB): 0-0x7FF the idle ARM loop KOS left there; the stream rings; the resident bank;
 * the rest is the renderer's model cache (render.c levels_init, from snd_ram_end()).
 * Channels: 0-1 left to KOS (CD audio), 2-3 music, 4-11 mono streams, 12-13 the engine, 14-63 effects.
 *
 * Costs the game thread a few G2 register writes per command; the disc reads and the refills run
 * on the sound thread. Main RAM: the tables (~15 KB) and one 16 KB read buffer. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "rt.h"

#ifndef SND_HOST   /* tools/sndtest/sndtest.c defines these against a simulated AICA */
#include <kos.h>
#include <dc/g2bus.h>
#include <dc/spu.h>
#define AICA_REG 0xA0700000u
static inline void hw_w(uint32_t r, uint32_t v) { g2_write_32(AICA_REG + r, v); }
static inline uint32_t hw_r(uint32_t r) { return g2_read_32(AICA_REG + r); }
static inline void hw_load(uint32_t dst, const void *src, uint32_t n) { spu_memload(dst, src, n); }
static inline void hw_fill(uint32_t dst, uint32_t w, uint32_t n) { spu_memset(dst, w, n); }
static inline uint64_t hw_now(void) { return timer_us_gettime64(); }
static file_t pack_file = -1;
volatile int g_snd_wants_disc;   /* the loader steps aside before its next read (render.c DISC_YIELD) */
static int hw_read(uint32_t off, void *dst, uint32_t n)
{
    extern volatile int g_game_wants_disc;   /* dc_main.c: the game is blocked on a ROM read */
    while (g_game_wants_disc) thd_sleep(1);
    g_snd_wants_disc = 1;
    int got = fs_seek(pack_file, (off_t)off, SEEK_SET) < 0 ? -1 : (int)fs_read(pack_file, dst, n);
    g_snd_wants_disc = 0;
    return got;
}
/* No lock: the game thread owns the effect and engine channels, the sound thread the streams (a
   refill holds the disc for a while, and the game must never wait for it). The game asks for
   streams through st[].want. */
static semaphore_t snd_wake = SEM_INITIALIZER(0);
#define WAKE() sem_signal(&snd_wake)
#endif

/* ---- the pack (tools/sndpack.py write_pack) ---- */
typedef struct { uint16_t key; uint8_t action, chan; uint16_t clip, arg; } __attribute__((packed)) cmd_t;
typedef struct { uint32_t off, n, loop; uint16_t rate; uint8_t flags, vol, pan, pad; uint16_t pad2; } __attribute__((packed)) clip_t;
enum { A_PLAY = 1, A_STOP, A_MUSIC, A_MUSIC_STOP, A_MUSIC_FADE, A_ENGINE, A_ENGINE_STOP, A_STOP_FX };
enum { F_STEREO = 1, F_STREAM = 2, F_LOOP = 4 };
static cmd_t *cmds;
static clip_t *clips;
static uint32_t ncmd, nclip;
static const uint8_t engine_rpm[] = { 0, 16, 32, 48, 64, 80, 96, 112, 127 };   /* sndpack.py ENGINE_RPM */
#define ENGINE_LEVELS 9
#define ENGINE_PITCH_C 72.0f   /* the driver's engine pitch goes ~ as (revs + 72) (docs/SOUND.md) */

/* ---- sound RAM ---- */
#define NSTREAM 9                  /* 0: music (stereo), 1-8: mono (8: the most a whole game needs at once) */
#define RING_MUSIC 28672u          /* bytes per channel: 57344 samples, 2.6 s (an AICA loop ends by 65535) */
#define RING_MONO 16384u           /* 32768 samples: 1.5 s at 22050 Hz (most streamed one-shots fit whole) */
#define RAM_RINGS 0x800u           /* music L, R, then the mono rings */
#define RAM_BANK (RAM_RINGS + 2 * RING_MUSIC + (NSTREAM - 1) * RING_MONO)
static uint32_t bank_bytes;
uint32_t snd_ram_end(void) { return bank_bytes ? (RAM_BANK + bank_bytes + 4095) & ~4095u : 0x10000; }

/* ---- AICA channels ---- */
#define CH_MUSIC 2
#define CH_STREAM 4                /* streams 1-8 use channels 4-11 */
#define CH_ENGINE 12
#define CH_FX 14
#define NCH 64
static uint32_t pitch_reg(uint32_t hz)   /* OCT/FNS: hz = 44100 x 2^oct x (1 + fns/1024) */
{
    int oct = 0;
    uint32_t base = 44100;
    while (hz < base && oct > -8) { base >>= 1; oct--; }
    while (hz >= base * 2 && oct < 7) { base <<= 1; oct++; }
    uint32_t fns = (uint32_t)(((uint64_t)hz << 10) / base) - 1024;
    return ((uint32_t)(oct & 0xF) << 11) | (fns & 0x3FF);
}
static void ch_off(int ch)
{
    hw_w(ch * 0x80, (hw_r(ch * 0x80) & ~0x4000u) | 0x8000u);
}
/* mode: 2 ADPCM (a loop restores the decoder state), 3 ADPCM stream; tl: attenuation (0.375 dB) */
static void ch_on(int ch, uint32_t addr, uint32_t lsa, uint32_t lea, int mode, int loop, uint32_t hz, int tl, int pan)
{
    uint32_t r = ch * 0x80;
    ch_off(ch);
    hw_w(r + 0x08, lsa & 0xFFFF);
    hw_w(r + 0x0C, lea & 0xFFFF);
    hw_w(r + 0x10, 0x1F);            /* attack: instant, no decay */
    hw_w(r + 0x14, 0x1C);            /* release: quick, no click */
    hw_w(r + 0x18, pitch_reg(hz));
    hw_w(r + 0x1C, 0);               /* no LFO */
    hw_w(r + 0x20, 0);
    hw_w(r + 0x24, 0xF00 | (pan & 0x1F));   /* direct send full, pan */
    hw_w(r + 0x28, (uint32_t)(tl & 0xFF) << 8 | 0x24);   /* level; filter off */
    hw_w(r + 0x04, addr & 0xFFFF);
    hw_w(r, 0xC000u | (loop ? 0x200u : 0) | (uint32_t)mode << 7 | (addr >> 16 & 0x7F));
}
static void ch_level(int ch, int tl)
{
    hw_w(ch * 0x80 + 0x28, (uint32_t)(tl & 0xFF) << 8 | 0x24);
}
static uint32_t ch_pos(int ch)   /* the sample the channel is playing */
{
    hw_w(0x280C, (uint32_t)ch << 8);
    return hw_r(0x2814) & 0xFFFF;
}
static int tl_of(float gain)   /* linear gain -> AICA attenuation */
{
    if (gain <= 0.0005f) return 255;
    int t = (int)(-20.0f * log10f(gain) / 0.375f + 0.5f);
    return t < 0 ? 0 : t > 255 ? 255 : t;
}

/* ---- effects on channels 14-63 (the game thread) ---- */
typedef struct { int16_t clip; uint8_t excl, loop; uint64_t end; } fxv_t;
static fxv_t fxv[NCH];
static void fx_stop(int ch)
{
    ch_off(ch);
    fxv[ch].clip = -1;
}
static void fx_play(int ci, int excl)
{
    const clip_t *c = &clips[ci];
    uint64_t now = hw_now();
    int best = -1;
    for (int ch = CH_FX; ch < NCH; ch++) {
        if (fxv[ch].clip == ci) {
            if (fxv[ch].loop) return;   /* a loop already playing: leave it */
            if (fxv[ch].end > now) { best = ch; break; }   /* a one-shot again: it restarts (as the driver) */
        }
        if (fxv[ch].clip < 0 || (!fxv[ch].loop && fxv[ch].end <= now)) { if (best < 0) best = ch; }
    }
    if (best < 0) {   /* all busy: the one-shot nearest its end */
        for (int ch = CH_FX; ch < NCH; ch++)
            if (!fxv[ch].loop && (best < 0 || fxv[ch].end < fxv[best].end)) best = ch;
        if (best < 0) return;
    }
    int loop = (c->flags & F_LOOP) != 0;
    ch_on(best, RAM_BANK + c->off, loop ? c->loop : 0, c->n, 2, loop, c->rate, c->vol, c->pan);
    fxv[best].clip = (int16_t)ci;
    fxv[best].excl = (uint8_t)excl;
    fxv[best].loop = (uint8_t)loop;
    fxv[best].end = now + (uint64_t)c->n * 1000000u / c->rate + 20000;
}

/* ---- streams (the sound thread fills them; the game thread asks) ---- */
typedef struct {
    volatile int16_t clip;      /* playing; -1 idle */
    volatile int16_t want;      /* asked to start (-1 none); -2: asked to stop */
    uint8_t excl, nch, play_half, started;
    uint32_t pos;               /* the next sample of the clip to load */
    uint64_t end;               /* a one-shot's end (0: loops) */
    float atten, fade;          /* fading out: dB down so far, dB per second (0: not fading) */
    uint8_t fading;             /* the sound thread has seen the fade (fade_t: its last step) */
    uint64_t fade_t;
} stream_t;
static stream_t st[NSTREAM];
static uint8_t rd_buf[16384] __attribute__((aligned(32)));

static uint32_t ring_bytes(int s) { return s == 0 ? RING_MUSIC : RING_MONO; }
static uint32_t ring_addr(int s, int c) { return s == 0 ? RAM_RINGS + c * RING_MUSIC : RAM_RINGS + 2 * RING_MUSIC + (uint32_t)(s - 1) * RING_MONO; }
static int ch_of(int s, int c) { return s == 0 ? CH_MUSIC + c : CH_STREAM + s - 1; }

/* load half a ring of every channel of stream s into ring half h, from the clip's position on (the
   loop wraps; past a one-shot's end, ADPCM silence). Stereo clips are stored a sector of L, a sector
   of R. All offsets are multiples of 4 (sndpack.py: lengths and loops are multiples of 8 samples). */
static void stream_fill(int s, int h)
{
    stream_t *t = &st[s];
    const clip_t *c = &clips[t->clip];
    uint32_t done = 0, nch = t->nch, n = c->n, half = ring_bytes(s) / 2;
    while (done < half) {
        if (t->pos >= n) {
            if (c->flags & F_LOOP) t->pos = c->loop;
            else {
                for (uint32_t k = 0; k < nch; k++) hw_fill(ring_addr(s, k) + h * half + done, 0x80808080u, half - done);
                return;
            }
        }
        uint32_t b = t->pos / 2, avail = (n - t->pos) / 2, want = half - done;
        if (want > avail) want = avail;
        uint32_t sec = b / 2048, within = b % 2048;
        uint32_t per = sizeof rd_buf / nch;                 /* bytes of one channel per read */
        if (want > per - within) want = per - within;
        uint32_t nsec = (within + want + 2047) / 2048;
        int got = hw_read(c->off + sec * 2048 * nch, rd_buf, nsec * 2048 * nch);
        if (got < (int)(nsec * 2048 * nch)) {   /* a failed read: silence for this half (the next refill tries again) */
            for (uint32_t k = 0; k < nch; k++) hw_fill(ring_addr(s, k) + h * half + done, 0x80808080u, half - done);
            return;
        }
        for (uint32_t k = 0; k < nch; k++) {   /* channel k's bytes [within, within + want) of the sectors read */
            uint32_t from = within, left = want, to = ring_addr(s, k) + h * half + done;
            while (left) {
                uint32_t j = from / 2048, o = from % 2048, m = 2048 - o;
                if (m > left) m = left;
                hw_load(to, rd_buf + (j * nch + k) * 2048 + o, m);
                to += m; from += m; left -= m;
            }
        }
        done += want;
        t->pos += want * 2;
    }
}
uint32_t g_snd_streams, g_snd_refills, g_snd_late, g_snd_refill_max_us;   /* status line (dc_main.c) */
static void stream_stop(int s)
{
    for (int k = 0; k < st[s].nch; k++) ch_off(ch_of(s, k));
    st[s].clip = -1;
}
static void stream_start(int s, int ci)
{
    stream_t *t = &st[s];
    const clip_t *c = &clips[ci];
    if (t->clip >= 0) stream_stop(s);
    t->clip = (int16_t)ci;
    g_snd_streams++;
    t->nch = (c->flags & F_STEREO) ? 2 : 1;
    t->pos = 0;
    stream_fill(s, 0);
    stream_fill(s, 1);
    t->play_half = 0;
    t->atten = 0;
    t->fade = 0;
    t->fading = 0;
    int tl = c->vol;
    for (int k = 0; k < t->nch; k++)   /* stereo: hard left and right */
        ch_on(ch_of(s, k), ring_addr(s, k), 0, ring_bytes(s) * 2, 3, 1, c->rate, tl, t->nch == 2 ? (k ? 0x0F : 0x1F) : c->pan);
    t->end = (c->flags & F_LOOP) ? 0 : hw_now() + (uint64_t)c->n * 1000000u / c->rate + 30000;
}
/* the sound thread's turn: starts, stops, refills, fades. Returns microseconds until it is needed. */
static uint32_t streams_service(void)
{
    uint32_t next = 50000;
    for (int s = 0; s < NSTREAM; s++) {
        stream_t *t = &st[s];
        int16_t w = t->want;
        if (w == -2) { t->want = -1; if (t->clip >= 0) stream_stop(s); }
        else if (w >= 0) { t->want = -1; stream_start(s, w); }
        if (t->clip < 0) continue;
        uint64_t now = hw_now();
        if (t->end && now >= t->end) { stream_stop(s); continue; }
        if (t->fade > 0) {
            if (!t->fading) { t->fading = 1; t->fade_t = now; }
            t->atten += t->fade * (float)(now - t->fade_t) * 1e-6f;
            t->fade_t = now;
            if (t->atten >= 60) { stream_stop(s); continue; }
            int tl = clips[t->clip].vol + (int)(t->atten / 0.375f);
            for (int k = 0; k < t->nch; k++) ch_level(ch_of(s, k), tl > 255 ? 255 : tl);
            next = 20000;
        }
        uint32_t h = ch_pos(ch_of(s, 0)) >= ring_bytes(s);   /* in samples: half the ring is ring_bytes */
        if (h != t->play_half) {   /* moved on: the half it left is free for what comes next */
            uint64_t t0 = hw_now();
            stream_fill(s, t->play_half);
            uint32_t us = (uint32_t)(hw_now() - t0);
            if (us > g_snd_refill_max_us) g_snd_refill_max_us = us;
            g_snd_refills++;
            /* late: the channel came back round to the half before it was filled (it replayed old data) */
            if ((ch_pos(ch_of(s, 0)) >= ring_bytes(s)) == t->play_half) g_snd_late++;
            t->play_half = (uint8_t)h;
        }
    }
    return next;
}

/* ---- the engine: channels 8 and 9 hold the two levels around the revs ---- */
static int eng_clip = -1, eng_rpm = -1, eng_lvl[2] = { -1, -1 };
static void engine_set(int rpm)
{
    if (eng_clip < 0) return;
    int k = 0;
    while (k < ENGINE_LEVELS - 2 && rpm > engine_rpm[k + 1]) k++;
    float w = (float)(rpm - engine_rpm[k]) / (float)(engine_rpm[k + 1] - engine_rpm[k]);
    if (w < 0) w = 0;
    if (w > 1) w = 1;
    for (int j = 0; j < 2; j++) {   /* level k on channel k & 1, level k + 1 on the other */
        int lvl = k + j, ch = CH_ENGINE + (lvl & 1);
        float g = j ? sqrtf(w) : sqrtf(1 - w);
        const clip_t *c = &clips[eng_clip + lvl];
        uint32_t hz = (uint32_t)(c->rate * (rpm + ENGINE_PITCH_C) / (engine_rpm[lvl] + ENGINE_PITCH_C));
        if (eng_lvl[lvl & 1] != lvl) {
            ch_on(ch, RAM_BANK + c->off, c->loop, c->n, 2, 1, hz, c->vol + tl_of(g), c->pan);
            eng_lvl[lvl & 1] = lvl;
        } else {
            hw_w(ch * 0x80 + 0x18, pitch_reg(hz));
            ch_level(ch, c->vol + tl_of(g));
        }
    }
}
static void engine_stop(void)
{
    ch_off(CH_ENGINE);
    ch_off(CH_ENGINE + 1);
    eng_lvl[0] = eng_lvl[1] = -1;
    eng_clip = -1;
}

/* ---- commands ---- */
static void stop_all(void)
{
    for (int ch = CH_FX; ch < NCH; ch++) if (fxv[ch].clip >= 0) fx_stop(ch);
    for (int s = 0; s < NSTREAM; s++) st[s].want = -2;
    engine_stop();
}
uint32_t g_snd_steals;   /* streams cut short for want of a free one */
static void stream_ask(int ci, int excl)
{
    int best = -1;
    for (int s = 1; s < NSTREAM; s++) {
        if (st[s].clip == ci && (clips[ci].flags & F_LOOP) && st[s].want != -2) return;   /* already looping */
        if (st[s].want == ci) return;
        if (excl && st[s].excl == excl) { best = s; break; }
        if (st[s].clip == ci && st[s].end > hw_now()) { best = s; break; }   /* a one-shot again: it restarts */
    }
    int replaced = best >= 0;   /* an exclusive channel's own stream: no loss */
    if (best < 0) {   /* a free one, else the one-shot nearest its end, else the oldest loop */
        uint64_t now = hw_now();
        for (int s = 1; s < NSTREAM && best < 0; s++)
            if (st[s].clip < 0 && st[s].want < 0) best = s;
        for (int s = 1; s < NSTREAM && best < 0; s++)
            if (st[s].end && st[s].end <= now) best = s;
        if (best < 0)
            for (int s = 1; s < NSTREAM; s++)
                if (best < 0 || (st[s].end && (!st[best].end || st[s].end < st[best].end))) best = s;
    }
    if (!replaced && st[best].clip >= 0 && (!st[best].end || st[best].end > hw_now())) g_snd_steals++;
    st[best].excl = (uint8_t)excl;
    st[best].want = (int16_t)ci;
}
static void command(uint16_t key)
{
    uint8_t arg = 0;
    if ((key >> 8) == 0x03) { arg = key & 0xFF; key = 0x0300; }   /* 03 vv: the fade's speed */
    uint32_t lo = 0, hi = ncmd;
    while (lo < hi) { uint32_t m = (lo + hi) / 2; if (cmds[m].key < key) lo = m + 1; else hi = m; }
    if (lo >= ncmd || cmds[lo].key != key) return;
    const cmd_t *c = &cmds[lo];
    switch (c->action) {
    case A_PLAY:
        if (c->chan) {   /* an exclusive channel: what plays on it stops */
            for (int ch = CH_FX; ch < NCH; ch++)
                if (fxv[ch].clip >= 0 && fxv[ch].excl == c->chan && fxv[ch].clip != c->clip) fx_stop(ch);
            for (int s = 1; s < NSTREAM; s++)
                if (st[s].excl == c->chan && st[s].clip >= 0 && st[s].clip != c->clip) st[s].want = -2;
        }
        if (clips[c->clip].flags & F_STREAM) stream_ask(c->clip, c->chan);
        else fx_play(c->clip, c->chan);
        break;
    case A_STOP:
        for (int ch = CH_FX; ch < NCH; ch++) if (fxv[ch].clip == c->clip) fx_stop(ch);
        for (int s = 1; s < NSTREAM; s++) if (st[s].clip == c->clip || st[s].want == c->clip) st[s].want = -2;
        break;
    case A_STOP_FX:   /* 12 00: every effect and voice (not the music or the engine) */
        for (int ch = CH_FX; ch < NCH; ch++) if (fxv[ch].clip >= 0) fx_stop(ch);
        for (int s = 1; s < NSTREAM; s++) if (st[s].clip >= 0 || st[s].want >= 0) st[s].want = -2;
        break;
    case A_MUSIC:
        st[0].want = (int16_t)c->clip;
        break;
    case A_MUSIC_STOP:   /* 00 02: ~35 dB a second (the driver's fades are linear in dB) */
        st[0].fade = 35.0f;
        break;
    case A_MUSIC_FADE: {     /* 03 50: ~12 dB a second, 03 7F ~8 (measured on the driver) */
        float rate = arg >= 0x50 ? 12.0f - (arg - 0x50) * (4.0f / 0x2F) : 12.0f * 0x50 / (arg + 1);
        if (rate > st[0].fade) st[0].fade = rate;
        break;
    }
    case A_ENGINE:   /* silent until the next revs (as the driver) */
        if (eng_clip != c->clip) { engine_stop(); eng_clip = c->clip; }
        break;
    case A_ENGINE_STOP:
        engine_stop();
        break;
    }
}

/* the MIDI port (rt.c): whole messages to command() */
static uint8_t msg[3];
static int msg_n;
uint32_t g_snd_cmds;
void rt_midi_byte(uint8_t b)
{
    if (!cmds) return;
    if (b & 0x80) { msg[0] = b; msg_n = 1; if (b == 0xFF) { stop_all(); WAKE(); msg_n = 0; } return; }
    if (!msg_n) return;
    msg[msg_n++] = b;
    if (msg_n < 3) return;
    msg_n = 1;   /* running status */
    g_snd_cmds++;
    if (msg[0] == 0xA0) command((uint16_t)(msg[1] << 8 | msg[2]));
    else if (msg[0] == 0xA8 && msg[1] == 0x70) { eng_rpm = msg[2]; engine_set(eng_rpm); }
    WAKE();
}

/* ---- start-up ---- */
static int pack_load(void)
{
    uint32_t h[8];
    if (hw_read(0, h, 32) != 32 || h[0] != 0x31505345u) return 0;   /* "ESP1" */
    ncmd = h[1]; nclip = h[2];
    uint32_t bank_off = h[3], bank = h[4];
    if (RAM_BANK + bank > 0x180000u) return 0;   /* leave the model cache at least 0.5 MB */
    cmds = malloc(ncmd * sizeof *cmds);
    clips = malloc(nclip * sizeof *clips);
    if (!cmds || !clips || hw_read(32, cmds, ncmd * sizeof *cmds) != (int)(ncmd * sizeof *cmds) ||
        hw_read(32 + ncmd * sizeof *cmds, clips, nclip * sizeof *clips) != (int)(nclip * sizeof *clips)) {
        free(cmds); free(clips); cmds = NULL; clips = NULL; return 0;
    }
    for (uint32_t o = 0; o < bank; o += sizeof rd_buf) {   /* the resident bank into sound RAM */
        uint32_t n = bank - o < sizeof rd_buf ? bank - o : sizeof rd_buf;
        if (hw_read(bank_off + o, rd_buf, (n + 2047) & ~2047u) < (int)n) { free(cmds); cmds = NULL; return 0; }
        hw_load(RAM_BANK + o, rd_buf, (n + 3) & ~3u);
    }
    bank_bytes = bank;
    return 1;
}
static void snd_reset_state(void)
{
    for (int ch = 0; ch < NCH; ch++) fxv[ch].clip = -1;
    for (int s = 0; s < NSTREAM; s++) { st[s].clip = -1; st[s].want = -1; }
}

#ifndef SND_HOST
static void *snd_thread(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t us = streams_service();
        sem_wait_timed(&snd_wake, (int)(us / 1000) + 1);
    }
    return NULL;
}
/* before render_start (the model cache takes the sound RAM after the bank) */
void snd_start(void)
{
    snd_reset_state();
    pack_file = fs_open("/cd/data/eca.sndpack", O_RDONLY);
    if (pack_file < 0 || !pack_load()) { dbglog(DBG_INFO, "sound: no /cd/data/eca.sndpack, silent\n"); return; }
    for (int ch = 2; ch < NCH; ch++) ch_off(ch);
    hw_w(0x2800, (hw_r(0x2800) & ~0xFu) | 0xF);   /* master volume (KOS leaves it at 0) */
    kthread_attr_t a = { .stack_size = 8 * 1024, .prio = PRIO_DEFAULT, .label = "sound" };
    thd_create_ex(&a, snd_thread, NULL);
    dbglog(DBG_INFO, "sound: %lu commands, %lu clips, %lu KB resident; model cache from %05lX\n", (unsigned long)ncmd,
           (unsigned long)nclip, (unsigned long)(bank_bytes / 1024), (unsigned long)snd_ram_end());
}
#endif
