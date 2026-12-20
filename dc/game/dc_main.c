/* Dreamcast runner for the recompiled game (KOS). Game data comes from the disc:
 *   /cd/data/crom.bin   fixed program ROM, 8 MB (big-endian, as built by eca-decomp/tools/build_regions.py)
 *   /cd/data/bcrom.bin  banked data ROM, 64 MB
 * ROM is read in 64 KB pages through an LRU cache; RAM and Real3D memories are paged (ECA_PAGED).
 * First milestone: the game runs; a status line shows frames, Real3D triggers and MIDI bytes. */
#include <kos.h>
#include <dc/biosfont.h>
#include <stdarg.h>
#include <time.h>
#include <malloc.h>
#include <unistd.h>
#include "rt.h"
#include "hw.h"

/* ---- ROM block cache: 4 KB blocks, LRU. Stage 1 touches ~50 banked-ROM blocks per 250 game
   frames, spread over ~20 different 64 KB pages: the old 64 KB page cache (20 pages, same memory)
   missed ~850 times in 2,000 game frames, 6.3 s of the game thread blocked on the disc. */
#define ROM_BLK 4096
#ifndef CACHE_BLOCKS   /* 768 KB (was 1.25 MB): the 512 KB went to the game's RAM growth instead of the model cache (pop-in) */
#define CACHE_BLOCKS 192
#endif
typedef struct { uint8_t region; uint32_t blk; uint32_t last; uint32_t *data; } cblk_t;
static cblk_t cache[CACHE_BLOCKS];
static uint32_t cache_clock, cache_misses;
uint32_t g_rom_miss_region[2];
static file_t rom_file[3] = { -1, -1, -1 };   /* fixed CROM, banked CROM, VROM */
static mutex_t rom_lock = MUTEX_INITIALIZER;
static kthread_t *game_thd;
/* watchdog thread (highest priority, so a thread spinning at the others' priority cannot starve it):
   when the game's frame counter or the status loop stops for 5 s, every thread's state and where
   it is (once, then every 30 s). Silence from it too means interrupts are off. */
static volatile uint32_t g_main_beat;
extern volatile uint32_t g_frames;
static int wd_dump(kthread_t *t, void *ms)
{
    dbglog(DBG_INFO, "WATCHDOG %lu ms: thread %s state %d prio %d wait %s pc %08lX pr %08lX sp %08lX\n", (unsigned long)(uintptr_t)ms,
           t->label[0] ? t->label : "?", (int)t->state, (int)t->prio, t->wait_msg ? t->wait_msg : "-", (unsigned long)t->context.pc,
           (unsigned long)t->context.pr, (unsigned long)t->context.r[15]);
    if (t == game_thd) {   /* return addresses on the game thread's stack (code is at 0x8C010000-0x8C400000) */
        const uint32_t *sp = (const uint32_t *)t->context.r[15];
        char line[256]; int n = 0;
        for (int i = 0; i < 96 && n < 200; i++)
            if (sp[i] >= 0x8C010000u && sp[i] < 0x8C400000u) n += snprintf(line + n, sizeof line - n, " %08lX", (unsigned long)sp[i]);
        line[n] = 0;
        dbglog(DBG_INFO, "WATCHDOG game stack:%s\n", line);
    }
    return 0;
}
static void *watchdog_thread(void *arg)
{
    (void)arg;
    uint32_t frames = 0, beat = 0;
    uint64_t t_frames = 0, t_beat = 0, next = 0;
    for (;;) {
        thd_sleep(1000);
        const uint64_t now = timer_ms_gettime64();
        if (g_frames != frames || !g_frames) { frames = g_frames; t_frames = now; }
        if (g_main_beat != beat || !t_beat) { beat = g_main_beat; t_beat = now; }
        const uint64_t old = t_frames < t_beat ? t_frames : t_beat;
        if (now - old < 5000) { next = 0; continue; }
        if (now < next) continue;
        next = now + 30000;
        dbglog(DBG_INFO, "WATCHDOG: game frames still for %lu ms, status loop still for %lu ms\n",
               (unsigned long)(now - t_frames), (unsigned long)(now - t_beat));
        thd_each(wd_dump, (void *)(uintptr_t)(now - old));
    }
    return NULL;
}
volatile int g_game_wants_disc;
#define GAME_STACK (128 * 1024)   /* measured high-water: ~1 KB (recompiled calls nest shallowly) */
static uint8_t *game_stack;
static volatile uint64_t g_stall_us;   /* game-thread time spent blocked on ROM loads */
static uint64_t g_ap_us;              /* game-thread time in the autopilot (test only; cputime.py takes it out) */

static int16_t blk_slot0[8 * 1024 * 1024 / ROM_BLK], blk_slot1[64 * 1024 * 1024 / ROM_BLK];   /* block -> slot + 1 */
static uint32_t *cache_mem;
const uint32_t *rt_rom_block(int region, uint32_t blk)
{
    int16_t *map = region ? blk_slot1 : blk_slot0;
    uint32_t nblk = region ? sizeof blk_slot1 / 2 : sizeof blk_slot0 / 2;
    static const uint32_t zero[ROM_BLK / 4];
    if (blk >= nblk) return zero;
    int i = map[blk] - 1;
    if (i >= 0) { cache[i].last = ++cache_clock; return cache[i].data; }
    if (!cache_mem) {
        cache_mem = memalign(32, (size_t)CACHE_BLOCKS * ROM_BLK);
        if (!cache_mem) { dbglog(DBG_ERROR, "out of memory: ROM cache\n"); for (;;) thd_sleep(1000); }
        for (int k = 0; k < CACHE_BLOCKS; k++) cache[k].data = cache_mem + k * (ROM_BLK / 4);
    }
    /* a miss right after the previous one (the next block, same ROM) reads ahead: sequential
       readers (stage data) then cost one disc read per 64 KB, as with the old pages */
    static int last_region = -1;
    static uint32_t last_blk, run;
    run = (region == last_region && blk == last_blk + 1) ? run + 1 : 0;
    uint32_t n = run ? 4 : 1;
    if (blk + n > nblk) n = nblk - blk;
    while (n > 1 && map[blk + n - 1]) n--;   /* stop short of blocks already cached */
    static uint32_t *bounce;
    if (n > 1 && !bounce) bounce = memalign(32, 16 * ROM_BLK);
    if (!bounce) n = 1;
    uint64_t t0 = timer_us_gettime64();
    g_game_wants_disc++;   /* the loader thread steps aside: the game is blocked on this read */
    mutex_lock(&rom_lock);
    fs_seek(rom_file[region], (off_t)blk * ROM_BLK, SEEK_SET);
    uint32_t *dst0 = n > 1 ? bounce : NULL;
    int first = -1;
    ssize_t got = 0;
    if (dst0) got = fs_read(rom_file[region], dst0, n * ROM_BLK);
    for (uint32_t j = 0; j < n; j++) {
        if (j && map[blk + j]) break;
        int victim = 0;
        for (int k = 0; k < CACHE_BLOCKS; k++) {
            if (!cache[k].last) { victim = k; break; }
            if (cache[k].last < cache[victim].last) victim = k;
        }
        cblk_t *c = &cache[victim];
        extern uint32_t g_rom_evictions;
        if (c->last) {
            (c->region ? blk_slot1 : blk_slot0)[c->blk] = 0;   /* evicted */
            g_rom_evictions++;
        }
        ssize_t have;
        if (dst0) {
            have = got - (ssize_t)j * ROM_BLK;
            if (have > 0) memcpy(c->data, (uint8_t *)dst0 + j * ROM_BLK, have > ROM_BLK ? ROM_BLK : (size_t)have);
        } else
            have = fs_read(rom_file[region], c->data, ROM_BLK);
        if (have < ROM_BLK)
            memset((uint8_t *)c->data + (have > 0 ? have : 0), 0, ROM_BLK - (have > 0 ? have : 0));
        for (int k = 0; k < ROM_BLK / 4; k++)   /* CROM files are big-endian */
            c->data[k] = __builtin_bswap32(c->data[k]);
        c->region = (uint8_t)region;
        c->blk = blk + j;
        c->last = ++cache_clock;
        map[blk + j] = (int16_t)(victim + 1);
        if (first < 0) first = victim;
    }
    mutex_unlock(&rom_lock);
    g_game_wants_disc--;
    if (thd_get_current() == game_thd)   /* not the render thread's loads: game time must not jump back */
        g_stall_us += timer_us_gettime64() - t0;   /* ROM reads are instant on the arcade: hide them */
    cache[first].last = ++cache_clock;   /* the block asked for is the most recent */
    last_region = region;
    last_blk = blk + n - 1;
    cache_misses++;
    g_rom_miss_region[region & 1]++;
    return cache[first].data;
}

