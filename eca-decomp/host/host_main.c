/* Host (macOS/Linux) runner for the recompiled game: loads gamedata/, boots, logs. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <sys/time.h>
#include <time.h>
#include <math.h>
#include "rt.h"
#include "hw.h"

/* Extensions: a port links more code into this runner with host/Makefile.host EXT_SRCS=<files>
   (which defines ECA_HOST_EXT): eca-dc's model-pack writer. host_ext_frame runs at every Real3D
   frame (after the inputs and the autopilot), host_ext_exit when a run ends by ECA_FRAMES or
   ECA_BENCH. */
#ifdef ECA_HOST_EXT
void host_ext_frame(uint32_t frame);
void host_ext_exit(void);
#else
static void host_ext_frame(uint32_t frame) { (void)frame; }
static void host_ext_exit(void) {}
#endif

static uint64_t t0;
uint64_t rt_time_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000000u + tv.tv_usec - t0;
}
void rt_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[%7.3f] ", rt_time_us() / 1e6);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}
void rt_diag(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[%7.3f] ", rt_time_us() / 1e6);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}
void rt_fatal(cpu_t *c, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "FATAL: ");
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "  lr=%08X ctr=%08X cr=%08X r1=%08X r3=%08X r4=%08X\n", c->lr, c->ctr, c->cr, c->r[1], c->r[3], c->r[4]);
    exit(1);
}
static uint64_t next_frame_us;
static uint32_t frames;
static void script_inputs(uint32_t frame);
static int script_by_vblank(void);
void rt_poll_frame(void)
{
    uint64_t now = rt_time_us();
    static int bench = -1;
    if (bench < 0) bench = getenv("ECA_BENCH") != NULL;
    if (bench) {
        /* benchmark: no waiting; vblank as soon as the game reaches its frame sync (or after
           70 ms elsewhere), so the run measures the game's own CPU cost per frame */
        extern volatile uint32_t g_where;
        static uint64_t last;
        if (!AT_FRAME_SYNC(g_where) && now - last < 70000)
            return;
        last = now;
        next_frame_us = 0;
    } else if (now < next_frame_us)
        return;
    static long period = 0;
    static int warp = -1;
    if (!period) period = getenv("ECA_FRAME_US") ? atol(getenv("ECA_FRAME_US")) : 17384;   /* 57.524 Hz */
    if (warp < 0) warp = getenv("ECA_WARP") != NULL;
    {
        extern volatile uint32_t g_where;   /* the Dreamcast pacing: vblank at the frame sync */
        if (warp && !AT_FRAME_SYNC(g_where) && now < next_frame_us + 3 * (uint64_t)period)
            return;
    }
    next_frame_us = now + (uint64_t)period;
    frames++;
    if (script_by_vblank())
        script_inputs(frames);
    rt_frame_flip();
    rt_irq_assert(0x0D);
    rt_irq_assert(0x02);
    if (frames % 60 == 0) {
        extern volatile uint32_t g_where;
        rt_log("frame %u (last loop at %08X)\n", frames, g_where);
    }
    if (getenv("ECA_FRAMES") && frames >= (uint32_t)atoi(getenv("ECA_FRAMES"))) {
        rt_log("stopping after %u frames\n", frames);
        host_ext_exit();
        if (getenv("ECA_PAGESTATS")) {
            extern uint8_t g_pg_crom[128], g_pg_bank[16 * 128];
            int ram = 0, crom = 0, bank = 0, lo = 0, hi = 0, poly = 0;
            for (int p = 0; p < 128; p++) {   /* RAM pages holding any non-zero word */
                const uint32_t *w = (const uint32_t *)(g_ram + p * 65536);
                for (int k = 0; k < 16384; k++) if (w[k]) { ram++; break; }
            }
            for (int p = 0; p < 128; p++) crom += g_pg_crom[p];
            for (int p = 0; p < 2048; p++) bank += g_pg_bank[p];
            for (int p = 0; p < 64; p++) { const uint32_t *w = r3d_page(0, p); for (int k = 0; k < 16384; k++) if (w[k]) { lo++; break; } }
            for (int p = 0; p < 16; p++) { const uint32_t *w = r3d_page(1, p); for (int k = 0; k < 16384; k++) if (w[k]) { hi++; break; } }
            for (int p = 0; p < 64; p++) { const uint32_t *w = r3d_page(2, p); for (int k = 0; k < 16384; k++) if (w[k]) { poly++; break; } }
            rt_log("64 KB pages in use: RAM %d (%.1f MB), fixed CROM read %d, banked CROM read %d, cull lo %d, cull hi %d, poly %d\n",
                   ram, ram / 16.0, crom, bank, lo, hi, poly);
            for (int b = 0; b < 16; b++) {
                int n = 0;
                for (int p = 0; p < 128; p++) n += g_pg_bank[b * 128 + p];
                if (n) rt_log("  bank %2d: %3d pages read\n", b, n);
            }
        }
        if (getenv("ECA_DUMP_RAM")) {   /* big-endian words, like the Supermodel trace dump */
            FILE *f = fopen(getenv("ECA_DUMP_RAM"), "wb");
            for (uint32_t a = 0; f && a < 0x800000; a += 4) {
                uint32_t w = __builtin_bswap32(*(uint32_t *)(g_ram + a));
                fwrite(&w, 4, 1, f);
            }
            if (f) fclose(f);
        }
        exit(0);
    }
}
uint8_t rt_rtc_digit(unsigned reg)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    switch (reg & 0xF) {
    case 0: return t->tm_sec % 10;
    case 1: return t->tm_sec / 10;
    case 2: return t->tm_min % 10;
    case 3: return t->tm_min / 10;
    case 4: return t->tm_hour % 10;
    case 5: return t->tm_hour / 10;
    case 6: return t->tm_mday % 10;
    case 7: return t->tm_mday / 10;
    case 8: return (t->tm_mon + 1) % 10;
    case 9: return (t->tm_mon + 1) / 10;
    case 10: return t->tm_year % 10;
    case 11: return (t->tm_year % 100) / 10;
    case 12: return t->tm_wday & 7;
    default: return 0;
    }
}
static void dump_words(const char *prefix, const char *ext, const uint32_t *w, size_t n, int native_ram)
{
    char path[512];
    snprintf(path, sizeof path, "%s%s", prefix, ext);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    for (size_t i = 0; i < n; i++) {
        uint32_t v = __builtin_bswap32(w[i]);   /* big-endian words, like the Supermodel trace dumps */
        fwrite(&v, 4, 1, f);
    }
    fclose(f);
    (void)native_ram;
}
void rt_midi_byte(uint8_t b)
{
    static FILE *f;
    static int opened;
    if (!opened) { opened = 1; if (getenv("ECA_MIDI_LOG")) f = fopen(getenv("ECA_MIDI_LOG"), "wb"); }
    if (f) fputc(b, f);
    static FILE *t;   /* ECA_MIDI_TXT: one line per byte, "<frame> <hex>" (tools/sndlog.py reads it) */
    static int topened;
    if (!topened) { topened = 1; if (getenv("ECA_MIDI_TXT")) t = fopen(getenv("ECA_MIDI_TXT"), "w"); }
    if (t) { fprintf(t, "%u %02X\n", frames, b); if (frames % 64 == 0) fflush(t); }
}
#ifdef DECOMP_SWITCH
/* switch builds: ECA_SWITCH_USE=<file of hex addresses> picks the decompiled versions */
extern const uint32_t g_switch_addr[];
extern const unsigned g_switch_count;
extern unsigned char g_switch_use[];
__attribute__((constructor)) static void switch_init(void)
{
    const char *p = getenv("ECA_SWITCH_USE");
    FILE *f = p ? fopen(p, "r") : NULL;
    unsigned a, n = 0;
    while (f && fscanf(f, "%x", &a) == 1)
        for (unsigned k = 0; k < g_switch_count; k++)
            if (g_switch_addr[k] == a) { g_switch_use[k] = 1; n++; break; }
    if (f) fclose(f);
    if (p) fprintf(stderr, "switch: %u decompiled functions in use\n", n);
    p = getenv("ECA_SWITCH_SHADOW");
    f = p ? fopen(p, "r") : NULL;
    n = 0;
    while (f && fscanf(f, "%x", &a) == 1)
        for (unsigned k = 0; k < g_switch_count; k++)
            if (g_switch_addr[k] == a && !g_switch_use[k]) { g_switch_use[k] = 2; n++; break; }
    if (f) fclose(f);
    if (p) fprintf(stderr, "switch: %u functions under differential test\n", n);
}