uint64_t g_vr_lockwait_us, g_vr_read_us; uint32_t g_vr_reads, g_vr_bytes;
uint32_t *rt_vrom_read(uint32_t byte_offset, uint32_t *dst, uint32_t bytes)
{
    uint64_t t0 = timer_us_gettime64();
    mutex_lock(&rom_lock);
    uint64_t t1 = timer_us_gettime64();
    /* past 64 MB: the banked CROM (textures the game streams from it; raw file words) */
    int f = byte_offset >= 0x4000000u ? 1 : 2;
    fs_seek(rom_file[f], byte_offset & 0x3FFFFFFu, SEEK_SET);
    ssize_t n = fs_read(rom_file[f], dst, bytes);
    mutex_unlock(&rom_lock);
    g_vr_lockwait_us += t1 - t0;
    g_vr_read_us += timer_us_gettime64() - t1;
    g_vr_reads++;
    g_vr_bytes += bytes;
    if (n < (ssize_t)bytes) memset((uint8_t *)dst + (n > 0 ? n : 0), 0, bytes - (n > 0 ? n : 0));
    return dst;
}
#ifdef ECA_GAME_PRIO   /* above the renderer, thd_pass would never let it run */
void rt_idle(void) { thd_sleep(1); }
#else
void rt_idle(void) { thd_pass(); }
#endif
#ifdef ECA_ALLOC_TRACE   /* diagnostics (with LINKEXTRA=-Wl,--wrap=malloc,--wrap=memalign): failed allocations of 64 KB or more, and who asked */
void *__real_malloc(size_t n);
void *__real_memalign(size_t a, size_t n);
void *__wrap_malloc(size_t n)
{
    void *p = __real_malloc(n);
    if (!p && n >= 65536) dbglog(DBG_INFO, "ALLOCFAIL malloc %lu from %08lX\n", (unsigned long)n, (unsigned long)(uintptr_t)__builtin_return_address(0));
    return p;
}
void *__wrap_memalign(size_t a, size_t n)
{
    void *p = __real_memalign(a, n);
    if (!p && n >= 65536) dbglog(DBG_INFO, "ALLOCFAIL memalign %lu from %08lX\n", (unsigned long)n, (unsigned long)(uintptr_t)__builtin_return_address(0));
    return p;
}
#endif
/* pages released from the game's free heap (rt.c ram_release_free_heap) wait here for its next ones */
static void *spare_pages[128];
static int n_spare;
void rt_release_page(void *p) { if (n_spare < 128) spare_pages[n_spare++] = p; }
void *rt_alloc_page(void)
{
    void *p = n_spare ? spare_pages[--n_spare] : memalign(32, 65536);
    if (!p) {   /* the heap is full: pages the game's own heap no longer uses first */
        extern int ram_release_free_heap(void);
        const int n = ram_release_free_heap();
        dbglog(DBG_INFO, "heap full: %d game RAM pages released from the game's free heap\n", n);
        if (n > 0 && n_spare) p = spare_pages[--n_spare];
    }
    if (!p) {   /* then the model cache gives up a page (render.c) */
        extern void *render_take_page(void);
        p = render_take_page();
    }
    if (!p) {
        dbglog(DBG_ERROR, "out of memory allocating a 64 KB page\n");
        bfont_draw_str(vram_s + 400 * 640 + 16, 640, 1, "OUT OF MEMORY (64 KB page)");
        for (;;) thd_sleep(1000);
    }
    return p;
}

/* the game's clock (timebase, decrementer, frame IRQs) excludes time blocked on ROM loads */
uint64_t rt_time_us(void) { return timer_us_gettime64() - g_stall_us; }

void rt_log(const char *fmt, ...)
{
    static int count;
    if (count++ > 400) return;   /* keep the serial log readable */
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    dbglog(DBG_INFO, "%s", buf);
}

void rt_diag(const char *fmt, ...)   /* rt_log without the cap (the boot's device messages use it up) */
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    dbglog(DBG_INFO, "%s", buf);
}

void rt_fatal(cpu_t *c, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    dbglog(DBG_ERROR, "FATAL: %s lr=%08lX r1=%08lX r3=%08lX\n", buf, (unsigned long)c->lr, (unsigned long)c->r[1],
           (unsigned long)c->r[3]);
    bfont_draw_str(vram_s + 400 * 640 + 16, 640, 1, "FATAL (see serial log)");
    for (;;)
        thd_sleep(1000);
}

extern volatile uint32_t g_where;
uint32_t g_vbl_forced, g_vbl_forced_at, g_waits, g_wait_vbl;
uint64_t g_wait_us, g_wait_after_us, g_wait_tfire, g_ahead_us; uint32_t g_ahead_n, g_polls_sync;
volatile uint32_t g_frames;
#ifdef ECA_PACETRACE
/* events of Real3D frames 3000-3007 (1 decrementer, 2 interrupt, 3/4 vblank at the sync/forced,
   5 Real3D frame, 6/7 frame-sync wait entered/left), printed at frame 3010 */
static struct { uint32_t t, what, where; } pt_buf[1024];
static int pt_n;
void pt_rec(uint32_t what, uint32_t where)
{
    if (g_r3d_frames < 3000 || g_r3d_frames > 3007 || pt_n >= 1024) return;
    pt_buf[pt_n].t = (uint32_t)rt_time_us(); pt_buf[pt_n].what = what; pt_buf[pt_n].where = where; pt_n++;
}
static void pt_dump(void)
{
    static int done;
    if (done || g_r3d_frames < 3010) return;
    done = 1;
    static const char *names[] = { "?", "dec", "irq", "vblank-sync", "vblank-forced", "frame", "wait-enter", "wait-leave" };
    for (int k = 0; k < pt_n; k++)
        dbglog(DBG_INFO, "PT %lu %s %06lX %08lX\n", (unsigned long)(pt_buf[k].t - pt_buf[0].t), names[pt_buf[k].what & 7],
               (unsigned long)(pt_buf[k].what >> 8), (unsigned long)pt_buf[k].where);
}
#else
#define pt_rec(a, b) ((void)0)
#endif
void rt_poll_frame(void)
{
    /* Frame pacing. The game's frame sync (0xB5538) waits for the decrementer tick that its
       vblank handler starts, and always for the *next* one after the frame's work, so on a slow
       CPU a frame that overruns a little costs a whole extra vblank of idling.
       - At the frame sync, vblank comes as soon as the schedule allows; the schedule keeps up to
         8 periods of debt, so short frames catch up for long ones.
       - Elsewhere vblank is held back (a game frame sees exactly one vblank, as on the arcade),
         except after 4 periods without one, in case the game waits for vblank somewhere else.
       - After a vblank forced that way, the frame sync gets its own one at once. */
    enum { P = 17384 };   /* 57.524 Hz */
#if defined(ECA_BENCH) || defined(ECA_RBENCH)
    {   /* benchmark: vblank as soon as the game reaches a frame sync (70 ms elsewhere) */
        static uint64_t blast;
        uint64_t bnow = rt_time_us();
        if (!AT_FRAME_SYNC(g_where) && bnow - blast < 70000) return;
        blast = bnow;
        g_frames++;
        rt_frame_flip();
        rt_irq_assert(0x0D);
        rt_irq_assert(0x02);
        return;
    }
#endif
    static uint64_t next, last;
    static int forced, fired_in_wait;
    uint64_t now = rt_time_us();
    int sync = AT_FRAME_SYNC(g_where);
    if (!sync) fired_in_wait = 0;
    {   /* a scene is loading: hold the game at its frame sync (its clock stopped), at most 3 s */
        extern volatile int g_scene_loading;
        static uint64_t held_since;
        if (g_scene_loading && sync) {
            uint64_t t = timer_us_gettime64();
            if (!held_since) held_since = t;
            if (t - held_since < 3000000) {
                thd_sleep(2);
                g_stall_us += timer_us_gettime64() - t;   /* game time does not pass */
                return;
            }
        } else
            held_since = 0;
    }
    if (sync) g_polls_sync++;
#ifdef ECA_PROFILE
    {   /* wait statistics */
        static int in_wait; static uint64_t t0;
#ifdef ECA_PACETRACE
        if (sync != in_wait) pt_rec(sync ? 6 : 7, g_where);
#endif
        if (sync && !in_wait) { in_wait = 1; t0 = now; g_waits++; g_wait_tfire = 0;
            if (next && now < next && !forced) { g_ahead_n++; g_ahead_us += next - now; }
 }
        else if (!sync && in_wait) { in_wait = 0; g_wait_us += now - t0; if (g_wait_tfire) g_wait_after_us += now - g_wait_tfire; }
    }
#endif
    if (!next)
        next = last = now;
    if (g_r3d_frames < 400) {
        /* boot: plain 57.5 Hz vblanks. The game times vblanks early in boot to choose its frame
           tick (DEC = 0, or 18.35 ms after vblank if the period looks long); held-back vblanks
           there made it pick the slow mode in some boots (one game frame per ~7 vblanks). */
        if (now < next)
            return;
    } else if (sync) {
        /* one vblank per wait: the vblank handler starts the frame tick (DEC = 1) and the tick ends the
           wait, but the wait polls again before the tick is delivered. With debt in the schedule that
           poll fired a second vblank at once, so every game step used two vblanks of the schedule
           (at most 28.75 steps a second). A second one in the same wait comes a full period later.
           Only there: at 0x9A98C (palette queue full) each vblank drains some of it, and the next may
           be needed at once. */
        if (fired_in_wait && g_where == 0xB5580u && now < last + P)
            return;   /* irq_deliver delivers the tick, or idles */
        if (now < next && !forced) {
            /* waiting for vblank at the frame sync: give the CPU to the render and loader threads
               instead of spinning through the rest of the time slice */
            thd_pass();
            return;
        }
        forced = 0;
    } else {
        if (now < last + 4 * P)
            return;
        forced = 1;
        g_vbl_forced++;
        g_vbl_forced_at = g_where;
    }
    last = now;
    next += P;
    if (next > now + P)
        next = now + P;
    if (next + 8 * P < now)
        next = now - 8 * P;
    g_frames++;
    if (sync) { g_wait_vbl++; g_wait_tfire = now; fired_in_wait = 1; }
#ifdef ECA_PACETRACE
    pt_rec(sync ? 3 : 4, g_where);
#endif
    rt_frame_flip();
    rt_irq_assert(0x0D);
    rt_irq_assert(0x02);
}