/* ECA_SWITCH_SHADOW=<file>: each listed function runs decompiled, then (from the same saved RAM
   and registers) recompiled; the recompiled result is kept. Differences in RAM (outside the dead
   stack below the entry r1), the stack pointer, the callee-saved registers and r3/f1 are reported
   ("SHADOW addr call# what"). A function stops being tested after its first difference or 30
   calls. Interrupts are held while it runs; hardware writes happen twice (good enough here). */
extern int g_irq_hold;
uint64_t g_irq_hold_until;
void *g_shadow_jmp;
static jmp_buf shadow_jb;
void shadow_abort(void) { longjmp(shadow_jb, 1); }
uint64_t host_wall_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + ts.tv_nsec / 1000;
}
void switch_shadow(unsigned k, cpu_t *c, void (*dec)(cpu_t *), void (*rec)(cpu_t *))
{
    /* The recompiled version runs (the real run: its result is kept, and calls inside it are
       tested too). If it touched hardware, took an interrupt or made a non-local return, this
       call is not compared. Otherwise the decompiled version runs from the saved state with
       interrupts held (abandoned after 20 ms), is compared, and the real result is put back. */
    extern unsigned g_mmio_n;
    extern uint32_t g_irq_delivered;
    enum { LEVELS = 6 };
    static int in_dec, level;
    static unsigned calls[8192], skips[8192];
    static uint8_t *save[LEVELS], *after[LEVELS];
    static unsigned max_calls;
    if (!max_calls) max_calls = getenv("ECA_SHADOW_CALLS") ? (unsigned)atoi(getenv("ECA_SHADOW_CALLS")) : 30;
    if (in_dec || g_unwind || calls[k] >= max_calls || level >= LEVELS) { rec(c); return; }
    int L = level++;
    if (!save[L]) { save[L] = malloc(8 << 20); after[L] = malloc(8 << 20); }
    cpu_t c0 = *c, cr;
    memcpy(save[L], g_ram, 8 << 20);
    unsigned m0 = g_mmio_n;
    uint32_t i0 = g_irq_delivered;
    rec(c);
    level--;
    /* ECA_SHADOW_HW=1: compare calls that touch hardware too (their hardware accesses happen twice;
       good enough to find RAM differences). ECA_SHADOW_CALLS=N: test up to N calls per function. */
    static int hw_ok = -1;
    if (hw_ok < 0) hw_ok = getenv("ECA_SHADOW_HW") != NULL;
    if (hw_ok) m0 = g_mmio_n;
    if (g_mmio_n != m0 || g_unwind || g_irq_delivered != i0) {
        if (g_mmio_n != m0 || g_unwind) {
            if (!calls[k])
                fprintf(stderr, "SHADOW %08X untested (%s)\n", g_switch_addr[k], g_unwind ? "non-local return" : "hardware");
            calls[k] = 0x7FFFFFFFu;
        } else if (++skips[k] > 200)
            calls[k] = 0x7FFFFFFFu;   /* always interrupted (long-running): give up */
        return;
    }
    calls[k]++;
    cr = *c;
    memcpy(after[L], g_ram, 8 << 20);
    memcpy(g_ram, save[L], 8 << 20);
    *c = c0;
    volatile int aborted = 0;
    g_irq_hold = 1;
    g_irq_hold_until = host_wall_us() + 20000;
    in_dec = 1;
    if (setjmp(shadow_jb) == 0) {
        g_shadow_jmp = &shadow_jb;
        dec(c);
    } else
        aborted = 1;
    g_shadow_jmp = NULL;
    in_dec = 0;
    g_irq_hold = 0;
    int bad_run = aborted || g_unwind || (g_mmio_n != m0 && !hw_ok);
    cpu_t cd = *c;
    char what[512] = "";
    int w = 0, nd = 0;
    uint32_t sp = c0.r[1], lo = sp > 0x10000 ? sp - 0x10000 : 0;
    for (uint32_t a = 0; a < (8u << 20) && nd < 3; a += 4) {
        if (a >= lo && a < sp + 8) continue;   /* dead stack, back chain and the LR save word */
        if (memcmp(after[L] + a, g_ram + a, 4)) {
            w += snprintf(what + w, sizeof what - w, "ram %06X(sp%+d) dec %08X rec %08X; ", a, (int)(a - sp),
                          *(uint32_t *)(g_ram + a), *(uint32_t *)(after[L] + a));
            nd++;
        }
    }
    memcpy(g_ram, after[L], 8 << 20);   /* the real result stands */
    *c = cr;
    g_unwind = 0;
    if (bad_run) w += snprintf(what + w, sizeof what - w, aborted ? "decompiled run hung (waited for an interrupt); " : "decompiled run unwound/touched hardware; ");
    if (cd.r[1] != cr.r[1]) w += snprintf(what + w, sizeof what - w, "r1 %08X/%08X; ", cd.r[1], cr.r[1]);
    for (int r = 13; r < 32 && w < 400; r++)
        if (cd.r[r] != cr.r[r]) { w += snprintf(what + w, sizeof what - w, "r%d %08X/%08X; ", r, cd.r[r], cr.r[r]); break; }
    for (int r = 14; r < 32 && w < 400; r++)
        if (memcmp(&cd.f[r], &cr.f[r], sizeof cr.f[r])) { w += snprintf(what + w, sizeof what - w, "f%d; ", r); break; }
    static int vol = -1;   /* ECA_SHADOW_VOLATILE=1: also the volatile registers (hand-written assembly-style
                              functions must leave them as the original: callers may read them) */
    if (vol < 0) vol = getenv("ECA_SHADOW_VOLATILE") != NULL;
    if (vol) {
        for (int r = 0; r <= 12 && w < 400; r++)
            if (r != 1 && r != 3 && cd.r[r] != cr.r[r]) w += snprintf(what + w, sizeof what - w, "r%d %08X/%08X; ", r, cd.r[r], cr.r[r]);
        for (int r = 0; r <= 13 && w < 400; r++)
            if (r != 1 && memcmp(&cd.f[r], &cr.f[r], sizeof cr.f[r])) w += snprintf(what + w, sizeof what - w, "f%d; ", r);
        if (cd.ctr != cr.ctr && w < 400) w += snprintf(what + w, sizeof what - w, "ctr %08X/%08X; ", cd.ctr, cr.ctr);
        if (cd.cr != cr.cr && w < 400) w += snprintf(what + w, sizeof what - w, "cr %08X/%08X; ", cd.cr, cr.cr);
        if (cd.ca != cr.ca && w < 400) w += snprintf(what + w, sizeof what - w, "ca %u/%u; ", cd.ca, cr.ca);
    }
    int ret = cd.r[3] != cr.r[3], fret = memcmp(&cd.f[1], &cr.f[1], sizeof cr.f[1]) != 0;
    if (w || ret || fret) {
        fprintf(stderr, "SHADOW %08X call %u %s%s%s\n", g_switch_addr[k], calls[k], what,
                ret ? "r3 differs " : "", fret ? "f1 differs " : "");
        if (w) calls[k] = 0x7FFFFFFFu;   /* report once */
    } else if (calls[k] == 1)
        fprintf(stderr, "SHADOW %08X matches\n", g_switch_addr[k]);
}
/* ECA_SWITCH_COV=<file>: which converted functions ran (address and call count), written at exit */
extern uint32_t g_switch_hits[];
__attribute__((destructor)) static void switch_cov(void)
{
    const char *p = getenv("ECA_SWITCH_COV");
    FILE *f = p ? fopen(p, "w") : NULL;
    for (unsigned k = 0; f && k < g_switch_count; k++)
        if (g_switch_hits[k]) fprintf(f, "%08X %u\n", g_switch_addr[k], g_switch_hits[k]);
    if (f) fclose(f);
}
#endif