#ifdef ECA_TPROF
/* true PC sampling: a 1 kHz TMU1 interrupt records the interrupted PC (64-byte bins) and which
   thread ran (low bits: 0 game, 1 render, 2 loader, 3 other) while Real3D frames are in
   [ECA_TPROF_START, ECA_TPROF_END]; dumped as "T <bin|thread> <n>" (tools/tprof.py) */
#ifndef ECA_TPROF_START
#define ECA_TPROF_START 2450
#endif
#ifndef ECA_TPROF_END
#define ECA_TPROF_END 7000
#endif
#ifdef ECA_TPROF_FINE_GAME
#define TP_BINS 32768   /* game code by instruction: more distinct bins */
#else
#define TP_BINS 16384
#endif
static uint32_t tp_addr[TP_BINS], tp_n[TP_BINS], tp_lost, tp_dumped;
static kthread_t *tp_game;
#ifdef ECA_TPROF_CALLERS   /* game thread: (PC, PR) pairs, to charge a leaf's time to its caller */
#define TC_BINS 16384
static uint32_t tc_pc[TC_BINS], tc_pr[TC_BINS], tc_n[TC_BINS], tc_lost;
#endif
#ifdef ECA_TPROF_TASKS
#define TK_BINS 1024
typedef struct { uint32_t a[TK_BINS], n[TK_BINS], lost; } tk_t;
static tk_t tk_top, tk_in, tk_dep, tk_obj, tk_pc0;
/* (context, PC) pairs: the object handler (or, outside the object loop, the innermost task with bit
   31 set) and the PC's 64-byte bin; bit 0 of the PC word: in an interrupt */
#define TX_BINS 16384
static uint32_t tx_ctx[TX_BINS], tx_pc[TX_BINS], tx_n[TX_BINS], tx_lost;
volatile uint32_t g_obj_cur;
static void tk_add(tk_t *t, uint32_t a)
{
    uint32_t h = (a * 2654435761u) >> 22;
    for (int k = 0; k < 32; k++) {
        uint32_t i = (h + k) & (TK_BINS - 1);
        if (t->a[i] == a || t->n[i] == 0) { t->a[i] = a; t->n[i]++; return; }
    }
    t->lost++;
}
static void tk_dump(const char *tag, const tk_t *t)
{
    for (int i = 0; i < TK_BINS; i++)
        if (t->n[i]) dbglog(DBG_INFO, "%s %08lX %lu\n", tag, (unsigned long)t->a[i], (unsigned long)t->n[i]);
    dbglog(DBG_INFO, "%s-lost %lu\n", tag, (unsigned long)t->lost);
}
#endif
static void tp_tick(irq_t src, irq_context_t *cx, void *d)
{
    (void)src; (void)d;
    timer_clear(TMU1);
    extern uint32_t g_r3d_frames;
    if (g_r3d_frames < ECA_TPROF_START || g_r3d_frames > ECA_TPROF_END) return;
    extern kthread_t *g_render_thd;
    kthread_t *t = thd_get_current();
    uint32_t tag = t == tp_game ? 0 : t == g_render_thd ? 1 : !strcmp(t->label, "loader") ? 2 : 3;
#if defined(ECA_TPROF_FINE_GAME)   /* the game thread by instruction (4-byte bins) */
    uint32_t w = (cx->pc & (tag == 0 ? ~3u : ~63u)) | tag;
#elif defined(ECA_TPROF_FINE)   /* the render thread by instruction (4-byte bins), for source-line profiles */
    uint32_t w = (cx->pc & (tag == 1 ? ~3u : ~63u)) | tag;
#else
    uint32_t w = (cx->pc & ~63u) | tag;
#endif
#ifdef ECA_TPROF_TASKS
    if (tag == 0) {   /* game thread: the top-level task and the innermost one (bit 0: in an interrupt) */
        extern volatile uint32_t g_task_cur[8];
        extern volatile int g_task_depth;
        extern int rt_in_irq(void);
        int d = g_task_depth;
        uint32_t irq = rt_in_irq() ? 1u : 0u;
        tk_add(&tk_top, (d > 0 ? g_task_cur[0] : 0) | irq);
        tk_add(&tk_in, (d > 0 ? g_task_cur[d > 8 ? 7 : d - 1] : 0) | irq);
        tk_add(&tk_dep, (uint32_t)(d << 1) | irq);
        extern volatile uint32_t g_obj_cur;   /* the object handler 0xDC164 last called (cleared below) */
        tk_add(&tk_obj, (g_task_cur[0] == 0xDC164u && d > 0 ? g_obj_cur : 0) | irq);
        if (d == 0) tk_add(&tk_pc0, (cx->pc & ~63u) | irq);   /* outside every task: where */
        {
            uint32_t ctx = g_task_cur[0] == 0xDC164u && d > 0 && g_obj_cur ? g_obj_cur
                         : d > 0 ? (g_task_cur[d > 8 ? 7 : d - 1] | 0x80000000u) : 0;
            uint32_t pcw = (cx->pc & ~63u) | irq, hx = ((pcw ^ (ctx * 40503u)) * 2654435761u) >> 18;
            int k;
            for (k = 0; k < 64; k++) {
                uint32_t i = (hx + k) & (TX_BINS - 1);
                if (tx_n[i] && tx_ctx[i] == ctx && tx_pc[i] == pcw) { tx_n[i]++; break; }
                if (!tx_n[i]) { tx_ctx[i] = ctx; tx_pc[i] = pcw; tx_n[i] = 1; break; }
            }
            if (k == 64) tx_lost++;
        }
    }
#endif
#ifdef ECA_TPROF_CALLERS
    if (tag == 0) {
        uint32_t pc = cx->pc & ~3u, pr = cx->pr & ~1u, hc = ((pc ^ (pr * 40503u)) * 2654435761u) >> 18;
        int k;
        for (k = 0; k < 64; k++) {
            uint32_t i = (hc + k) & (TC_BINS - 1);
            if (tc_n[i] && tc_pc[i] == pc && tc_pr[i] == pr) { tc_n[i]++; break; }
            if (!tc_n[i]) { tc_pc[i] = pc; tc_pr[i] = pr; tc_n[i] = 1; break; }
        }
        if (k == 64) tc_lost++;
    }
#endif
    uint32_t h = (w * 2654435761u) >> (32 - __builtin_ctz(TP_BINS));
    for (int k = 0; k < 64; k++) {
        uint32_t i = (h + k) & (TP_BINS - 1);
        if (tp_addr[i] == w || tp_n[i] == 0) { tp_addr[i] = w; tp_n[i]++; return; }
    }
    tp_lost++;
}
static void tp_start(kthread_t *game)
{
    tp_game = game;
    irq_set_handler(EXC_TMU1_TUNI1, tp_tick, NULL);
#ifndef ECA_TPROF_HZ
#define ECA_TPROF_HZ 1000
#endif
    timer_prime(TMU1, ECA_TPROF_HZ, 1);
    timer_start(TMU1);
}
static void tp_dump(void)
{
    extern uint32_t g_r3d_frames;
    if (tp_dumped || g_r3d_frames <= ECA_TPROF_END) return;
    tp_dumped = 1;
    dbglog(DBG_INFO, "tprof-begin lost %lu\n", (unsigned long)tp_lost);
    for (int i = 0; i < TP_BINS; i++)
        if (tp_n[i]) dbglog(DBG_INFO, "T %08lX %lu\n", (unsigned long)tp_addr[i], (unsigned long)tp_n[i]);
#ifdef ECA_TPROF_CALLERS
    for (int i = 0; i < TC_BINS; i++)
        if (tc_n[i]) dbglog(DBG_INFO, "C %08lX %08lX %lu\n", (unsigned long)tc_pc[i], (unsigned long)tc_pr[i], (unsigned long)tc_n[i]);
    dbglog(DBG_INFO, "C-lost %lu\n", (unsigned long)tc_lost);
#endif
#ifdef ECA_TPROF_TASKS
    tk_dump("KT", &tk_top);
    tk_dump("KI", &tk_in);
    tk_dump("KD", &tk_dep);
    tk_dump("KO", &tk_obj);
    tk_dump("KP", &tk_pc0);
    for (int i = 0; i < TX_BINS; i++)
        if (tx_n[i]) dbglog(DBG_INFO, "KX %08lX %08lX %lu\n", (unsigned long)tx_ctx[i], (unsigned long)tx_pc[i], (unsigned long)tx_n[i]);
    dbglog(DBG_INFO, "KX-lost %lu\n", (unsigned long)tx_lost);
#endif
    dbglog(DBG_INFO, "tprof-end\n");
}
#endif
static uint64_t ct_ms[6];   /* per-thread CPU time for the status line: game, render, loader, main, idle, other */
static int ct_add(kthread_t *t, void *u)
{
    static const char *const names[5] = { "game", "render", "loader", "[kernel]", "[idle]" };
    int k = 5;
    (void)u;
    for (int j = 0; j < 5; j++)
        if (!strcmp(t->label, names[j])) { k = j; break; }
    if (k == 5 && t == thd_get_current()) k = 3;
    ct_ms[k] += thd_get_cpu_time(t);
    return 0;
}