/* ECA_INPUT scripts count Real3D frames; ECA_INPUT_VBLANK=1 counts vblanks instead (test mode and
   other 2D screens draw no Real3D frames, so a Real3D-timed script would stand still there) */
static int script_by_vblank(void)
{
    static int v = -1;
    if (v < 0) v = getenv("ECA_INPUT_VBLANK") != NULL;
    return v;
}
#include "autopilot.h"   /* the driving bot (shared with the Dreamcast build) */
static void script_inputs(uint32_t frame)
{
    static const char *script = (const char *)1;
    if (script == (const char *)1) script = getenv("ECA_INPUT");
    if (script) rt_script_inputs(script, frame);
    if (ap_driving) { g_adc[0] = ap_adc[0]; g_adc[1] = ap_adc[1]; g_adc[2] = ap_adc[2]; g_input_game &= ~ap_game_clear; }
    if (ap_selecting) g_adc[0] = 255;
    if (ap_no_start) g_input_buttons |= 1 << 4;
}

static float mem_f32(uint32_t a) { union { uint32_t u; float f; } x = { mem_r32(a) }; return x.f; }
static void probe(uint32_t frame)
{
    static int on = -1;
    if (on < 0) on = getenv("ECA_PROBE") ? atoi(getenv("ECA_PROBE")) : 0;
    if (!on || frame % on) return;
    uint32_t pl = mem_r32(0x1F0214), car = mem_r32(0x2A328C + 4 * (pl & 7)), tr = mem_r32(0x1F0368);
    fprintf(stderr, "PROBE f=%u crs=%u pl=%u car=%06X tr=%06X", frame, mem_r32(0x1F0208), pl, car, tr);
    if (car && car < 0x800000)
        fprintf(stderr, " pos=%.1f,%.1f,%.1f", mem_f32(car + 0x60), mem_f32(car + 0x64), mem_f32(car + 0x68));
    if (tr && tr < 0x800000)
        fprintf(stderr, " node=%.1f,%.1f,%.1f %08X %08X next=%.1f,%.1f,%.1f idx=%d fr=%.2f prog=%.2f nodes=%08X",
                mem_f32(tr), mem_f32(tr + 4), mem_f32(tr + 8), mem_r32(tr + 12), mem_r32(tr + 16),
                mem_f32(tr + 20), mem_f32(tr + 24), mem_f32(tr + 28), mem_r32(tr + 40), mem_f32(tr + 52), mem_f32(tr + 56),
                mem_r32(tr + 60));
    fprintf(stderr, "\n");
    if (getenv("ECA_PROBE_CAR") && car && car < 0x800000) {
        fprintf(stderr, "CAR f=%u", frame);
        for (uint32_t o = 0; o < 0x700; o += 4) fprintf(stderr, " %X:%08X", o, mem_r32(car + o));
        fprintf(stderr, "\n");
    }
}

#ifdef ECA_SKIP_DRAW
int skipdraw_decide(void)
{
    extern uint32_t g_r3d_frames;
    static int mode = -1;
    if (mode < 0) mode = getenv("ECA_SKIPDRAW") ? atoi(getenv("ECA_SKIPDRAW")) : 0;
    return mode == 1 ? (int)(g_r3d_frames & 1) : mode == 2 ? !(g_r3d_frames & 1) : 0;
}
#endif
void r3d_frame_trigger(void)
{
    extern uint32_t g_r3d_frames;
    if (!script_by_vblank())
        script_inputs(g_r3d_frames);
    probe(g_r3d_frames);
    autopilot(g_r3d_frames);
    host_ext_frame(g_r3d_frames);
    static long bench_n = -2;
    static uint64_t bench_t0;
    if (bench_n == -2) bench_n = getenv("ECA_BENCH") ? atol(getenv("ECA_BENCH")) : -1;
    if (bench_n > 0 && g_r3d_frames == 300) bench_t0 = rt_time_us();   /* after boot */
    if (bench_n > 0 && g_r3d_frames == 300 + (uint32_t)bench_n) {
        host_ext_exit();
        fprintf(stderr, "BENCH %ld game frames in %.3f s (%.2f ms/frame)\n", bench_n,
                (rt_time_us() - bench_t0) / 1e6, (rt_time_us() - bench_t0) / 1e3 / bench_n);
        exit(0);
    }
    static long dump_at = -2;
    if (dump_at == -2)
        dump_at = getenv("ECA_DUMP_FRAME") ? atol(getenv("ECA_DUMP_FRAME")) : -1;
    if (dump_at >= 0 && g_r3d_frames == (uint32_t)dump_at) {
        const char *p = getenv("ECA_DUMP_PREFIX") ? getenv("ECA_DUMP_PREFIX") : "build/eca-frame-dump";
        dump_words(p, ".ram", (const uint32_t *)g_ram, 0x800000 / 4, 1);
        static uint32_t tmp[0x100000];
        for (uint32_t i = 0; i < 0x100000; i++) tmp[i] = r3d_word(0, i);
        {   /* texture uploads so far (tools/texsheet.py rebuilds the sheet from these and the VROM) */
            extern r3d_tex_upload_t g_tex_uploads[];
            char path[512];
            snprintf(path, sizeof path, "%s.texups", p);
            FILE *tf = fopen(path, "w");
            for (int k = 0; tf && k < R3D_MAX_UPLOADS; k++) {
                const r3d_tex_upload_t *u = &g_tex_uploads[k];
                if (u->gen)
                    fprintf(tf, "%u %u %u %u %u %u %u %u %06X %08X %u\n", u->gen, u->page, u->x, u->y, u->w, u->h,
                            u->sixteen, u->from_vrom, u->vrom, u->header, u->rom_swap);
            }
            if (tf) fclose(tf);
        }
        dump_words(p, ".culllo", tmp, 0x100000, 0);
        for (uint32_t i = 0; i < 0x40000; i++) tmp[i] = r3d_word(1, i);
        dump_words(p, ".cullhi", tmp, 0x40000, 0);
        for (uint32_t i = 0; i < 0x100000; i++) tmp[i] = r3d_word(2, i);
        dump_words(p, ".poly", tmp, 0x100000, 0);
        rt_log("dumped Real3D memories at frame %u to %s.*\n", g_r3d_frames, p);
        rt_log("TileGen regs: 20=%08X 40=%08X 44=%08X 60=%08X 64=%08X 68=%08X 6C=%08X 0C=%08X\n", g_tilegen_regs[8],
               g_tilegen_regs[16], g_tilegen_regs[17], g_tilegen_regs[24], g_tilegen_regs[25], g_tilegen_regs[26],
               g_tilegen_regs[27], g_tilegen_regs[3]);
        {   /* TileGen VRAM (bytes as stored) and registers */
            char path[512];
            snprintf(path, sizeof path, "%s.tgvram", p);
            FILE *f = fopen(path, "wb");
            if (f) { fwrite(tilegen_vram(), 1, 0x120000, f); fclose(f); }
            snprintf(path, sizeof path, "%s.tgregs", p);
            f = fopen(path, "wb");
            if (f) { fwrite(g_tilegen_regs, 4, 64, f); fclose(f); }
        }
        for (int above = 0; above < 2; above++) {   /* TileGen layers as raw ARGB1555 512x384 */
            static uint16_t img[512 * 384];
            tilegen_compose(img, above);
            char path[512];
            snprintf(path, sizeof path, "%s.2d%d", p, above);
            FILE *f = fopen(path, "wb");
            if (f) { fwrite(img, 2, 512 * 384, f); fclose(f); }
        }
    }
    if (g_r3d_frames == 1 || g_r3d_frames % 300 == 0)
        rt_log("Real3D frame trigger #%u (texture uploads so far %u)\n", g_r3d_frames, g_tex_generation);
}
uint32_t rt_mmio_read_default(uint32_t a, int size)
{
    (void)a; (void)size;
    return 0;
}
void rt_mmio_write_default(uint32_t a, uint32_t v, int size)
{
    (void)a; (void)v; (void)size;
}