uint8_t rt_rtc_digit(unsigned reg)
{
    time_t now = rtc_unix_secs();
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

uint32_t rt_mmio_read_default(uint32_t a, int size) { (void)a; (void)size; return 0; }
void rt_mmio_write_default(uint32_t a, uint32_t v, int size) { (void)a; (void)v; (void)size; }
/* rt_midi_byte: sound.c (the game's sound-board commands, played from the pre-rendered pack) */
void render_trigger(void);
void render_start(void);
#if defined(ECA_BENCH)
void r3d_frame_trigger(void)
{
    static uint64_t t0;
    if (g_r3d_frames == 300) t0 = rt_time_us();   /* excludes ROM loads */
    if (g_r3d_frames == 1800)
        dbglog(DBG_INFO, "BENCH 1500 game frames in %lu ms (%lu us/frame)\n", (unsigned long)((rt_time_us() - t0) / 1000),
               (unsigned long)((rt_time_us() - t0) / 1500));
}
#elif defined(ECA_RBENCH)
#ifdef ECA_INPUT_SCRIPT
#include "play_script.h"
#endif
/* render benchmark: every game frame is rendered, with the game thread waiting for the render and
   for the loads it asked for, so the run repeats exactly; reports game and render time */
int render_idle(void);
int render_done(void);
extern uint64_t g_sum_walk, g_sum_check, g_sum_emit, g_sum_tg, g_sum_finish, g_t_pvrwait, g_t_render;
extern uint32_t g_render_frames_done, g_render_held;
volatile int g_rb_waiting;
void r3d_frame_trigger(void)
{
#ifndef ECA_RBENCH_START
#define ECA_RBENCH_START 500
#endif
    enum { RB_START = ECA_RBENCH_START, RB_END = ECA_RBENCH };
    static uint64_t t_exit, game_us, wait_us, rend_us;
    static uint64_t s_walk, s_check, s_emit, s_tg, s_fin, s_pw;
    static uint32_t s_done, s_held;
    uint64_t t_in = rt_time_us();
    if (g_r3d_frames > RB_START && t_exit) game_us += t_in - t_exit;
    if (g_r3d_frames == RB_START) {
        s_walk = g_sum_walk; s_check = g_sum_check; s_emit = g_sum_emit; s_tg = g_sum_tg; s_fin = g_sum_finish;
        s_pw = g_t_pvrwait; s_done = g_render_frames_done; s_held = g_render_held;
    }
#ifdef ECA_INPUT_SCRIPT
    rt_script_inputs(ECA_INPUT_SCRIPT_TEXT, g_r3d_frames);
#endif
    uint64_t tw = rt_time_us();
    g_rb_waiting = 1;   /* the game-thread profiler skips the benchmark's own waits */
    while (!render_idle()) thd_sleep(1);   /* last frame's loads */
    uint64_t tr = rt_time_us();
    render_trigger();
    uint64_t ttr = rt_time_us();
    while (!render_done()) thd_pass();
#ifdef ECA_FREEZE_AT
    if (g_r3d_frames == ECA_FREEZE_AT)   /* diagnostics: this frame, rendered again and again */
        for (;;) {
            extern volatile uint32_t g_r3d_hi_dirty;
            g_r3d_hi_dirty = 0xFFFF;
            while (!render_idle()) thd_sleep(1);
            render_trigger();
            while (!render_done()) thd_pass();
            thd_sleep(50);
        }
#endif
    g_rb_waiting = 0;
    uint64_t te = rt_time_us();
    static uint64_t trig_us;
    if (g_r3d_frames > RB_START) { wait_us += tr - tw; rend_us += te - tr; trig_us += ttr - tr; }
    if (g_r3d_frames == RB_END) {
        uint32_t n = RB_END - RB_START;
        dbglog(DBG_INFO, "RBENCH %lu frames: game %lu us/frame, render %lu us/frame (walk %lu check %lu emit %lu tilegen %lu finish %lu pvrwait %lu), load wait %lu ms; drawn %lu held %lu\n",
               (unsigned long)n, (unsigned long)(game_us / n), (unsigned long)(rend_us / n),
               (unsigned long)((g_sum_walk - s_walk) / n), (unsigned long)((g_sum_check - s_check) / n),
               (unsigned long)((g_sum_emit - s_emit) / n), (unsigned long)((g_sum_tg - s_tg) / n),
               (unsigned long)((g_sum_finish - s_fin) / n), (unsigned long)((g_t_pvrwait - s_pw) / n),
               (unsigned long)(wait_us / 1000), (unsigned long)(g_render_frames_done - s_done), (unsigned long)(g_render_held - s_held));
        { extern uint64_t g_sum_verts, g_sum_strips, g_sum_draws; uint32_t d = g_render_frames_done ? g_render_frames_done : 1;
          dbglog(DBG_INFO, "RBENCH per drawn frame (whole run): %lu vertices, %lu strips, %lu model draws\n", (unsigned long)(g_sum_verts / d),
                 (unsigned long)(g_sum_strips / d), (unsigned long)(g_sum_draws / d)); }
        { extern uint32_t g_snap_pages; dbglog(DBG_INFO, "RBENCH scene hand-off: %lu us per frame, %lu pages of 64 KB copied in the run\n",
                 (unsigned long)(trig_us / (RB_END - RB_START)), (unsigned long)g_snap_pages); }
        { extern uint32_t g_rtt_frames; dbglog(DBG_INFO, "RBENCH small viewport rendered to a texture in %lu frames\n", (unsigned long)g_rtt_frames); }
        { extern uint64_t g_backface_strips; uint32_t d = g_render_frames_done ? g_render_frames_done : 1;
          dbglog(DBG_INFO, "RBENCH back-facing strips skipped per drawn frame: %lu\n", (unsigned long)(g_backface_strips / d));
          extern uint64_t g_draw_setups;
          dbglog(DBG_INFO, "RBENCH draw setups (one per list a draw is in) per drawn frame: %lu\n", (unsigned long)(g_draw_setups / d));
          extern uint64_t g_wk[8];
          dbglog(DBG_INFO, "RBENCH walk per drawn frame: %lu nodes (%lu sphere-culled, %lu LOD-culled), %lu table matrices, %lu translations, %lu model draws (%lu culled, %lu missing/empty)\n",
                 (unsigned long)(g_wk[0] / d), (unsigned long)(g_wk[1] / d), (unsigned long)(g_wk[2] / d), (unsigned long)(g_wk[3] / d),
                 (unsigned long)(g_wk[4] / d), (unsigned long)(g_wk[5] / d), (unsigned long)(g_wk[6] / d), (unsigned long)(g_wk[7] / d));
          extern uint64_t g_route_us, g_route_scanned;
          dbglog(DBG_INFO, "RBENCH route prefetch per drawn frame: %lu us, %lu models scanned\n", (unsigned long)(g_route_us / d), (unsigned long)(g_route_scanned / d)); }
#ifdef ECA_WALK_CHECK
        { extern uint64_t g_wc_draws, g_wc_bad_walks, g_wc_bad_draws, g_wc_us[2];
          dbglog(DBG_INFO, "RBENCH walk check: %llu draws, %llu viewport walks differ in count, %llu draws differ; walk %llu ms, previous walk %llu ms (whole run)\n",
                 (unsigned long long)g_wc_draws, (unsigned long long)g_wc_bad_walks, (unsigned long long)g_wc_bad_draws,
                 (unsigned long long)(g_wc_us[0] / 1000), (unsigned long long)(g_wc_us[1] / 1000)); }
#endif
#ifdef ECA_TG_CHECK
        { extern uint64_t g_tgc_px, g_tgc_bad;
          dbglog(DBG_INFO, "RBENCH 2D layer check: %llu pixels composed, %llu differ from the previous composer\n",
                 (unsigned long long)g_tgc_px, (unsigned long long)g_tgc_bad); }
#endif
#ifdef ECA_EMIT_VERIFY
        { extern uint64_t g_ev_verts, g_ev_bad, g_ev_skipped, g_ev_xm_bad;
          dbglog(DBG_INFO, "RBENCH emit verify: %llu corners, %llu groups differ, %llu groups too big to check, %llu draw matrices differ\n",
                 (unsigned long long)g_ev_verts, (unsigned long long)g_ev_bad, (unsigned long long)g_ev_skipped, (unsigned long long)g_ev_xm_bad); }
#endif
        { extern uint64_t g_vp_walk_us[2], g_vp_emit_us[2]; uint32_t d = g_render_frames_done ? g_render_frames_done : 1;
          dbglog(DBG_INFO, "RBENCH by viewport per drawn frame: full-screen walk %lu emit %lu us, small walk %lu emit %lu us\n",
                 (unsigned long)(g_vp_walk_us[0] / d), (unsigned long)(g_vp_emit_us[0] / d), (unsigned long)(g_vp_walk_us[1] / d),
                 (unsigned long)(g_vp_emit_us[1] / d)); }
        { extern uint64_t g_clip_strips[3]; uint32_t d = g_render_frames_done ? g_render_frames_done : 1;
          dbglog(DBG_INFO, "RBENCH clipped-path strips per drawn frame: outside %lu, inside %lu, crossing %lu\n", (unsigned long)(g_clip_strips[0] / d),
                 (unsigned long)(g_clip_strips[1] / d), (unsigned long)(g_clip_strips[2] / d)); }
        { extern uint64_t g_draw_path_us[2], g_draw_path_n[2]; uint32_t d = g_render_frames_done ? g_render_frames_done : 1;
          dbglog(DBG_INFO, "RBENCH emission per drawn frame (whole run): inside %lu us over %lu draws, clipped %lu us over %lu draws\n",
                 (unsigned long)(g_draw_path_us[0] / d), (unsigned long)(g_draw_path_n[0] / d), (unsigned long)(g_draw_path_us[1] / d),
                 (unsigned long)(g_draw_path_n[1] / d)); }
        { extern uint64_t g_path_verts[3]; uint32_t d = g_render_frames_done ? g_render_frames_done : 1;
          dbglog(DBG_INFO, "RBENCH vertices per drawn frame (whole run): inside %lu, near plane %lu, other planes %lu\n",
                 (unsigned long)(g_path_verts[0] / d), (unsigned long)(g_path_verts[1] / d), (unsigned long)(g_path_verts[2] / d)); }
        { extern uint64_t g_tg_compose_us, g_tg_upload_us, g_tg_dirty_us; extern uint32_t g_tg_strips[2];
          dbglog(DBG_INFO, "RBENCH tilegen (whole run): compose %lu ms, upload %lu ms, dirty scan %lu ms, 32x32 blocks below %lu above %lu\n",
                 (unsigned long)(g_tg_compose_us / 1000), (unsigned long)(g_tg_upload_us / 1000), (unsigned long)(g_tg_dirty_us / 1000),
                 (unsigned long)(g_tg_strips[0] / 32), (unsigned long)(g_tg_strips[1] / 32)); }
    }
    t_exit = rt_time_us();
}
#elif defined(ECA_NO_RENDER)
void r3d_frame_trigger(void) {}
#else
#ifdef ECA_INPUT_SCRIPT
#include "play_script.h"   /* build/play_script.h: ECA_INPUT_SCRIPT_TEXT (eca-decomp/tools/play_script.py) */
#endif
#ifndef ECA_INPUT_SCRIPT
/* The Dreamcast controller as the arcade cabinet (read once per game frame):
     stick X        steering wheel (left = low)      R trigger   accelerator
     L trigger      brake                            Start       start
     Y              coin                             A           siren
     B              view change                      d-pad up / down   shift up / down
   Arcade buttons are active low: bank 0 bit 0 coin, bit 4 start; game buttons bit 0 view,
   bit 1 siren, bit 4 / 5 shift up / down. */
static void read_controller(void)
{
    extern uint8_t g_input_buttons, g_input_game, g_adc[8];
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    uint8_t buttons = 0xFF, game = 0xFF;
    if (!st) {
        g_input_buttons = buttons;
        g_input_game = game;
        g_adc[0] = 0x80; g_adc[1] = 0; g_adc[2] = 0;
        return;
    }
    if (st->buttons & CONT_Y) buttons &= ~1u;
    if (st->buttons & CONT_START) buttons &= ~(1u << 4);
    if (st->buttons & CONT_B) game &= ~1u;
    if (st->buttons & CONT_A) game &= ~(1u << 1);
    if (st->buttons & CONT_DPAD_UP) game &= ~(1u << 4);
    if (st->buttons & CONT_DPAD_DOWN) game &= ~(1u << 5);
    int steer = 128 + st->joyx;
    g_adc[0] = (uint8_t)(steer < 0 ? 0 : steer > 255 ? 255 : steer);
    g_adc[1] = (uint8_t)st->rtrig;
    g_adc[2] = (uint8_t)st->ltrig;
    g_input_buttons = buttons;
    g_input_game = game;
}
#endif
#ifdef ECA_AUTOPILOT   /* test drives along the route (headless): the Mac runner's driving bot */
#include "cpu.h"
#include "autopilot.h"
#endif
void r3d_frame_trigger(void)
{
#ifdef ECA_PACING
    { void pacing_trigger(uint32_t); pacing_trigger(g_r3d_frames); }
#endif
#ifdef ECA_PACETRACE
    pt_dump();
    pt_rec(5, g_r3d_frames);
#endif
#ifdef ECA_INPUT_SCRIPT
    rt_script_inputs(ECA_INPUT_SCRIPT_TEXT, g_r3d_frames);
#else
    read_controller();
#endif
#ifdef ECA_AUTOPILOT   /* as the Mac runner's script_inputs: the bot's controls over the script's */
    if (ap_driving) { g_adc[0] = ap_adc[0]; g_adc[1] = ap_adc[1]; g_adc[2] = ap_adc[2]; g_input_game &= ~ap_game_clear; }
    if (ap_selecting) g_adc[0] = 255;
    if (ap_no_start) g_input_buttons |= 1 << 4;
    { uint64_t t0 = timer_us_gettime64(); autopilot(g_r3d_frames); g_ap_us += timer_us_gettime64() - t0; }
#endif
    render_trigger();
}
#endif

static cpu_t cpu;
static void *game_thread(void *arg)
{
    (void)arg;
    rt_boot(&cpu);
    dbglog(DBG_ERROR, "main returned\n");
    return NULL;
}

#if defined(ECA_AUTOPILOT) || defined(ECA_SERIAL_KEEP)
/* Test builds: a serial writer that never turns the log off. KOS's (scif.c) gives up after 800,000
   polls of a full transmit FIFO and disables serial output for good; under a busy host (four
   emulators at once) a burst of status lines hit that, and the log went silent for the rest of the
   run while the game played on: it read as a lock-up at the stage 1 ending. This one waits up to
   200 ms per character and then drops only that character. (Release builds keep KOS's: on a console
   without a serial cable the first timeout turns output off.) */
#define KEEP_SCFTDR2 (*(volatile uint8_t *)0xFFE8000Cu)
#define KEEP_SCFSR2 (*(volatile uint16_t *)0xFFE80010u)
uint32_t g_serial_dropped;
static int keep_put(int c)
{
    if (!(KEEP_SCFSR2 & 0x20)) {
        const uint64_t t0 = timer_ms_gettime64();
        while (!(KEEP_SCFSR2 & 0x20))
            if (timer_ms_gettime64() - t0 > 200) { g_serial_dropped++; return 0; }
    }
    KEEP_SCFTDR2 = (uint8_t)c;
    KEEP_SCFSR2 &= 0xff9f;
    return 1;
}
static int keep_write_buffer(const uint8_t *data, int len, int xlat)
{
    int n = 0;
    while (len-- > 0) {
        const int c = *data++;
        if (xlat && c == '\n') n += keep_put('\r');
        n += keep_put(c);
    }
    return n;
}
static int keep_flush(void)
{
    const uint64_t t0 = timer_ms_gettime64();
    while (!(KEEP_SCFSR2 & 0x40) && timer_ms_gettime64() - t0 < 200) {}
    KEEP_SCFSR2 &= 0xffbf;
    return 0;
}
static dbgio_handler_t dbgio_keep;
static void serial_keep_install(void)
{
    extern dbgio_handler_t dbgio_scif;
    dbgio_keep = dbgio_scif;
    dbgio_keep.name = "ecascif";
    dbgio_keep.write_buffer = keep_write_buffer;
    dbgio_keep.flush = keep_flush;
    dbgio_add_handler(&dbgio_keep);
    if (dbgio_dev_select("ecascif") < 0) dbglog(DBG_ERROR, "serial: could not select the keep-alive writer\n");
}
#else
static inline void serial_keep_install(void) {}
#endif
int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    serial_keep_install();
    vid_set_mode(DM_640x480, PM_RGB565);
    memset(vram_s, 0, 640 * 480 * 2);
    bfont_draw_str(vram_s + 20 * 640 + 16, 640, 1, "Emergency Call Ambulance - recompiled, booting");
    rom_file[0] = fs_open("/cd/data/crom.bin", O_RDONLY);
    rom_file[1] = fs_open("/cd/data/bcrom.bin", O_RDONLY);
    rom_file[2] = fs_open("/cd/data/vrom.bin", O_RDONLY);
    if (rom_file[0] < 0 || rom_file[1] < 0) {
        bfont_draw_str(vram_s + 60 * 640 + 16, 640, 1, "missing /cd/data/crom.bin or bcrom.bin");
        for (;;) thd_sleep(1000);
    }
    { void snd_start(void); snd_start(); }   /* before the renderer: its model cache takes the sound RAM after the bank */
#ifndef ECA_BENCH
    render_start();   /* the benchmark does not render (and needs no model cache) */
#endif
    /* own stack, painted, so the status line can report its high-water mark */
    game_stack = memalign(32, GAME_STACK);
    if (game_stack) memset(game_stack, 0xA5, GAME_STACK);
#ifdef ECA_GAME_PRIO   /* the game thread above the renderer (KOS: lower runs first): drawing gets its idle time */
    kthread_attr_t attr = { .stack_size = GAME_STACK, .stack_ptr = game_stack, .prio = ECA_GAME_PRIO, .label = "game" };
#else
    kthread_attr_t attr = { .stack_size = GAME_STACK, .stack_ptr = game_stack, .label = "game" };
#endif
    game_thd = thd_create_ex(&attr, game_thread, NULL);
#ifdef ECA_TPROF
    tp_start(game_thd);
    { kthread_attr_t wa = { .stack_size = 8192, .prio = 1, .label = "watchdog" };
      thd_create_ex(&wa, watchdog_thread, NULL); }
#endif
    extern uint32_t g_midi_bytes;
    extern unsigned g_ram_pages_used;
    /* sampling profiler: g_where = the last loop back-edge the game executed */
#ifdef ECA_PCPROF
#define SAMP 8192   /* full profiles (64 KB of tables: profiling builds only) */
#else
#define SAMP 512
#endif
    static uint32_t samp_addr[SAMP], samp_n[SAMP];
    uint64_t next_report = timer_ms_gettime64() + 10000;
    uint64_t next_status = timer_ms_gettime64() + 500;
    for (;;) {
        thd_sleep(2);
#ifdef ECA_POLL_TIMER
        g_irq_line = 1;   /* the game's loops call irq_deliver (frame timing) */
#endif
        extern volatile uint32_t g_where, g_func;
#if defined(ECA_PCPROF)
        /* the game thread's saved SH-4 PC (it is preempted while this thread runs), in 64-byte bins;
           map offline with sh-elf-addr2line / nm */
#ifdef ECA_PCPROF_RENDER
        extern kthread_t *g_render_thd;
        uint32_t w = g_render_thd ? (g_render_thd->context.pc & ~63u) : 0;
        /* blocked: record what it waits on (odd values: the wait message's address) */
        if (g_render_thd && g_render_thd->state == STATE_WAIT && g_render_thd->wait_msg)
            w = (uint32_t)g_render_thd->wait_msg | 1;
#elif defined(ECA_PCPROF_PR)
        /* the return address (PR) instead: who called the leaf functions the PC profile shows (memcpy) */
        uint32_t w = game_thd ? (game_thd->context.pr & ~63u) : 0;
#else
        uint32_t w = game_thd ? (game_thd->context.pc & ~63u) : 0;
#endif
#elif defined(ECA_PROFILE)
        uint32_t w = g_func;
#else
        uint32_t w = g_where;
#endif
#if defined(ECA_RBENCH) && defined(ECA_PCPROF) && !defined(ECA_PCPROF_RENDER)
        {   /* render benchmark, game thread: only game code inside the measured window */
            extern volatile int g_rb_waiting;
            extern uint32_t g_r3d_frames;
#ifndef ECA_RBENCH_START
#define ECA_RBENCH_START 500
#endif
            if (g_rb_waiting || g_r3d_frames < ECA_RBENCH_START || g_r3d_frames > ECA_RBENCH) w = 0;
        }
        if (!w) goto skip_sample;
#endif
#if defined(ECA_RBENCH) && defined(ECA_PCPROF_RENDER)
        {   /* render benchmark: only while a frame renders, inside the measured window */
            extern int render_done(void);
            extern uint32_t g_r3d_frames;
#ifndef ECA_RBENCH_START
#define ECA_RBENCH_START 500
#endif
            if (render_done() || g_r3d_frames < ECA_RBENCH_START || g_r3d_frames > ECA_RBENCH) w = 0;
#ifdef ECA_PCPROF_SMALLVP
            { extern volatile int g_prof_small; if (!g_prof_small) w = 0; }
#endif
        }
        if (!w) goto skip_sample;
#endif
        uint32_t h = (w * 2654435761u) >> 18;
        for (int k = 0; k < SAMP; k++) {
            uint32_t i = (h + k) & (SAMP - 1);
            if (samp_addr[i] == w || samp_n[i] == 0) { samp_addr[i] = w; samp_n[i]++; break; }
        }
#if defined(ECA_RBENCH) && defined(ECA_PCPROF)
    skip_sample:
#endif
#if defined(ECA_PCPROF) && defined(ECA_RBENCH)
        static int final_done;
        { extern uint32_t g_r3d_frames;
          if (!final_done && g_r3d_frames > ECA_RBENCH) { final_done = 1; next_report = 0; } }
#endif
        if (timer_ms_gettime64() >= next_report) {
#ifdef ECA_PCPROF
            next_report += 60000;   /* one full dump per minute: every bin, "addr count" */
            uint32_t total = 0;
            for (int i = 0; i < SAMP; i++) total += samp_n[i];
            dbglog(DBG_INFO, "profile-all %lu\n", (unsigned long)total);
            for (int i = 0; i < SAMP; i++)
                if (samp_n[i]) {
                    if (samp_addr[i] & 1)
                        dbglog(DBG_INFO, "W %s %lu\n", (const char *)(samp_addr[i] & ~1u), (unsigned long)samp_n[i]);
                    else
                        dbglog(DBG_INFO, "P %08lX %lu\n", (unsigned long)samp_addr[i], (unsigned long)samp_n[i]);
                }
            dbglog(DBG_INFO, "profile-end\n");
#if defined(ECA_RBENCH)
            if (final_done == 1) { final_done = 2; dbglog(DBG_INFO, "profile-final\n"); }
#endif
#else
#ifdef ECA_PROFILE
            next_report += 10000;
            enum { TOP = 40 };
#else   /* the serial port is slow (see the status below): a short one a minute */
            next_report += 60000;
            enum { TOP = 12 };
#endif
            uint32_t total = 0;
            for (int i = 0; i < SAMP; i++) total += samp_n[i];
            dbglog(DBG_INFO, "profile (%lu samples):\n", (unsigned long)total);
            for (int r = 0; r < TOP; r++) {
                int best = -1;
                for (int i = 0; i < SAMP; i++) if (samp_n[i] && (best < 0 || samp_n[i] > samp_n[best])) best = i;
                if (best < 0) break;
                dbglog(DBG_INFO, "  %08lX %5.1f%%\n", (unsigned long)samp_addr[best], 100.0 * samp_n[best] / total);
                samp_n[best] = 0;
            }
#endif
            memset(samp_n, 0, sizeof samp_n);
            memset(samp_addr, 0, sizeof samp_addr);
        }
#ifdef ECA_TPROF
        tp_dump();
#endif
        g_main_beat++;
        if (timer_ms_gettime64() < next_status)
            continue;
        /* the status goes to the serial port, which waits on every character: at 22 lines every 500 ms it
           took ~30% of the CPU (KOS thread times, stage 1 drive). A few lines every ECA_STATUS_MS, the
           whole block every ECA_STATUS_FULL-th time. */
#ifndef ECA_STATUS_MS
#ifdef ECA_INPUT_SCRIPT
#define ECA_STATUS_MS 2000
#else
#define ECA_STATUS_MS 60000   /* release: nobody reads it (the serial port busy-waits: ~460 bytes a second cost 3.7% of the CPU at 2 s) */
#endif
#endif
#ifndef ECA_STATUS_FULL
#define ECA_STATUS_FULL 15
#endif
        next_status += ECA_STATUS_MS;
        static unsigned status_n;
        int full = status_n++ % ECA_STATUS_FULL == 0;
        char line[128];
        extern volatile uint32_t g_where, g_func;
        extern uint32_t g_irq_calls, g_irq_delivered, g_irq_sound, g_vbl_forced, g_vbl_forced_at;
        extern uint32_t g_waits, g_wait_vbl; extern uint64_t g_wait_us, g_wait_after_us, g_ahead_us; extern uint32_t g_ahead_n, g_polls_sync;
        {   /* CPU time per thread (KOS, ms), cumulative: where Dreamcast time goes (tools: cputime) */
            memset(ct_ms, 0, sizeof ct_ms);
            thd_each(ct_add, NULL);
            dbglog(DBG_INFO, "cpu ms: now %lu game %lu render %lu loader %lu main %lu idle %lu other %lu stall %lu autopilot %lu\n",
                   (unsigned long)timer_ms_gettime64(), (unsigned long)ct_ms[0], (unsigned long)ct_ms[1], (unsigned long)ct_ms[2],
                   (unsigned long)ct_ms[3], (unsigned long)ct_ms[4], (unsigned long)ct_ms[5], (unsigned long)(g_stall_us / 1000),
                   (unsigned long)(g_ap_us / 1000));
        }
#ifdef ECA_SKIP_DRAW
        { extern uint32_t g_nodraw_steps, g_nodraw_handlers, g_render_nodraw, g_r3d_frames;
          dbglog(DBG_INFO, "skipdraw steps %lu handlers %lu frames %lu at Real3D %lu\n", (unsigned long)g_nodraw_steps,
                 (unsigned long)g_nodraw_handlers, (unsigned long)g_render_nodraw, (unsigned long)g_r3d_frames); }
#endif
        { extern uint32_t g_irq_bank_changes;
          if (g_irq_bank_changes) dbglog(DBG_INFO, "irq bank changes %lu\n", (unsigned long)g_irq_bank_changes); }
        { extern uint32_t memo16788_hits __attribute__((weak)), memo16788_misses __attribute__((weak));
          if (&memo16788_hits && &memo16788_misses)   /* decomp/hand/00016788.final.c: the matrix memo */
              dbglog(DBG_INFO, "memo 16788 hits %lu misses %lu\n", (unsigned long)memo16788_hits,
                     (unsigned long)memo16788_misses); }
        { extern uint32_t bee88_hits __attribute__((weak)), bee88_misses __attribute__((weak));
          if (&bee88_hits && &bee88_misses && full)   /* decomp/hand/000BEE88.final.c: the projection setup cache */
              dbglog(DBG_INFO, "memo BEE88 hits %lu misses %lu\n", (unsigned long)bee88_hits, (unsigned long)bee88_misses); }
#ifdef ECA_COUNT_MEM
        { extern uint32_t g_memacc_r, g_memacc_w, g_r3d_frames;
          dbglog(DBG_INFO, "memacc r %lu w %lu at Real3D %lu\n", (unsigned long)g_memacc_r, (unsigned long)g_memacc_w, (unsigned long)g_r3d_frames); }
#endif
#ifdef ECA_COUNT_CALLS
        { extern uint32_t g_calls, g_irq_calls, g_r3d_frames;
          dbglog(DBG_INFO, "calls %lu irq-polls %lu at Real3D %lu\n", (unsigned long)g_calls, (unsigned long)g_irq_calls, (unsigned long)g_r3d_frames); }
#endif
        if (full) dbglog(DBG_INFO, "ahead %lu times, %lu ms; sync polls %lu\n", (unsigned long)g_ahead_n, (unsigned long)(g_ahead_us / 1000), (unsigned long)g_polls_sync);
        if (full) dbglog(DBG_INFO, "vblank forced %lu (last at %08lX) waits %lu vbl-in-wait %lu wait ms %lu after vbl ms %lu\n", (unsigned long)g_vbl_forced,
               (unsigned long)g_vbl_forced_at, (unsigned long)g_waits, (unsigned long)g_wait_vbl, (unsigned long)(g_wait_us / 1000), (unsigned long)(g_wait_after_us / 1000));
        if (full) dbglog(DBG_INFO, "where %08lX func %08lX irq calls %lu delivered %lu (sound %lu)\n", (unsigned long)g_where,
               (unsigned long)g_func, (unsigned long)g_irq_calls, (unsigned long)g_irq_delivered, (unsigned long)g_irq_sound);
        snprintf(line, sizeof line, "frames %lu  Real3D %lu  MIDI %lu  RAM pages %u  ROM misses %lu   ",
                 (unsigned long)g_frames, (unsigned long)g_r3d_frames, (unsigned long)g_midi_bytes, g_ram_pages_used,
                 (unsigned long)cache_misses);
        extern uint32_t g_render_polys, g_render_nodes, g_render_us, g_vrom_loads, g_render_culled, g_render_dropped, g_vrom_l2hits, g_vrom_l3hits;
        extern uint64_t g_t_disc, g_t_pvrwait, g_t_render;
        { extern uint32_t g_vp_draws[16], g_vp_info[16], g_vp_count, g_vp_culled[16];
          char vb[256]; int o = 0;
          for (unsigned k = 0; k < g_vp_count && k < 16; k++)
              o += snprintf(vb + o, sizeof vb - o, " [pri %lu %lux%lu draws %lu culled %lu]", (unsigned long)(g_vp_info[k] & 15),
                            (unsigned long)((g_vp_info[k] >> 4) & 0xFFF), (unsigned long)((g_vp_info[k] >> 16) & 0xFFF),
                            (unsigned long)g_vp_draws[k], (unsigned long)g_vp_culled[k]);
          if (full) dbglog(DBG_INFO, "viewports:%s\n", vb); }
        if (full) dbglog(DBG_INFO, "game ROM stall %lu ms over %lu misses (CROM %lu, banked %lu)\n", (unsigned long)(g_stall_us / 1000),
               (unsigned long)cache_misses, (unsigned long)g_rom_miss_region[0], (unsigned long)g_rom_miss_region[1]);
        { extern uint32_t g_pop_frames, g_pop_bad, g_pop_models, g_pop_tex, g_pop_groups, g_render_held, g_flick_tex, g_flick_models;
          dbglog(DBG_INFO, "popin: drawn %lu, incomplete %lu, models missing %lu, textures missing %lu of %lu groups, held %lu; "
                 "flicker: models %lu, textures %lu\n",
                 (unsigned long)g_pop_frames, (unsigned long)g_pop_bad, (unsigned long)g_pop_models, (unsigned long)g_pop_tex,
                 (unsigned long)g_pop_groups, (unsigned long)g_render_held, (unsigned long)g_flick_models, (unsigned long)g_flick_tex); }
        { extern uint32_t g_tex_generation, g_tex_ring_live, g_tex_live_reuse, g_tex_rom_uploads;
          if (full) dbglog(DBG_INFO, "texture uploads %lu (%lu streamed from the banked ROM; ring collisions %lu, forced reuse %lu)\n",
                 (unsigned long)g_tex_generation, (unsigned long)g_tex_rom_uploads, (unsigned long)g_tex_ring_live,
                 (unsigned long)g_tex_live_reuse); }
        { extern uint32_t g_route_requests, g_route_node, g_route_window_kb, g_route_ahead, g_route_blk[4], g_tex_pf_loads, g_route_miss[4];
          if (g_route_node != 0xFFFFFFFFu)
              dbglog(DBG_INFO, "route: stage %lu leg %lu node %lu, window %lu KB (%lu nodes ahead), %lu prefetched so far (%lu textures); held for demand %lu queue %lu keys %lu memory %lu; missing: loading %lu, before window %lu, in it %lu, after it %lu\n",
                     (unsigned long)(g_route_node >> 16) + 1, (unsigned long)((g_route_node >> 12) & 15), (unsigned long)(g_route_node & 0xFFF), (unsigned long)g_route_window_kb,
                     (unsigned long)g_route_ahead, (unsigned long)g_route_requests, (unsigned long)g_tex_pf_loads, (unsigned long)g_route_blk[0], (unsigned long)g_route_blk[1],
                     (unsigned long)g_route_blk[2], (unsigned long)g_route_blk[3], (unsigned long)g_route_miss[0], (unsigned long)g_route_miss[1],
                     (unsigned long)g_route_miss[2], (unsigned long)g_route_miss[3]); }
        { extern uint32_t g_tg_writes[5], g_tg_regwrites;
          if (full) dbglog(DBG_INFO, "tilegen writes: patterns %lu mask %lu linescroll %lu names %lu palette %lu regs %lu\n",
                 (unsigned long)g_tg_writes[0], (unsigned long)g_tg_writes[1], (unsigned long)g_tg_writes[2],
                 (unsigned long)g_tg_writes[3], (unsigned long)g_tg_writes[4], (unsigned long)g_tg_regwrites); }
        { extern uint32_t g_scene_loads, g_scene_bytes, g_scene_ms, g_bulk_reads, g_bulk_us;
          if (full) dbglog(DBG_INFO, "scene loads %lu, %lu KB, %lu ms (%lu reads, %lu ms reading)\n", (unsigned long)g_scene_loads,
                 (unsigned long)(g_scene_bytes / 1024), (unsigned long)g_scene_ms, (unsigned long)g_bulk_reads,
                 (unsigned long)(g_bulk_us / 1000)); }
        { extern uint32_t g_mp_loaded, g_mp_requested;
          extern uint32_t g_mp_notfound, g_pages_taken;
#ifdef ECA_RAM_SPARSITY   /* diagnostics: how much of the allocated game RAM pages holds data, by 4 KB piece */
          if (full) {
              extern uint8_t *g_ram_pages[128];
              extern uint8_t g_zero_page[];
              unsigned pages[2] = { 0, 0 }, used[2] = { 0, 0 };   /* [0] outside the pre-allocated blocks, [1] inside */
              for (int pg = 0; pg < 128; pg++) {
                  if (g_ram_pages[pg] == g_zero_page) continue;
                  const int in = pg < 0x20 || (pg >= 0x39 && pg < 0x47);
                  pages[in]++;
                  const uint32_t *w = (const uint32_t *)g_ram_pages[pg];
                  for (int c = 0; c < 16; c++) {
                      uint32_t any = 0;
                      for (int i = 0; i < 1024 && !any; i++) any |= w[c * 1024 + i];
                      used[in] += any != 0;
                  }
              }
              dbglog(DBG_INFO, "RAM sparsity: outside %u pages, %u of %u 4 KB pieces hold data; blocks %u pages, %u of %u\n",
                     pages[0], used[0], pages[0] * 16, pages[1], used[1], pages[1] * 16);
          }
#endif
          { extern uint32_t g_ram_released;
            if (g_ram_released && full) dbglog(DBG_INFO, "game RAM pages released from the game's free heap: %lu (%d spare)\n",
                                               (unsigned long)g_ram_released, n_spare); }
#ifdef ECA_SKIP_DRAW
          if (full) { extern uint32_t g_skin_packed, g_skin_dropped, g_skin_flushed;
            dbglog(DBG_INFO, "character meshes: packed late %lu, dropped %lu, run before their memory was freed %lu\n",
                   (unsigned long)g_skin_packed, (unsigned long)g_skin_dropped, (unsigned long)g_skin_flushed); }
#endif
#ifdef ECA_MVICTIM
          if (full) { extern uint32_t g_mv_saved, g_mv_hits, g_mv_stale, g_mv_us, g_mv_kept, g_mv_scene, g_mv_ahead;
            dbglog(DBG_INFO, "model victim cache: saved %lu (already there %lu), back %lu (stage loads %lu, ahead %lu), stale %lu, %lu ms copying\n",
                   (unsigned long)g_mv_saved, (unsigned long)g_mv_kept, (unsigned long)g_mv_hits, (unsigned long)g_mv_scene,
                   (unsigned long)g_mv_ahead, (unsigned long)g_mv_stale, (unsigned long)(g_mv_us / 1000)); }
#endif
          extern uint32_t g_pages_reclaimed, g_tex_reclaimed;
          if (g_pages_taken || g_pages_reclaimed) if (full)
              dbglog(DBG_INFO, "game RAM pages taken from the model cache: %lu, from freed texture copies: %lu (%lu copies freed)\n",
                     (unsigned long)g_pages_taken, (unsigned long)g_pages_reclaimed, (unsigned long)g_tex_reclaimed);
          if (full) dbglog(DBG_INFO, "model pack: %lu requested, %lu loaded, %lu lookups not in the pack\n", (unsigned long)g_mp_requested,
                 (unsigned long)g_mp_loaded, (unsigned long)g_mp_notfound); }
        { extern uint32_t g_tp_loaded, g_tp_missing;
          if (full) dbglog(DBG_INFO, "texture pack: %lu loaded, %lu lookups missed\n", (unsigned long)g_tp_loaded, (unsigned long)g_tp_missing); }
        { extern uint32_t g_tv_nfree, g_tv_evict, g_tv_nofit, g_tex_cv_aborts;
          if (full) dbglog(DBG_INFO, "texture video RAM: %lu KB free, %lu evicted to make room, %lu times nothing could go; "
                           "conversions stopped for source data %lu\n", (unsigned long)(g_tv_nfree / 2), (unsigned long)g_tv_evict,
                           (unsigned long)g_tv_nofit, (unsigned long)g_tex_cv_aborts); }
        extern uint32_t g_ws_last, g_ws_max, g_ws_models_last, g_cv_deferred, g_ld_requests, g_ld_loads;
        { extern uint64_t g_vr_lockwait_us, g_vr_read_us; extern uint32_t g_vr_reads, g_vr_bytes;
          if (full) dbglog(DBG_INFO, "VROM reads %lu (%lu KB): lock wait %lu ms, read %lu ms\n", (unsigned long)g_vr_reads,
                 (unsigned long)(g_vr_bytes / 1024), (unsigned long)(g_vr_lockwait_us / 1000), (unsigned long)(g_vr_read_us / 1000)); }
        if (full) dbglog(DBG_INFO, "conversions deferred %lu, loader requests %lu, loads %lu\n", (unsigned long)g_cv_deferred,
               (unsigned long)g_ld_requests, (unsigned long)g_ld_loads);
        if (full) dbglog(DBG_INFO, "frame working set %lu KB in %lu models (max %lu KB)\n", (unsigned long)(g_ws_last / 1024),
               (unsigned long)g_ws_models_last, (unsigned long)(g_ws_max / 1024));
        extern uint32_t g_cv_models, g_cv_us, g_cv_overflow, g_mc_bytes, g_mc_evict, g_walk_us, g_tex_converted, g_cv_changed;
        dbglog(DBG_INFO, "models converted %lu (%lu ms, %lu key overflows, %lu polygons changed under conversion), cache %lu KB, evicted %lu; last walk %lu us; textures converted %lu\n",
               (unsigned long)g_cv_models, (unsigned long)(g_cv_us / 1000), (unsigned long)g_cv_overflow, (unsigned long)g_cv_changed,
               (unsigned long)(g_mc_bytes / 1024), (unsigned long)g_mc_evict, (unsigned long)g_walk_us, (unsigned long)g_tex_converted);
        if (full) {
            extern uint32_t g_snd_cmds, g_snd_streams, g_snd_refills, g_snd_late, g_snd_refill_max_us, g_snd_steals;
            dbglog(DBG_INFO, "sound: commands %lu, streams %lu (cut short %lu), refills %lu (late %lu, longest %lu ms)\n",
                   (unsigned long)g_snd_cmds, (unsigned long)g_snd_streams, (unsigned long)g_snd_steals, (unsigned long)g_snd_refills,
                   (unsigned long)g_snd_late, (unsigned long)(g_snd_refill_max_us / 1000));
        }
        if (full) dbglog(DBG_INFO, "VROM L3 hits %lu, L2 hits %lu, VRAM free %lu KB; render total %lu ms, disc %lu ms, pvr wait %lu ms\n", (unsigned long)g_vrom_l3hits, (unsigned long)g_vrom_l2hits,
               (unsigned long)(pvr_mem_available() / 1024), (unsigned long)(g_t_render / 1000), (unsigned long)(g_t_disc / 1000), (unsigned long)(g_t_pvrwait / 1000));
        struct mallinfo mi = mallinfo();
        { uint32_t lo, hi, po; r3d_mem_stats(&lo, &hi, &po);
          uint32_t used = 0;
          if (game_stack) { uint32_t k = 0; while (k < GAME_STACK && game_stack[k] == 0xA5) k++; used = GAME_STACK - k; }
          if (full) dbglog(DBG_INFO, "game stack used %lu KB\n", (unsigned long)(used / 1024));
#if defined(ECA_AUTOPILOT) || defined(ECA_SERIAL_KEEP)
          if (full && g_serial_dropped) dbglog(DBG_INFO, "serial: %lu characters dropped (transmit FIFO full 200 ms)\n", (unsigned long)g_serial_dropped);
#endif
          if (full) dbglog(DBG_INFO, "mem: Real3D pages lo %lu hi %lu poly %lu, texture upload data %lu KB, RAM pages %u, sbrk top %08lX\n",
                 (unsigned long)lo, (unsigned long)hi, (unsigned long)po, (unsigned long)(g_tex_data_bytes / 1024), g_ram_pages_used,
                 (unsigned long)(uint32_t)sbrk(0)); }
        if (full) dbglog(DBG_INFO, "heap used %lu KB, arena %lu KB\n", (unsigned long)(mi.uordblks / 1024), (unsigned long)(mi.arena / 1024));
        { extern uint32_t g_render_held, g_render_frames_done;
          extern volatile uint32_t g_rstage, g_rdi, g_rg, g_rgroups;
          if (full) dbglog(DBG_INFO, "render passes: drawn %lu held %lu (stage %lu draw %lu group %lu/%lu)\n", (unsigned long)g_render_frames_done,
                 (unsigned long)g_render_held, (unsigned long)g_rstage, (unsigned long)g_rdi, (unsigned long)g_rg, (unsigned long)g_rgroups); }
        extern uint32_t g_vert_limit_hits, g_vert_max;
        dbglog(DBG_INFO, "%s render %lu polys %lu nodes (%lu culled) %lu ms vrom loads %lu dropped %lu vlimit %lu vmax %lu\n", line, (unsigned long)g_render_polys,
               (unsigned long)g_render_nodes, (unsigned long)g_render_culled, (unsigned long)(g_render_us / 1000), (unsigned long)g_vrom_loads, (unsigned long)g_render_dropped,
               (unsigned long)g_vert_limit_hits, (unsigned long)g_vert_max);
    }
}