void rt_idle(void) {}
const uint32_t *rt_rom_page(int region, uint32_t page)
{
    static const uint32_t zero[16384];
    if (region == 0)
        return page < 128 ? g_crom + page * 16384 : zero;
    size_t w = (size_t)page * 16384;
    return w + 16384 <= g_crom_banked_words ? g_crom_banked + w : zero;
}
const uint32_t *rt_rom_block(int region, uint32_t blk)
{
    return rt_rom_page(region, blk >> 4) + (blk & 15) * 1024;
}
void *rt_alloc_page(void)
{
    void *p = NULL;
    posix_memalign(&p, 32, 65536);
    return p;
}
static uint32_t *load_words(const char *path, size_t *nwords)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t *w = malloc(n);
    if (fread(w, 1, n, f) != n) { perror(path); exit(1); }
    fclose(f);
    for (size_t i = 0; i < n / 4; i++)
        w[i] = __builtin_bswap32(w[i]);   /* big-endian file -> native words */
    if (nwords) *nwords = n / 4;
    return w;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "gamedata";
    char path[512];
    t0 = 0;
    t0 = rt_time_us();
    g_ram = calloc(1, 0x800000);
    snprintf(path, sizeof path, "%s/crom.bin", dir);
    g_crom = load_words(path, NULL);
    snprintf(path, sizeof path, "%s/banked_crom.bin", dir);
    g_crom_banked = load_words(path, &g_crom_banked_words);
    static cpu_t cpu;
    if (getenv("ECA_MATHTEST")) {   /* print the game's math routines over input grids (tools: mathlib checks) */
        extern void f_000CC078(cpu_t *), f_000CBD28(cpu_t *), f_000CBCEC(cpu_t *), f_000CBCF4(cpu_t *),
            f_000CBEE0(cpu_t *), f_000CBF10(cpu_t *), f_000CBFB0(cpu_t *);
        extern cpu_t *g_cpu;
        g_cpu = &cpu;
        for (int i = -40; i <= 40; i++)
            for (int j = -40; j <= 40; j++) {
                cpu.r[1] = 0x7F0000; cpu.f[1] = i * 0.37f; cpu.f[2] = j * 0.53f; cpu.lr = 0; f_000CC078(&cpu);
                printf("A %.9g %.9g %d\n", (double)(i * 0.37f), (double)(j * 0.53f), (int32_t)cpu.r[3]);
            }
        for (uint32_t a = 0; a < 0x10000; a += 37) {
            cpu.r[3] = a; f_000CBD28(&cpu); double s = cpu.f[1], co = cpu.f[2];
            cpu.r[3] = a; f_000CBCEC(&cpu); double c2 = cpu.f[1];
            cpu.r[3] = a; f_000CBCF4(&cpu); double s2 = cpu.f[1];
            cpu.r[3] = a; f_000CBEE0(&cpu); double t = cpu.f[1];
            printf("S %u %.9g %.9g %.9g %.9g %.9g\n", a, s, co, c2, s2, t);
        }
        for (int i = -50; i <= 50; i++) {
            cpu.r[1] = 0x7F0000; cpu.f[1] = i * 0.02f; f_000CBF10(&cpu); int32_t r1 = (int32_t)cpu.r[3];
            cpu.r[1] = 0x7F0000; cpu.f[1] = i * 0.37f; f_000CBFB0(&cpu);
            printf("T %.9g %d %.9g %d\n", (double)(i * 0.02f), r1, (double)(i * 0.37f), (int32_t)cpu.r[3]);
        }
        return 0;
    }
    rt_boot(&cpu);
    return 0;
}
