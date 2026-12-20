/* Dreamcast renderer for the live Real3D scene.
 *
 * At each frame trigger the game has left a complete scene in culling RAM: a viewport chain from
 * culling address 0x800000, culling nodes with translations or matrix-table references, pointer
 * lists and LOD tables, and models in VROM (>= 0x100000) or polygon RAM. This walks it the way
 * eca-decomp/tools/r3drender.py does (Supermodel's New3D rules) and queues each model with its matrix.
 * Models are converted once into PVR strips grouped by texture and kept in a RAM cache; the
 * queued draws are then sent list by list (opaque, punch-through, translucent) with one ftrv per
 * vertex, as in dc/viewer. Priority layers get separate 1/w ranges.
 */
#include <kos.h>
#include <dc/spu.h>
#include <dc/matrix.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <unistd.h>
#include "hw.h"
#include "rt.h"

#define NEAR_Z (1.0f / 16.0f)
static int r_inited;
#ifdef ECA_NO_2D
static const int getenv_tg_off = 1;
#else
static const int getenv_tg_off = 0;
#endif
#ifdef ECA_VPLOG   /* diagnostics: the small viewports' models and textures at one frame */
#ifndef ECA_VPLOG_FRAME
#define ECA_VPLOG_FRAME 3000
#endif
static int vplog_done;
#endif
volatile uint32_t g_rstage, g_rdi, g_rg, g_rgroups;   /* where render_frame is (status line) */
uint32_t g_render_frames_done, g_render_polys, g_render_nodes, g_render_us, g_walk_us, g_render_held, g_tg_us, g_emit_us, g_check_us, g_rtt_us;

static inline float f32(uint32_t w)
{
    union { uint32_t u; float f; } x = { w };
    return x.f;
}

/* culling memory word at Real3D culling address a (word index) */
/* high culling RAM (the per-frame scene) is snapshotted at the frame trigger; the render thread
   draws from the snapshot while the game builds the next frame */
static uint32_t *snap_hi[16];
static inline uint32_t cull(uint32_t a)
{
    a &= 0xFFFFFF;
    if (a >= 0x800000 && a < 0x840000) {
        uint32_t i = a & 0x3FFFF;
        const uint32_t *p = snap_hi[i >> 14];
        return p ? p[i & 16383] : 0;
    }
    if (a < 0x100000)
        return r3d_word(0, a);
    return 0;
}

/* n consecutive culling words at a as a pointer when they lie in one page (the scene walk reads
   whole nodes and matrices), else NULL (read them with cull()) */
static inline const uint32_t *cull_ptr(uint32_t a, uint32_t n)
{
    a &= 0xFFFFFF;
    if (a >= 0x800000 && a < 0x840000) {
        uint32_t i = a & 0x3FFFF;
        const uint32_t *p = snap_hi[i >> 14];
        return p && (i & 16383) + n <= 16384 ? p + (i & 16383) : NULL;
    }
    if (a < 0x100000 && (a & 16383) + n <= 16384)
        return r3d_page(0, a >> 14) + (a & 16383);
    return NULL;
}

/* model memory word: polygon RAM below 0x100000, VROM above (64 MB, through the ROM page cache) */
/* VROM: its own cache of 4 KB blocks (model data is scattered; 64 KB pages thrash) */
#define VBLK_SHIFT 12
#define VBLK_COUNT 32    /* 128 KB: fallback conversion (models outside the pack) and texture uploads read VROM */
/* blocks 0-16383: VROM (64 MB); 16384-32767: the banked CROM (64 MB), for texture uploads the game
   streams from it (rt_vrom_read reads /cd/data/bcrom.bin past 64 MB) */
#define VBLK_TOTAL 32768
#define VBLK_ROM 16384
static uint32_t *vblk_data[VBLK_COUNT];
static uint32_t vblk_id[VBLK_COUNT], vblk_last[VBLK_COUNT], vclock;
static int16_t vslot[VBLK_TOTAL];   /* block (4 KB) -> cache slot + 1, 0 if not cached */
uint32_t g_vrom_loads;
uint32_t *rt_vrom_read(uint32_t byte_offset, uint32_t *dst, uint32_t bytes);   /* platform */

/* Lower cache levels for VROM blocks. A disc seek costs ~10-100 ms; copying 4 KB from video RAM
   takes ~0.1 ms and from sound RAM (what the sound leaves: sound.c) ~0.5 ms. The scene's model
   working set (1.4-2.1 MB in Real3D format, more in 4 KB blocks) does not fit main RAM.
   Level 2 is spare PVR video RAM, level 3 sound RAM; blocks evicted from level 2 move down.
   Disc misses read ahead up to 8 contiguous blocks (models are stored contiguously). */
#define RA_BLOCKS 8
#define LV_MAX 768
typedef struct {
    int count;
    uint8_t *vram;          /* level 2: VRAM pointer */
    uintptr_t aica;         /* level 3: sound RAM offset */
    int16_t slot[VBLK_TOTAL];   /* block -> index + 1 */
    uint32_t id[LV_MAX];    /* block + 1, 0 = free */
    uint32_t last[LV_MAX];
} level_t;
static level_t lv2, lv3;
#ifdef ECA_MVICTIM
static uintptr_t mv_base;      /* the model victim cache's ring in sound RAM (see mv_save) */
static uint32_t mv_len, mv_wp;
#endif
static uint32_t *ra_buf;
uint32_t g_vrom_l2hits, g_vrom_l3hits;
uint64_t g_t_disc, g_t_pvrwait, g_t_render;
uint64_t g_sum_walk, g_sum_check, g_sum_emit, g_sum_tg, g_sum_finish, g_sum_verts, g_sum_strips, g_sum_draws;   /* render stage totals, us (ECA_RBENCH) */

static void lv_read(level_t *L, int i, uint32_t *dst)
{
    if (L->vram) memcpy(dst, L->vram + ((size_t)i << VBLK_SHIFT), 1 << VBLK_SHIFT);
    else spu_memread(dst, L->aica + ((uintptr_t)i << VBLK_SHIFT), 1 << VBLK_SHIFT);
}
static void lv_write(level_t *L, int i, const uint32_t *src)
{
    if (L->vram) memcpy(L->vram + ((size_t)i << VBLK_SHIFT), src, 1 << VBLK_SHIFT);
    else spu_memload(L->aica + ((uintptr_t)i << VBLK_SHIFT), src, 1 << VBLK_SHIFT);
}
/* store a block (the least recently used one makes room; level 2 demotes it to level 3) */
static void lv_put(level_t *L, uint32_t blk, const uint32_t *src)
{
    if (!L->count || L->slot[blk]) { if (L->count && L->slot[blk]) L->last[L->slot[blk] - 1] = vclock; return; }
    int i = 0;
    for (int k = 0; k < L->count; k++) {
        if (!L->id[k]) { i = k; break; }
        if (L->last[k] < L->last[i]) i = k;
    }
    if (L->id[i]) {
        uint32_t old = L->id[i] - 1;
        L->slot[old] = 0;
        if (L == &lv2 && lv3.count && !lv3.slot[old]) {   /* demote to level 3 */
            static uint32_t tmp[1 << (VBLK_SHIFT - 2)];
            lv_read(L, i, tmp);
            lv_put(&lv3, old, tmp);
        }
    }
    L->id[i] = blk + 1;
    L->slot[blk] = (int16_t)(i + 1);
    L->last[i] = vclock;
    lv_write(L, i, src);
}

/* a block for the levels: level 2 when it has room, else straight to level 3 */
static void lv_put2(uint32_t blk, const uint32_t *src) { lv_put(lv2.count ? &lv2 : &lv3, blk, src); }

static void levels_init(void)
{
#ifndef LV2_BLOCKS   /* none by default: its 1 MB went to the vertex buffers (VBUF_BYTES); it had ~200 hits a drive */
#define LV2_BLOCKS 0
#endif
    for (int n = LV2_BLOCKS; n >= 64 && !lv2.vram; n -= 64) {   /* up to LV2_BLOCKS x 4 KB of VRAM; textures get the rest */
        lv2.vram = (uint8_t *)pvr_mem_malloc((size_t)n << VBLK_SHIFT);
        if (lv2.vram) lv2.count = n;
    }
    /* sound RAM after the sound's rings and resident bank (sound.c): without it a scene's model data
       does not fit and big models' blocks evict each other before their conversion completes */
    extern uint32_t snd_ram_end(void);
    lv3.aica = snd_ram_end();
    lv3.count = (int)((0x200000 - lv3.aica) >> VBLK_SHIFT);
#ifdef ECA_MVICTIM
#ifndef MV_LV3_BLOCKS
#define MV_LV3_BLOCKS 32   /* the VROM cache keeps 128 KB (fallback conversions, VROM texture uploads) */
#endif
    if (lv3.count > MV_LV3_BLOCKS) {
        mv_base = lv3.aica + ((uintptr_t)MV_LV3_BLOCKS << VBLK_SHIFT);
        mv_len = (uint32_t)(0x200000 - mv_base) & ~31u;
        lv3.count = MV_LV3_BLOCKS;
    }
    dbglog(DBG_INFO, "model victim cache: %lu KB of sound RAM\n", (unsigned long)(mv_len / 1024));
#endif
    if (lv3.count > LV_MAX) lv3.count = LV_MAX;
    ra_buf = memalign(32, RA_BLOCKS << VBLK_SHIFT);
    if (!ra_buf) lv2.count = lv3.count = 0;
    dbglog(DBG_INFO, "VROM cache levels: %d blocks in VRAM, %d in sound RAM; %lu KB VRAM left\n", lv2.count, lv3.count,
           (unsigned long)(pvr_mem_available() / 1024));
}

/* Disc reads for model conversion happen on a loader thread: while vrom_nodisc is set, a block
   that is in no cache level is requested and a zero block returned (cv_missing set), and the
   model is drawn a frame or two later instead of stalling the renderer. Levels 2 and 3 are
   shared with the loader under lv_lock. */
static mutex_t lv_lock = MUTEX_INITIALIZER;
static int vrom_nodisc, cv_missing;
static semaphore_t ld_sem = SEM_INITIALIZER(0);
/* one read buffer for the loader thread's texture, model and scene reads (they run one at a time):
   whole 2 KB sectors, so the drive DMAs straight into it */
#define LD_BOUNCE 65536u
static uint8_t ld_bounce[LD_BOUNCE + 4096] __attribute__((aligned(32)));
static void tq_service(void);
static void mq_service(void);
static int queues_pending(void);
static int bulk_pending(void);
static void bulk_service(void);
extern volatile int g_game_wants_disc;   /* dc_main.c */
extern volatile int g_snd_wants_disc;    /* sound.c: a stream refill is waiting (half a ring: ~1 s to spare) */
/* before each read the loader steps aside for the game's blocking ROM reads and for sound refills
   (a KOS mutex does not hand the drive to a waiting thread: a scene load's run of reads would
   hold it to the end) */
#define DISC_YIELD() do { while (g_game_wants_disc || g_snd_wants_disc) thd_sleep(1); } while (0)
static uint16_t ld_ring[256];
static volatile uint32_t ld_head, ld_tail;
static uint8_t ld_pending[VBLK_TOTAL / 8];
uint32_t g_ld_requests, g_ld_loads;
static void ld_request(uint32_t blk)
{
    if (ld_pending[blk >> 3] & (1 << (blk & 7))) return;
    if (ld_head - ld_tail >= 256) return;   /* full: asked again next frame */
    ld_pending[blk >> 3] |= (uint8_t)(1 << (blk & 7));
    ld_ring[ld_head & 255] = (uint16_t)blk;
    ld_head++;
    g_ld_requests++;
    sem_signal(&ld_sem);
}
/* VROM blocks in first-use order (tools/assetorder.py): /cd/data/vrom_ordered.bin and .map */
#define ORD_RA 16   /* blocks per read: 64 KB, the next ones the game will need */
static file_t ord_file = -1;
static uint16_t *ord_blk;          /* file position -> VROM block */
static uint16_t *ord_pos;          /* VROM block -> file position + 1 (0: not in the file) */
static uint32_t ord_count;
static void ordered_init(void)
{
    file_t f = fs_open("/cd/data/vrom_ordered.map", O_RDONLY);
    uint32_t hdr[2];
    if (f < 0) return;
    if (fs_read(f, hdr, 8) == 8 && hdr[0] == 0x4D4F5645u) {   /* "EVOM" */
        ord_blk = malloc(hdr[1] * 2);
        ord_pos = calloc(16384, 2);
        if (ord_blk && ord_pos && fs_read(f, ord_blk, hdr[1] * 2) == (ssize_t)(hdr[1] * 2)) {
            ord_count = hdr[1];
            for (uint32_t k = 0; k < ord_count; k++) ord_pos[ord_blk[k] & 16383] = (uint16_t)(k + 1);
            ord_file = fs_open("/cd/data/vrom_ordered.bin", O_RDONLY);
        }
    }
    fs_close(f);
    dbglog(DBG_INFO, "VROM in first-use order: %lu blocks%s\n", (unsigned long)ord_count, ord_file < 0 ? " (file missing)" : "");
}
static int cmp_u64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

uint32_t g_lt_max[3];   /* longest texture / model / VROM pass, us (scene-load diagnostics) */
static void *loader_thread(void *arg)
{
    (void)arg;
    uint32_t *buf = (uint32_t *)ld_bounce;   /* DMA target, shared (ORD_RA blocks = 64 KB) */
    _Static_assert((ORD_RA << VBLK_SHIFT) <= LD_BOUNCE, "ordered read-ahead exceeds the loader buffer");
    static uint64_t batch[256];   /* sort key << 16 | block: ordered-file position + 1, else 0x10000 + block */
    for (;;) {
        if (!queues_pending() && ld_tail == ld_head)
            sem_wait(&ld_sem);
        else
            while (sem_trywait(&ld_sem) == 0) {}   /* already busy: drop extra wake-ups */
        bulk_service();   /* a scene load runs to completion: the game is held for it */
        uint64_t lt0 = timer_us_gettime64();
        tq_service();   /* textures: few and small, and frames wait on them */
        uint64_t lt1 = timer_us_gettime64();
        mq_service();
        uint64_t lt2 = timer_us_gettime64();
        if (lt1 - lt0 > g_lt_max[0]) g_lt_max[0] = (uint32_t)(lt1 - lt0);
        if (lt2 - lt1 > g_lt_max[1]) g_lt_max[1] = (uint32_t)(lt2 - lt1);
        /* every pending request, in disc order: ordered-file position, then raw VROM */
        int nb = 0;
        while (ld_tail != ld_head && nb < 256) {
            uint32_t blk = ld_ring[ld_tail & 255];
            uint32_t pos = ord_pos && ord_file >= 0 && blk < VBLK_ROM ? ord_pos[blk] : 0;
            batch[nb++] = (uint64_t)(pos ? pos : 0x10000u + blk) << 16 | blk;
            ld_tail++;
        }
        qsort(batch, nb, sizeof batch[0], cmp_u64);
        uint64_t lt3 = timer_us_gettime64();
        for (int r = 0; r < nb; r++) {
            uint32_t blk = (uint32_t)(batch[r] & 0xFFFF), key = (uint32_t)(batch[r] >> 16);
            mutex_lock(&lv_lock);
            int have = lv2.slot[blk] || lv3.slot[blk];
            mutex_unlock(&lv_lock);
            if (!have) {
                DISC_YIELD();
                uint64_t t0 = timer_us_gettime64();
                if (key < 0x10000u && ord_file >= 0) {   /* from the ordered file: this block and the ones needed next */
                    uint32_t pos = key - 1, n = ord_count - pos < ORD_RA ? ord_count - pos : ORD_RA;
                    fs_seek(ord_file, (off_t)pos << VBLK_SHIFT, SEEK_SET);
                    ssize_t got = fs_read(ord_file, buf, n << VBLK_SHIFT);
                    n = got > 0 ? (uint32_t)got >> VBLK_SHIFT : 0;
                    mutex_lock(&lv_lock);
                    for (uint32_t k = 0; k < n; k++) {
                        uint32_t b = ord_blk[pos + k] & 16383;
                        if (!lv2.slot[b] && !lv3.slot[b])
                            lv_put2(b, buf + (k << (VBLK_SHIFT - 2)));
                    }
                    mutex_unlock(&lv_lock);
                } else {
                    int n = 1;
                    mutex_lock(&lv_lock);
                    uint32_t end = blk < VBLK_ROM ? VBLK_ROM : VBLK_TOTAL;   /* reads stay in one file */
                    while (n < RA_BLOCKS && blk + n < end && !lv2.slot[blk + n] && !lv3.slot[blk + n]) n++;
                    mutex_unlock(&lv_lock);
                    rt_vrom_read(blk << VBLK_SHIFT, buf, (uint32_t)n << VBLK_SHIFT);
                    mutex_lock(&lv_lock);
                    for (int k = 0; k < n; k++)
                        if (!lv2.slot[blk + k] && !lv3.slot[blk + k])
                            lv_put2(blk + k, buf + (k << (VBLK_SHIFT - 2)));
                    mutex_unlock(&lv_lock);
                }
                g_t_disc += timer_us_gettime64() - t0;
                g_ld_loads++;
            }
            ld_pending[blk >> 3] &= (uint8_t)~(1 << (blk & 7));
        }
        { uint64_t d = timer_us_gettime64() - lt3; if (d > g_lt_max[2]) g_lt_max[2] = (uint32_t)d; }
    }
    return NULL;
}

static const uint32_t *vrom_block(uint32_t blk)
{
    static const uint32_t zero_block[1 << (VBLK_SHIFT - 2)];
    blk &= VBLK_TOTAL - 1;
    int i = vslot[blk] - 1;
    if (i >= 0) { vblk_last[i] = ++vclock; return vblk_data[i]; }
#ifdef ECA_USELOG
    {   /* first use of each VROM block, in order (tools/assetorder.py) */
        static uint8_t seen[VBLK_TOTAL / 8];
        if (!(seen[blk >> 3] & (1 << (blk & 7)))) {
            seen[blk >> 3] |= (uint8_t)(1 << (blk & 7));
            dbglog(DBG_INFO, "U V %lu %lu\n", (unsigned long)blk, (unsigned long)g_r3d_frames);
        }
    }
#endif
    mutex_lock(&lv_lock);
    if (vrom_nodisc && (lv2.count | lv3.count) && !lv2.slot[blk] && !lv3.slot[blk]) {
        mutex_unlock(&lv_lock);
        ld_request(blk);
        cv_missing = 1;
        return zero_block;
    }
    int victim = 0;
    for (int k = 0; k < VBLK_COUNT; k++) {
        if (!vblk_data[k]) { victim = k; break; }
        if (vblk_last[k] < vblk_last[victim]) victim = k;
    }
    if (!vblk_data[victim]) {
        vblk_data[victim] = memalign(32, 1 << VBLK_SHIFT);
        if (!vblk_data[victim]) { dbglog(DBG_ERROR, "out of memory: VROM block\n"); for (;;) thd_sleep(1000); }
    }
    else {
        uint32_t old = vblk_id[victim];
        vslot[old] = 0;   /* evicted: keep it in a lower level */
        if ((lv2.count | lv3.count) && !lv2.slot[old] && !lv3.slot[old])
            lv_put2(old, vblk_data[victim]);
    }
    ++vclock;
    uint32_t *dst = vblk_data[victim];
    int j;
    if ((j = lv2.slot[blk] - 1) >= 0) {
        lv2.last[j] = vclock;
        lv_read(&lv2, j, dst);
        g_vrom_l2hits++;
    } else if ((j = lv3.slot[blk] - 1) >= 0) {
        lv3.last[j] = vclock;
        lv_read(&lv3, j, dst);
        lv_put(&lv2, blk, dst);   /* promote */
        g_vrom_l3hits++;
    } else if (lv2.count | lv3.count) {
        int n = 1;
        uint32_t end = blk < VBLK_ROM ? VBLK_ROM : VBLK_TOTAL;
        while (n < RA_BLOCKS && blk + n < end && !lv2.slot[blk + n] && !lv3.slot[blk + n] && !vslot[blk + n]) n++;
        uint64_t t0 = timer_us_gettime64();
        rt_vrom_read(blk << VBLK_SHIFT, ra_buf, (uint32_t)n << VBLK_SHIFT);
        g_t_disc += timer_us_gettime64() - t0;
        g_vrom_loads++;
        for (int k = 0; k < n; k++)
            lv_put2(blk + k, ra_buf + (k << (VBLK_SHIFT - 2)));
        memcpy(dst, ra_buf, 1 << VBLK_SHIFT);
    } else {
        rt_vrom_read(blk << VBLK_SHIFT, dst, 1 << VBLK_SHIFT);
        g_vrom_loads++;
    }
    vblk_id[victim] = blk;
    vblk_last[victim] = vclock;
    vslot[blk] = (int16_t)(victim + 1);
    mutex_unlock(&lv_lock);
    return dst;
}

static inline uint32_t model_word(uint32_t a)
{
    a &= 0xFFFFFF;
    if (a < 0x100000)
        return r3d_word(2, a);
    uint32_t byte = a * 4;
    return vrom_block(byte >> VBLK_SHIFT)[(byte & ((1 << VBLK_SHIFT) - 1)) >> 2];
}

/* ---- model conversion (dc/game/modelconv.h): VROM through the cache levels, deferred when
   the data is not in memory (the loader fetches it), memory from the model arena */
static int mc_evict_one(void);
static void *ar_alloc(uint32_t bytes);
static void ar_free(void *p);
static inline void *mc_alloc_evicting(uint32_t n)
{
    void *m;
    while (!(m = ar_alloc(n)) && mc_evict_one()) {}
    return m;
}
#define MC_WORD(a) model_word(a)
#define MC_CTAB(a) r3d_word(2, a)
#define MC_ALLOC(n) mc_alloc_evicting(n)
#define MC_FREE(p) ar_free(p)
#define MC_BEGIN() (vrom_nodisc = 1, cv_missing = 0)
#define MC_END() (vrom_nodisc = 0)
#define MC_MISSING cv_missing
#define MC_DEFERRED() (g_cv_deferred++)
#include <sh4zam/shz_scalar.h>   /* fsrra: 1/sqrt in one instruction */
#include <sh4zam/shz_mem.h>
#include "modelconv.h"

typedef struct { float m[12]; } mat34;

/* Real3D floats: 6-bit exponent; a 16-bit value is the top bits of the 32-bit form */
static inline float r3d_float32(uint32_t a)
{
    uint32_t e = (a & 0x7E000000) >> 25;
    e += (e <= 31) ? 127 : 127 - 64;
    return f32((a & 0x80000000) | (e << 23) | ((a & 0x1FFFFFF) >> 2));
}
static inline float r3d_float16(uint32_t a) { return r3d_float32(a << 15); }
#ifdef ECA_RBENCH   /* scene-walk counters, whole run: nodes, sphere-culled, LOD-culled, table matrices, translations, model draws, models culled, models missing */
uint64_t g_wk[8], g_route_us, g_route_scanned;
#define WK(i) (g_wk[i]++)
#else
#define WK(i) ((void)0)
#endif
#ifdef ECA_WALK_CHECK
uint64_t g_wc_draws, g_wc_bad_walks, g_wc_bad_draws, g_wc_us[2];
#endif
uint32_t g_render_culled;   /* rows: x, y, z; columns 0-2 rotation, 3 translation */

/* o = a * b (3x4, the fourth row 0 0 0 1); o must not be a or b. Unrolled: the loop with its
   (j == 3) term was 7% of the render thread in the scene walk */
static void mat_mul(mat34 *restrict o, const mat34 *restrict a, const mat34 *restrict b)
{
    const float *A = a->m, *B = b->m;
    float *R = o->m;
    for (int i = 0; i < 3; i++) {
        float a0 = A[i * 4], a1 = A[i * 4 + 1], a2 = A[i * 4 + 2], a3 = A[i * 4 + 3];
        R[i * 4 + 0] = a0 * B[0] + a1 * B[4] + a2 * B[8];
        R[i * 4 + 1] = a0 * B[1] + a1 * B[5] + a2 * B[9];
        R[i * 4 + 2] = a0 * B[2] + a1 * B[6] + a2 * B[10];
        R[i * 4 + 3] = a0 * B[3] + a1 * B[7] + a2 * B[11] + a3;
    }
}
/* 48 bytes without a library memcpy call */
static inline void mat_copy(mat34 *restrict o, const mat34 *restrict a)
{
    float *R = o->m;
    const float *A = a->m;
    R[0] = A[0]; R[1] = A[1]; R[2] = A[2]; R[3] = A[3];
    R[4] = A[4]; R[5] = A[5]; R[6] = A[6]; R[7] = A[7];
    R[8] = A[8]; R[9] = A[9]; R[10] = A[10]; R[11] = A[11];
}

typedef struct {
    float x0, y0, w, h, l, r, b, t;
    float sun[3], sun_i, ambient, zscale;
    float inv_n[4];
    float px_a, px_b, py_a, py_b;   /* screen x = px_b + px_a * x / d, y = py_b - py_a * y / d */
    int full;
    uint32_t mbase, lodbase;
    mat34 base;
    float bnlu, bnlv, bntu, bntw, bnru, bnrv, bnbu, bnbw;   /* the game's culling plane normals (node words 0x0C-0x13) */
} vp_t;

static mat34 table_matrix(uint32_t mbase, uint32_t n)
{
    mat34 m;
    uint32_t a = mbase + n * 12;
    float s[12];
    const uint32_t *w = cull_ptr(a, 12);
    for (int k = 0; k < 12; k++)
        s[k] = f32(w ? w[k] : cull(a + k));
    m.m[0] = s[3]; m.m[1] = s[4]; m.m[2] = s[5]; m.m[3] = s[0];
    m.m[4] = s[6]; m.m[5] = s[7]; m.m[6] = s[8]; m.m[7] = s[1];
    m.m[8] = s[9]; m.m[9] = s[10]; m.m[10] = s[11]; m.m[11] = s[2];
    return m;
}


/* ---- textures: converted lazily from the recorded uploads into PVR textures (VRAM, LRU) */
static const uint8_t dec8x8[64] = {
     1, 0, 5, 4, 9, 8,13,12,  3, 2, 7, 6,11,10,15,14, 17,16,21,20,25,24,29,28, 19,18,23,22,27,26,31,30,
    33,32,37,36,41,40,45,44, 35,34,39,38,43,42,47,46, 49,48,53,52,57,56,61,60, 51,50,55,54,59,58,63,62 };

/* 16-bit texel at absolute sheet position (sx, sy) of a page, from the upload covering it */
static uint16_t texel16(uint32_t page, uint32_t sx, uint32_t sy)
{
    const r3d_tex_upload_t *u = r3d_tex_lookup(page, sx, sy);
    if (!u || !u->sixteen)
        return 0;
    uint32_t lx = sx - u->x, ly = sy - u->y;
    uint32_t k = ((ly >> 3) * (u->w >> 3) + (lx >> 3)) * 64 + dec8x8[(ly & 7) * 8 + (lx & 7)];
    uint32_t w;
    if (u->from_vrom == 2) {   /* streamed from the banked CROM: raw file words are the CPU's byte-swapped */
        uint32_t byte = (u->vrom + (k >> 1)) * 4;
        w = vrom_block(VBLK_ROM + (byte >> VBLK_SHIFT))[(byte & ((1 << VBLK_SHIFT) - 1)) >> 2];
        if (!u->rom_swap) w = __builtin_bswap32(w);
    } else if (u->from_vrom)
        w = model_word(u->vrom + (k >> 1));
    else
        { const uint32_t *d = __atomic_load_n(&u->data, __ATOMIC_ACQUIRE); w = d ? d[k >> 1] : 0; }   /* (freed copies go to 0) */
    return (uint16_t)((k & 1) ? (w >> 16) : w);
}

/* Real3D texel -> PVR ARGB1555 (1-bit alpha formats) or ARGB4444 (graded alpha) */
static uint16_t convert_texel(uint16_t v, uint32_t fmt)
{
    switch (fmt) {
    case 0: return (uint16_t)(((v & 0x8000) ? 0 : 0x8000) | (v & 0x7FFF));   /* T1RGB5: bit 15 = transparent */
    case 1: case 2: case 3: case 4: {
        static const uint8_t lsh[5] = { 0, 0, 4, 8, 12 }, ash[5] = { 0, 4, 0, 12, 8 };
        uint32_t l = (v >> lsh[fmt]) & 15, a = (v >> ash[fmt]) & 15;
        return (uint16_t)((a << 12) | (l << 8) | (l << 4) | l);
    }
    case 5: case 6: {
        uint32_t l = (v >> (fmt == 5 ? 0 : 8)) & 0xFF;
        uint32_t c = l >> 3;
        return (uint16_t)((l == 0xFF ? 0 : 0x8000) | (c << 10) | (c << 5) | c);
    }
    case 7: {   /* RGBA4 -> ARGB4444 */
        return (uint16_t)(((v & 15) << 12) | (v >> 4));
    }
    default: {   /* 8-11: L4 contour, 0xF = transparent */
        static const uint8_t sh[4] = { 0, 4, 8, 12 };
        uint32_t l = (v >> sh[(fmt - 8) & 3]) & 15;
        uint32_t c = l * 31 / 15;
        return (uint16_t)((l == 15 ? 0 : 0x8000) | (c << 10) | (c << 5) | c);
    }
    }
}

static inline uint32_t twiddle(uint32_t x, uint32_t y, uint32_t m)   /* square block m x m */
{
    uint32_t r = 0;
    for (uint32_t b = 0; (1u << b) < m; b++)
        r |= ((y >> b) & 1) << (2 * b) | ((x >> b) & 1) << (2 * b + 1);
    return r;
}

#define TEX_ENTRIES 384
#define TEX_MAX 128
typedef struct {
    uint32_t key, key2, gen;
    pvr_ptr_t vram;
    uint16_t w, h;
    uint8_t pvrfmt;        /* 1 = graded alpha (translucent list) */
    uint32_t pvrflags;     /* PVR_TXRFMT_* for the header */
    uint32_t bytes;        /* VRAM allocation */
    volatile uint8_t loading;   /* the loader thread is filling it from the texture pack */
    uint32_t last;
    uint32_t serial;       /* bumped when the entry gets new contents (its headers are recompiled) */
    uint16_t tv_off, tv_ng;   /* its video RAM: first granule and granules in the pool */
} tex_t;
static tex_t texs[TEX_ENTRIES];
/* texture video RAM: one pool taken at start-up (what the frame buffers, the 2D layers and the
   VROM cache level leave), in 512-byte granules, kept here. KOS's pvr_mem_malloc printed a line to
   the serial port on each failure, and video RAM fragments, so "available" was no guarantee: an
   allocation freed the least recently used textures, one by one and wherever they were, until a
   hole opened (stage 1, courses 1-2: ~1,200 error lines, and textures evicted for nothing that were
   loaded again a moment later). Now a texture that does not fit takes the run of granules whose
   textures were drawn longest ago, and evicts only those. */
#define TV_GSHIFT 9
#define TV_G (1u << TV_GSHIFT)
static uint8_t *tv_base;
static uint32_t tv_ng;   /* granules in the pool */
uint32_t g_tv_nfree;      /* free granules */
static uint16_t tv_ord[TEX_ENTRIES];   /* entries holding video RAM, by address */
static uint32_t tv_n;
static uint32_t tex_clock;
uint32_t g_tv_evict, g_tv_nofit;
static void tv_init(void)
{
    size_t avail = pvr_mem_available();
    size_t bytes = avail > 65536 ? ((avail - 65536) & ~(size_t)(TV_G - 1)) : 0;
    if (bytes > (size_t)0xFFFF << TV_GSHIFT) bytes = (size_t)0xFFFF << TV_GSHIFT;
    while (bytes >= 65536 && !(tv_base = pvr_mem_malloc(bytes))) bytes -= 65536;
    tv_ng = g_tv_nfree = tv_base ? (uint32_t)(bytes >> TV_GSHIFT) : 0;
    dbglog(DBG_INFO, "texture video RAM: %lu KB\n", (unsigned long)(bytes / 1024));
}
static void tv_free(tex_t *t)
{
    if (!t->vram) return;
    uint32_t ti = (uint32_t)(t - texs), i = 0;
    while (i < tv_n && tv_ord[i] != ti) i++;
    if (i < tv_n) {
        memmove(&tv_ord[i], &tv_ord[i + 1], (tv_n - i - 1) * sizeof tv_ord[0]);
        tv_n--;
        g_tv_nfree += t->tv_ng;
    }
    t->vram = 0;
}
static inline uint32_t tv_end(uint32_t i) { return texs[tv_ord[i]].tv_off + texs[tv_ord[i]].tv_ng; }
/* video RAM for entry ti: the first gap that fits (with `reserve` granules left free: textures
   not drawn for `keep` frames are evicted for it, oldest first), else the run
   of granules whose textures can go (not loading, not drawn for `keep` frames: the PVR may still
   be drawing the last two frames' textures) that were drawn longest ago, fewest evicted on a tie.
   dry: only whether it would fit (nothing changes) */
static int tv_alloc(int ti, uint32_t bytes, uint32_t keep, uint32_t reserve, int dry)
{
    uint32_t need = (bytes + TV_G - 1) >> TV_GSHIFT, at = 0, pos = 0;
    int fit = 0;
    while (reserve && !dry && g_tv_nfree < need + reserve) {   /* the prefetch keeps a cushion for the textures
                                                          frames ask for: the oldest go first */
        int lru = -1;
        for (uint32_t i = 0; i < tv_n; i++) {
            const tex_t *e = &texs[tv_ord[i]];
            if (!e->loading && e->last + keep < tex_clock && (lru < 0 || e->last < texs[lru].last)) lru = tv_ord[i];
        }
        if (lru < 0) break;
        tv_free(&texs[lru]);
        g_tv_evict++;
    }
    if (g_tv_nfree >= need + reserve) {
        for (uint32_t i = 0, prev = 0; i <= tv_n; i++) {
            uint32_t next = i < tv_n ? texs[tv_ord[i]].tv_off : tv_ng;
            if (next - prev >= need) { if (dry) return 1; at = i; pos = prev; fit = 1; break; }
            if (i < tv_n) prev = tv_end(i);
        }
    }
    if (!fit) {
        uint32_t best_last = 0xFFFFFFFFu, best_g = 0, bi = 0, bj = 0;
        for (uint32_t i = 0; i < tv_n; i++) {
            uint32_t s = i ? tv_end(i - 1) : 0, maxlast = 0, g = 0, j = i;
            for (;; j++) {
                uint32_t next = j < tv_n ? texs[tv_ord[j]].tv_off : tv_ng;
                if (next - s >= need) break;
                const tex_t *e = j < tv_n ? &texs[tv_ord[j]] : NULL;
                if (!e || e->loading || e->last + keep >= tex_clock || e->last > best_last) { j = 0xFFFFFFFFu; break; }
                if (e->last > maxlast) maxlast = e->last;
                g += e->tv_ng;
            }
            if (j == 0xFFFFFFFFu || j == i) continue;
            if (maxlast < best_last || (maxlast == best_last && g < best_g)) { best_last = maxlast; best_g = g; bi = i; bj = j; }
        }
        if (best_last == 0xFFFFFFFFu) { if (!dry) g_tv_nofit++; return 0; }
        if (dry) return 1;
        pos = bi ? tv_end(bi - 1) : 0;
        for (uint32_t j = bj; j-- > bi;) { tv_free(&texs[tv_ord[j]]); g_tv_evict++; }
        at = bi;
    }
    memmove(&tv_ord[at + 1], &tv_ord[at], (tv_n - at) * sizeof tv_ord[0]);
    tv_ord[at] = (uint16_t)ti;
    tv_n++;
    g_tv_nfree -= need;
    texs[ti].tv_off = (uint16_t)pos;
    texs[ti].tv_ng = (uint16_t)need;
    texs[ti].vram = (pvr_ptr_t)(tv_base + ((size_t)pos << TV_GSHIFT));
    return 1;
}

uint32_t g_tex_converted;

/* ---- pre-converted textures (tools/texpack.py, /cd/data/eca.texpack): keyed by the tile
   descriptor and the VROM address of the uploaded cell at the tile's origin (banked-CROM uploads:
   their word index | 0x80000000, | 0x40000000 when byte-swapped; tools/texpack_add.py). Formats: VQ or plain
   ARGB1555/4444, and exact paletted forms of the luminance formats (three fixed palette banks). */
typedef struct { uint32_t desc, cell, offset, size; uint16_t w, h; uint8_t format, pad[3]; } tp_entry_t;
static tp_entry_t *tp_index;
static uint32_t tp_count;
static file_t tp_file = -1;
static uint32_t tp_end;
uint32_t g_tp_loaded, g_tp_missing;

static void tex_palettes(void)
{
    /* palettes: 8 bpp bank 0 = A4L4 (index = alpha << 4 | luminance), 8 bpp bank 1 = L8 (0xFF
       transparent), 4 bpp bank 32 (entries 512-527) = L4 contour (0xF transparent). The pack's
       luminance textures and the ones converted at run time use them. */
    pvr_set_pal_format(PVR_PAL_ARGB8888);
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t l = (i & 15) * 17, a = (i >> 4) * 17;
        pvr_set_pal_entry(i, (a << 24) | (l << 16) | (l << 8) | l);
        pvr_set_pal_entry(256 + i, (i == 255 ? 0 : 0xFF000000u) | (i << 16) | (i << 8) | i);
    }
    for (uint32_t i = 0; i < 16; i++)
        pvr_set_pal_entry(512 + i, (i == 15 ? 0 : 0xFF000000u) | (i * 17 << 16) | (i * 17 << 8) | i * 17);
}
static void texpack_init(void)
{
    tex_palettes();
#ifdef ECA_NO_TEXPACK   /* diagnostics: every texture converted at run time */
    return;
#endif
    uint32_t hdr[2];
    tp_file = fs_open("/cd/data/eca.texpack", O_RDONLY);
    if (tp_file < 0 || fs_read(tp_file, hdr, 8) != 8 || hdr[0] != 0x31505445u) {   /* "ETP1" */
        dbglog(DBG_INFO, "texture pack: none (textures are converted at run time)\n");
        tp_file = -1;
        return;
    }
    tp_count = hdr[1];
    tp_end = (uint32_t)fs_total(tp_file);
    tp_index = memalign(32, tp_count * sizeof *tp_index);
    if (!tp_index || fs_read(tp_file, tp_index, tp_count * sizeof *tp_index) != (ssize_t)(tp_count * sizeof *tp_index)) {
        tp_count = 0;
        tp_file = -1;
        return;
    }
    dbglog(DBG_INFO, "texture pack: %lu textures\n", (unsigned long)tp_count);
}

static const tp_entry_t *texpack_find(uint32_t desc, uint32_t cell)
{
    uint32_t lo = 0, hi = tp_count;
    desc &= 0x3FFFFF;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        const tp_entry_t *e = &tp_index[mid];
        if (e->desc < desc || (e->desc == desc && e->cell < cell)) lo = mid + 1;
        else hi = mid;
    }
    return (lo < tp_count && tp_index[lo].desc == desc && tp_index[lo].cell == cell) ? &tp_index[lo] : NULL;
}

static uint32_t tp_flags(int format)
{
    switch (format) {
    case 0: return PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_TWIDDLED;
    case 1: return PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED;
    case 2: return PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_VQ_ENABLE | PVR_TXRFMT_TWIDDLED;
    case 3: return PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_VQ_ENABLE | PVR_TXRFMT_TWIDDLED;
    case 4: return PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(0) | PVR_TXRFMT_TWIDDLED;
    case 5: return PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(1) | PVR_TXRFMT_TWIDDLED;
    default: return PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(32) | PVR_TXRFMT_TWIDDLED;
    }
}

/* texture reads for the loader thread: entry index, pack offset, size */
#define TQ_N 64
static struct { int ti; uint32_t off, size; } tq[TQ_N];
static volatile uint32_t tq_head, tq_tail;
static int tq_push(int ti, uint32_t off, uint32_t size)
{
    if (tq_head - tq_tail >= TQ_N || size > 65536 + 32) return 0;
    tq[tq_head % TQ_N].ti = ti;
    tq[tq_head % TQ_N].off = off;
    tq[tq_head % TQ_N].size = size;
    texs[ti].loading = 1;
    tq_head++;
    sem_signal(&ld_sem);
    return 1;
}
/* loader thread: read queued textures (in disc order) and copy them into their video RAM */
static int cmp_tq(const void *a, const void *b)
{
    uint32_t x = tq[*(const int *)a % TQ_N].off, y = tq[*(const int *)b % TQ_N].off;
    return x < y ? -1 : x > y;
}
uint32_t g_tq_wait_us, g_tq_read_us, g_tq_reads;
static void tq_service(void)
{
    uint8_t *bounce = ld_bounce;
    static int idx[TQ_N];
    if (tq_tail != tq_head) {
        /* everything queued, by disc offset; neighbours within 64 KB come in one read */
        int n = 0;
        uint32_t head = tq_head;
        for (uint32_t q = tq_tail; q != head; q++) idx[n++] = (int)q;
        qsort(idx, n, sizeof idx[0], cmp_tq);
        for (int i = 0; i < n;) {
            uint32_t start = tq[idx[i] % TQ_N].off & ~2047u, end = tq[idx[i] % TQ_N].off + tq[idx[i] % TQ_N].size;
            int j = i + 1;
            while (j < n && ((tq[idx[j] % TQ_N].off + tq[idx[j] % TQ_N].size + 2047) & ~2047u) - start <= LD_BOUNCE &&
                   tq[idx[j] % TQ_N].off >= end) {
                end = tq[idx[j] % TQ_N].off + tq[idx[j] % TQ_N].size;
                j++;
            }
            if (bulk_pending()) {   /* a scene load goes first: the rest are asked for again */
                for (int k = i; k < n; k++) {
                    tex_t *t = &texs[tq[idx[k] % TQ_N].ti];
                    t->key = 0xFFFFFFFEu;   /* never matches: the slot is reused */
                    t->loading = 0;
                }
                break;
            }
            uint64_t tw0 = timer_us_gettime64();
            DISC_YIELD();
            uint64_t tw1 = timer_us_gettime64();
            uint32_t len = ((end + 2047) & ~2047u) - start;
            if (len > tp_end - start) len = tp_end - start;
            fs_seek(tp_file, start, SEEK_SET);
            ssize_t got = fs_read(tp_file, bounce, len);
            if (got >= (ssize_t)(end - start)) got = (ssize_t)(end - start);
            g_tq_wait_us += (uint32_t)(tw1 - tw0);
            g_tq_read_us += (uint32_t)(timer_us_gettime64() - tw1);
            g_tq_reads++;
            for (int k = i; k < j; k++) {
                int q = idx[k] % TQ_N;
                tex_t *t = &texs[tq[q].ti];
                if (got == (ssize_t)(end - start)) {
                    const uint32_t *src = (const uint32_t *)(bounce + (tq[q].off - start));
                    volatile uint32_t *dst = (volatile uint32_t *)t->vram;
                    for (uint32_t w = 0; w < tq[q].size / 4; w++) dst[w] = src[w];
                    g_tp_loaded++;
                } else {
                    t->key = 0xFFFFFFFFu;   /* failed: converted at run time next time */
                }
                t->loading = 0;
            }
            i = j;
        }
        tq_tail = head;
    }
}

/* ---- run-time conversion (textures not in the pack). Luminance formats come out paletted, in
   the pack's formats and palette banks (8 or 4 bits a texel instead of 16: courses 1-2 of stage 1
   convert hundreds). A tile inside one upload (nearly all) reads the upload's words straight from
   its VROM blocks (one lookup per 4 KB instead of an upload lookup and a block lookup per texel).
   A conversion runs before its video RAM is taken: one stopped by missing source data (the loader
   fetches the block it reached, as before) no longer evicts textures for nothing. (Checking every
   block first and asking for the missing ones instead was worse: the blocks already in memory were
   not touched while the rest came, and model traffic evicted them: textures missing 1.5-1.9 ->
   2.4-4.0 a frame, stage 1 drive to Real3D ~20,000, pack without courses 1-2.) */
static int tex_code(uint32_t fmt)   /* the pack's format code a run-time conversion makes */
{
    if (fmt >= 1 && fmt <= 4) return 4;
    if (fmt == 5 || fmt == 6) return 5;
    if (fmt >= 8) return 6;
    return fmt == 7 ? 1 : 0;
}
static uint32_t tex_code_bytes(int code, uint32_t tw, uint32_t th)
{
    return code == 6 ? tw * th / 2 : (code == 4 || code == 5) ? tw * th : tw * th * 2;
}
/* a tile's single source upload (every cell it covers comes from it), or NULL */
static const r3d_tex_upload_t *tex_one_upload(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t page)
{
    const r3d_tex_upload_t *u = r3d_tex_lookup(page, x, y);
    if (!u || !u->sixteen || x < u->x || y < u->y || x + w > u->x + u->w || y + h > u->y + u->h || x + w > 2048 || y + h > 1024)
        return NULL;
    for (uint32_t cy = y; cy < y + h; cy += 32)
        for (uint32_t cx = x; cx < x + w; cx += 32)
            if (r3d_tex_lookup(page, cx, cy) != u) return NULL;
    return u;
}
/* the VROM block holding an upload's word a (word index from the upload's start), -1 if none */
static int up_block(const r3d_tex_upload_t *u, uint32_t a)
{
    if (u->from_vrom == 2) return (int)(VBLK_ROM + (((u->vrom + a) * 4) >> VBLK_SHIFT));
    uint32_t v = (u->vrom + a) & 0xFFFFFF;
    return v < 0x100000 ? -1 : (int)((v * 4) >> VBLK_SHIFT);
}
uint32_t g_tex_cv_aborts;
static uint16_t tw_bits[TEX_MAX];   /* a coordinate's bits spread to the even bits (twiddling) */
/* convert a tile into buf (twiddled, `code`'s layout), tw x th texels (a tile larger than that is
   point-sampled); 0 if source data was missing (the loader fetches it) */
static int tex_convert(void *buf, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t page, uint32_t fmt,
                       uint32_t tw, uint32_t th, int code, const r3d_tex_upload_t *u)
{
    if (!tw_bits[1]) {
        for (uint32_t v = 0; v < TEX_MAX; v++) {
            uint32_t r = 0;
            for (uint32_t b = 0; (1u << b) < TEX_MAX; b++) r |= ((v >> b) & 1) << (2 * b);
            tw_bits[v] = (uint16_t)r;
        }
    }
    static uint16_t row[TEX_MAX];
    uint32_t m = tw < th ? tw : th, ms = (uint32_t)__builtin_ctz(m), sx = w / tw, sy = h / th;
    uint8_t *b8 = buf;
    uint16_t *b16 = buf;
    if (code == 6) memset(buf, 0, tw * th / 2);
    vrom_nodisc = 1;   /* VROM data not in memory yet: the loader fetches it, converted next time */
    cv_missing = 0;
    uint32_t cblk = 0xFFFFFFFFu;
    const uint32_t *cp = NULL;
    for (uint32_t py = 0; py < th && !cv_missing; py++) {
        if (u) {   /* one upload: its words directly, one block lookup per 4 KB */
            uint32_t ly = y - u->y + py * sy, rb = (ly >> 3) * (u->w >> 3), yo = (ly & 7) * 8;
            for (uint32_t px = 0; px < tw; px++) {
                uint32_t lx = x - u->x + px * sx;
                uint32_t k = ((rb + (lx >> 3)) << 6) + dec8x8[yo + (lx & 7)], a = k >> 1, wd;
                if (!u->from_vrom) { const uint32_t *d = __atomic_load_n(&u->data, __ATOMIC_ACQUIRE); wd = d ? d[a] : 0; }
                else {
                    int blk = up_block(u, a);
                    if (blk < 0) wd = model_word(u->vrom + a);
                    else {
                        if ((uint32_t)blk != cblk) { cp = vrom_block((uint32_t)blk); cblk = (uint32_t)blk; }
                        uint32_t byte = (u->from_vrom == 2 ? (u->vrom + a) : ((u->vrom + a) & 0xFFFFFF)) * 4;
                        wd = cp[(byte & ((1 << VBLK_SHIFT) - 1)) >> 2];
                        if (u->from_vrom == 2 && !u->rom_swap) wd = __builtin_bswap32(wd);
                    }
                }
                row[px] = (uint16_t)((k & 1) ? (wd >> 16) : wd);
            }
        } else {
            for (uint32_t px = 0; px < tw; px++)
                row[px] = texel16(page, (x + px * sx) & 2047, (y + py * sy) & 1023);
        }
        /* twiddled: blocks of m x m along the long side; inside, y bits even, x bits odd */
        uint32_t ty = tw_bits[py & (m - 1)], by = tw > th ? 0 : (py >> ms) << (2 * ms);
        for (uint32_t px = 0; px < tw; px++) {
            uint32_t v = row[px];
            uint32_t idx = (tw > th ? (px >> ms) << (2 * ms) : by) + ty + (tw_bits[px & (m - 1)] << 1);
            switch (code) {
            case 4: {
                static const uint8_t lsh[5] = { 0, 0, 4, 8, 12 }, ash[5] = { 0, 4, 0, 12, 8 };
                b8[idx] = (uint8_t)((((v >> ash[fmt]) & 15) << 4) | ((v >> lsh[fmt]) & 15));
                break;
            }
            case 5: b8[idx] = (uint8_t)(v >> (fmt == 5 ? 0 : 8)); break;
            case 6: b8[idx >> 1] |= (uint8_t)(((v >> ((fmt - 8) * 4)) & 15) << ((idx & 1) * 4)); break;
            default: b16[idx] = convert_texel((uint16_t)v, fmt); break;
            }
        }
    }
    vrom_nodisc = 0;
    return !cv_missing;
}

/* the route's texture prefetch (route_tex_prefetch): pack textures only, into a free entry and free
   video RAM (above a reserve), never evicting */
static int tex_pf;
#define TEX_PF_RESERVE (256 * 1024)
#define TEX_PF_KEEP 90
uint32_t g_tex_get_calls, g_tex_pf_loads;
static int tex_get(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t page, uint32_t fmt)
{
    g_tex_get_calls++;
    uint32_t key = x | (y << 11) | (page << 22) | (fmt << 23), key2 = w | (h << 16);
    const r3d_tex_upload_t *u = r3d_tex_lookup(page, x, y);
    uint32_t gen = u ? u->gen : 0;
    /* the entry: a hint by key first (checked, so it never needs clearing), else a search of all */
    static uint16_t hint[512];
    uint32_t hh = ((key * 2654435761u) ^ (key2 * 40503u)) >> 23;
    int victim = -1, found = hint[hh] - 1;
    if (found < 0 || !texs[found].vram || texs[found].key != key || texs[found].key2 != key2) {
        found = -1;
        for (int i = 0; i < TEX_ENTRIES; i++)
            if (texs[i].vram && texs[i].key == key && texs[i].key2 == key2) { found = i; hint[hh] = (uint16_t)(i + 1); break; }
    }
    if (found >= 0) {
        if (texs[found].loading) { texs[found].last = tex_clock; return -1; }
        if (texs[found].gen == gen) { texs[found].last = tex_clock; return found; }
        victim = found;   /* stale: the source was re-uploaded */
    }
    /* not cached: its pre-converted form, if the pack has it */
    const tp_entry_t *pe = NULL;
    if (tp_count && u && u->from_vrom) {
        uint32_t wc = __builtin_ctz(w) - 5, hc = __builtin_ctz(h) - 5;
        /* the cell: a VROM word address, or for an upload streamed from the banked CROM its word
           index with bit 31 set (and bit 30 when its words arrive byte-swapped) */
        uint32_t cell = u->from_vrom == 2 ? (u->vrom | 0x80000000u | (u->rom_swap ? 0x40000000u : 0u)) : u->vrom;
        pe = texpack_find((x >> 5) | ((y >> 5) << 6) | (page << 11) | (fmt << 12) | (wc << 16) | (hc << 19), cell);
        if (!pe) g_tp_missing++;
#ifdef ECA_USELOG
        if (pe) {
            static uint8_t *seen;
            if (!seen) seen = calloc((tp_count + 7) / 8, 1);
            uint32_t k = (uint32_t)(pe - tp_index);
            if (seen && !(seen[k >> 3] & (1 << (k & 7)))) {
                seen[k >> 3] |= (uint8_t)(1 << (k & 7));
                dbglog(DBG_INFO, "U T %lu %lu\n", (unsigned long)k, (unsigned long)g_r3d_frames);
            }
        } else {   /* not in the pack: once per key, with its upload (tools/texpack_add.py converts it) */
            static uint32_t seen_x[1024];   /* small (the RAM is full): repeats are harmless */
            uint32_t kd = (x >> 5) | ((y >> 5) << 6) | (page << 11) | (fmt << 12) | (wc << 16) | (hc << 19);
            uint32_t hk = ((kd * 2654435761u) ^ (cell * 40503u)) & 1023, kk = (kd ^ (cell * 2654435761u)) | 1;
            if (seen_x[hk] != kk) {
                seen_x[hk] = kk;
                const r3d_tex_upload_t *one = tex_one_upload(x, y, w, h, page);
                dbglog(DBG_INFO, "U Y %06lX %06lX %lu %lu %lu %lu %lu %lu\n", (unsigned long)kd, (unsigned long)cell,
                       (unsigned long)u->x, (unsigned long)u->y, (unsigned long)u->w, (unsigned long)u->h, one ? 1ul : 0ul,
                       (unsigned long)g_r3d_frames);
            }
        }
#endif
    }
    static uint16_t buf[TEX_MAX * TEX_MAX] __attribute__((aligned(32)));
    uint16_t tw = w > TEX_MAX ? TEX_MAX : w, th = h > TEX_MAX ? TEX_MAX : h;
    int code = tex_code(fmt);
    size_t bytes = tex_code_bytes(code, tw, th);
    const r3d_tex_upload_t *one = NULL;
    if (pe) {
        if (tq_head - tq_tail >= TQ_N) return -1;   /* the loader's queue is full: no eviction for it now */
        tw = pe->w; th = pe->h; bytes = (pe->size + 31) & ~31u; code = pe->format;
    }
    else if (tex_pf) return -1;   /* the prefetch takes pack textures only */
    else {   /* run-time conversion: first the texels (into buf), if video RAM could be had */
        if (!tv_alloc(-1, (uint32_t)bytes, 1, 0, 1)) return -1;
        one = tex_one_upload(x, y, w, h, page);
        if (!tex_convert(buf, x, y, w, h, page, fmt, tw, th, code, one)) { g_tex_cv_aborts++; return -1; }
    }
    if (victim < 0) {
        for (int i = 0; i < TEX_ENTRIES; i++)
            if (!texs[i].vram) { victim = i; break; }
    }
    /* a texture this frame has drawn with, or the previous frame's (the PVR may still be rendering
       it), must keep its video RAM: reusing it drew other textures' data or half-loaded data in its
       place (stage 1: rainbow stripes on buildings, a sign on the road). Without a free one the
       texture comes a frame later. The prefetch only takes entries and video RAM not drawn for
       TEX_PF_KEEP frames, and leaves TEX_PF_RESERVE free. */
    uint32_t keep = tex_pf ? TEX_PF_KEEP : 1;
    if (victim < 0) {   /* the least recently used entry that can go */
        for (int i = 0; i < TEX_ENTRIES; i++)
            if (!texs[i].loading && texs[i].last + keep < tex_clock && (victim < 0 || texs[i].last < texs[victim].last)) victim = i;
        if (victim < 0) return -1;
    }
    tex_t *t = &texs[victim];
    hint[hh] = (uint16_t)(victim + 1);
    if (t->vram && t->bytes != bytes) tv_free(t);
    if (!t->vram && !tv_alloc(victim, (uint32_t)bytes, keep, tex_pf ? TEX_PF_RESERVE >> TV_GSHIFT : 0, 0)) return -1;
    if (tex_pf) g_tex_pf_loads++;
    t->bytes = (uint32_t)bytes;
    t->key = key; t->key2 = key2; t->gen = gen;
    t->w = tw; t->h = th;
    t->pvrfmt = (uint8_t)pvr_fmt_of(fmt);
    t->pvrflags = tp_flags(code);
    t->last = tex_clock;
    t->serial++;
    if (pe) {   /* pre-converted: the loader thread reads it into the reserved video RAM */
        if (!tq_push(victim, pe->offset, (uint32_t)bytes)) {   /* queue full: try again next frame */
            t->key = 0xFFFFFFFEu;
            tv_free(t);
            return -1;
        }
        return -1;   /* drawn once it has arrived */
    }
    pvr_txr_load(buf, t->vram, bytes);
    g_tex_converted++;
#ifdef ECA_USELOG
    {   /* why it was converted here (tools: the pack covers single ROM uploads up to 256): "U C
           <reason> <descriptor key> <cell> <w> <h> <frame>", reason 0 the pack has no entry, 1 data
           written by the CPU (not in a ROM), 2 the tile spans several uploads, 3 larger than 256 */
        uint32_t wc = __builtin_ctz(w) - 5, hc = __builtin_ctz(h) - 5;
        uint32_t kd = (x >> 5) | ((y >> 5) << 6) | (page << 11) | (fmt << 12) | (wc << 16) | (hc << 19);
        uint32_t cell = !u ? 0 : u->from_vrom == 2 ? (u->vrom | 0x80000000u | (u->rom_swap ? 0x40000000u : 0u)) : u->vrom;
        int why = !u || !u->from_vrom ? 1 : (w > 256 || h > 256) ? 3 : !one ? 2 : 0;
        static uint32_t seen_c[256];
        uint32_t hk = ((kd * 2654435761u) ^ (cell * 40503u)) & 255, kk = (kd ^ (cell * 2654435761u)) | 1;
        if (seen_c[hk] != kk) {
            seen_c[hk] = kk;
            dbglog(DBG_INFO, "U C %d %06lX %08lX %lu %lu %lu\n", why, (unsigned long)kd, (unsigned long)cell,
                   (unsigned long)w, (unsigned long)h, (unsigned long)g_r3d_frames);
        }
    }
#endif
    return victim;
}

/* compiled polygon headers, shared by all texture entries (each kept 16 of its own: 228 KB) */
#define HC_N 512
static struct { uint32_t key; pvr_poly_hdr_t h; } hcache[HC_N];
static const pvr_poly_hdr_t *tex_header(int ti, int list, int flip)
{
    static const pvr_list_t lists[4] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY, PVR_LIST_TR_POLY };
    tex_t *t = &texs[ti];
    uint32_t key = ((uint32_t)ti | (uint32_t)list << 9 | (uint32_t)flip << 11 | t->serial << 13) + 1;
    uint32_t hs = (key * 2654435761u) >> (32 - 9);
    if (hcache[hs].key != key) {
        pvr_poly_cxt_t cxt;
        pvr_poly_cxt_txr(&cxt, lists[list], t->pvrflags, t->w, t->h, t->vram, PVR_FILTER_BILINEAR);
        cxt.gen.culling = PVR_CULLING_NONE;
        cxt.txr.uv_flip = flip;
        if (list >= 2) {
            cxt.blend.src = PVR_BLEND_SRCALPHA;
            cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
            cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
            if (list == 3) cxt.txr.alpha = PVR_TXRALPHA_DISABLE;   /* the polygon's alpha only */
        }
        pvr_poly_compile(&hcache[hs].h, &cxt);
        hcache[hs].key = key;
    }
    return &hcache[hs].h;
}

static pvr_poly_hdr_t col_hdr[3];   /* untextured, per list */

/* texture descriptor (as stored in converted groups):
   bits 0-5 x/32, 6-10 y/32, 11 page, 12-15 format, 16-18 width code, 19-21 height code,
   22 mirror U, 23 mirror V; 0xFFFFFFFF = untextured */
/* texture cache index for a descriptor, through a direct-mapped front cache */
/* flicker: a texture shown last frame and missing in this one (evicted, reloading or re-uploaded),
   a model drawn last frame and not loaded in this one (evicted while on screen) */
uint32_t g_flick_tex, g_flick_models;
static int tex_for_desc(uint32_t d)
{
    static struct { uint32_t d; int ti; uint32_t gen, clock; } fc[1024];
    uint32_t h = (d * 2654435761u) >> 22;
    /* already resolved this frame (the pop-in check and every draw of the frame ask again) */
    if (fc[h].d == d && fc[h].clock == tex_clock) {
        int t = fc[h].ti - 1;
        if (t >= 0) texs[t].last = tex_clock;
        return t;
    }
    uint32_t x = (d & 63) * 32, y = ((d >> 6) & 31) * 32, page = (d >> 11) & 1, fmt = (d >> 12) & 15;
    const r3d_tex_upload_t *u = r3d_tex_lookup(page, x, y);
    if (u) ((r3d_tex_upload_t *)u)->last_used = g_r3d_frames;   /* in use (r3d_tex_reclaim keeps its data longest) */
    uint32_t gen = u ? u->gen : 0;
    int ti = fc[h].ti - 1;
    uint32_t key = x | (y << 11) | (page << 22) | (fmt << 23), key2 = td_w(d) | (td_h(d) << 16);
    if (fc[h].d == d && ti >= 0 && fc[h].gen == gen && texs[ti].vram && !texs[ti].loading && texs[ti].key == key &&
        texs[ti].key2 == key2 && texs[ti].gen == gen) {
        texs[ti].last = tex_clock;
        fc[h].clock = tex_clock;
        return ti;
    }
    int was_shown = fc[h].d == d && fc[h].clock + 1 == tex_clock && fc[h].ti > 0;
    ti = tex_get(x, y, td_w(d), td_h(d), page, fmt);
    if (ti < 0 && was_shown && !tex_pf) g_flick_tex++;   /* shown last frame, missing now: flicker */
    fc[h].d = d;
    fc[h].ti = ti + 1;
    fc[h].gen = gen;
    fc[h].clock = tex_clock;
    return ti;
}

/* model cache: open addressing on (address, colour table); entries keep their key when their
   data is evicted; the table is flushed when it fills */
#define MC_SLOTS 16384   /* (8192 were too few for format 2: the cache holds ~6,000 models, and the route
                            prefetch stops at half the keys) */
#ifndef MC_BUDGET
#define MC_BUDGET (2752 * 1024)   /* a scene's opening is ~1.8 MB of models in the attract; 2.75 MB since the
                                      texture headers, upload records and a zero page shrank (331 KB); 64 KB
                                      less since the key table doubled (16,384 entries of 16 bytes: the RAM is
                                      full, 2,816 KB ran out of memory in the attract) */
#endif
/* 16 bytes: the colour table (20 bits) and the loading flag (cleared by the loader thread, never
   while the render thread writes the entry) share a word; the size is the arena block's (ar_bytes) */
typedef struct { uint32_t addr, last; pmodel_t *m; uint32_t ctab : 24; volatile uint32_t loading : 8; } mc_t;
static mc_t mc[MC_SLOTS];
static uint32_t mc_used, mc_bytes, mc_frame;
uint32_t g_mc_bytes, g_mc_evict, g_ws_cur, g_ws_models, g_ws_last, g_ws_max, g_ws_models_last;

/* The cache lives in its own arena, carved once, so its fragmentation can never starve the
   game's 64 KB page allocations in the shared heap. First fit over blocks with a size header
   (bit 0 = in use); neighbouring free blocks are merged when an allocation fails. */
static uint8_t *ar_base;
static uint32_t ar_size;
static void ar_init(void)
{
    ar_size = MC_BUDGET;
    ar_base = memalign(32, ar_size);
    if (!ar_base) { ar_size = 0; return; }
    *(uint32_t *)ar_base = ar_size;   /* one free block */
}
/* next fit: the search resumes where the last allocation ended (the old models are behind it),
   and free neighbours are merged as the search passes them, so a pass both coalesces and finds */
static uint32_t ar_rover;
static void *ar_alloc(uint32_t bytes)
{
    uint32_t need = (bytes + 8 + 31) & ~31u;   /* header word (padded to 8), 32-byte blocks */
    uint32_t off = ar_rover < ar_size ? ar_rover : 0, scanned = 0;
    while (scanned < ar_size + need) {   /* once round the arena (plus a wrapped block) */
        if (off >= ar_size) { off = 0; continue; }
        uint32_t *h = (uint32_t *)(ar_base + off);
        uint32_t sz = *h & ~1u;
        if (!(*h & 1)) {
            uint32_t next = off + sz;
            while (next < ar_size && !(*(uint32_t *)(ar_base + next) & 1)) {   /* merge free neighbours */
                sz += *(uint32_t *)(ar_base + next);
                next = off + sz;
            }
            *h = sz;
            if (sz >= need) {
                if (sz - need >= 64) {   /* split */
                    *(uint32_t *)(ar_base + off + need) = sz - need;
                    sz = need;
                }
                *h = sz | 1;
                ar_rover = off + sz;
                return ar_base + off + 8;
            }
        }
        off += sz;
        scanned += sz;
    }
    return NULL;
}
static inline uint32_t ar_bytes(const void *p) { return (*(const uint32_t *)((const uint8_t *)p - 8) & ~1u) - 8; }   /* an allocation's block */
static void ar_free(void *p)
{
    if (p) *(uint32_t *)((uint8_t *)p - 8) &= ~1u;
}

/* ---- game RAM pages from the model arena: the game's RAM use varies with what it plays (50-54
   pages of 64 KB seen); when the heap has no page left, the model cache gives one up (models are
   evicted until a page fits) instead of the game stopping with "out of memory". The arena belongs
   to the render thread: the game thread asks (render_take_page) and the render thread answers
   between frames (render_serve_page). */
static uint32_t ar_stolen;
static int mc_evict_one(void);
static void mc_flush(void);
#ifdef ECA_PAGE_GUARD   /* diagnostics: guard words around pages given to the game, checked by the render thread */
#define PG_EXTRA 64
static uint32_t *pg_guard[64];
static int n_pg_guard;
static void pg_guard_check(void)
{
    static int reported;
    for (int i = 0; i < n_pg_guard && reported < 8; i++) {
        const uint32_t *lo = pg_guard[i], *hi = pg_guard[i] + 8 + 16384;
        for (int k = 0; k < 8; k++) {
            const uint32_t want = 0xDEAD0000u | (uint32_t)(i << 4) | (uint32_t)k;
            if (lo[k] != want || hi[k] != (want ^ 0xFFFFu)) {
                /* the arena block in front of the page: whose model it holds */
                uint32_t owner = 0, owner_end = 0;
                for (int e = 0; e < MC_SLOTS; e++)
                    if (mc[e].m && (uint8_t *)mc[e].m < (uint8_t *)lo && (uint8_t *)mc[e].m + ar_bytes(mc[e].m) + 64 >= (uint8_t *)lo) {
                        owner = mc[e].addr; owner_end = (uint32_t)((uint8_t *)lo - ((uint8_t *)mc[e].m + ar_bytes(mc[e].m)));
                    }
                dbglog(DBG_ERROR, "PAGE GUARD broken: page %d %s word %d = %08lX (want %08lX) at Real3D %lu; model before it %08lX (ends %lu bytes before)\n",
                       i, lo[k] != want ? "before" : "after", k, (unsigned long)(lo[k] != want ? lo[k] : hi[k]),
                       (unsigned long)(lo[k] != want ? want : want ^ 0xFFFFu), (unsigned long)g_r3d_frames, (unsigned long)owner, (unsigned long)owner_end);
                reported++;
                break;
            }
        }
    }
}
#else
#define PG_EXTRA 0
static inline void pg_guard_check(void) {}
#endif
static void *ar_steal_page(void)
{
    void *p;
    while (!(p = ar_alloc(65536 + 24 + PG_EXTRA)))
        if (!mc_evict_one()) {
            mc_flush();
            if (!(p = ar_alloc(65536 + 24 + PG_EXTRA))) return NULL;
            break;
        }
    ar_stolen += 65536 + 32 + PG_EXTRA;
    uint32_t *q = (uint32_t *)(((uintptr_t)p + 31) & ~(uintptr_t)31);
#ifdef ECA_PAGE_GUARD
    if (n_pg_guard < 64) {
        const int i = n_pg_guard;
        for (int k = 0; k < 8; k++) { q[k] = 0xDEAD0000u | (uint32_t)(i << 4) | (uint32_t)k; q[8 + 16384 + k] = q[k] ^ 0xFFFFu; }
        pg_guard[n_pg_guard++] = q;
    }
    q += 8;
#endif
    return q;
}
static volatile int page_req;
static void *volatile page_resp;
uint32_t g_pages_taken, g_pages_reclaimed;
/* a page from the heap after freeing copied texture uploads looked up at least min_age frames ago
   (oldest first; the stage ending's pictures stay in RAM, 3.4 MB, and the second game's growth then
   found no page: "OUT OF MEMORY"), else 0 */
static void *page_from_reclaim(uint32_t min_age)
{
    for (int tries = 0; tries < 16; tries++) {
        if (!r3d_tex_reclaim(min_age, 65536)) return NULL;
        void *p = memalign(32, 65536);
        if (p) { g_pages_reclaimed++; return p; }
    }
    return NULL;
}
static void render_serve_page(void)
{
    if (!page_req) return;
    page_resp = page_from_reclaim(600);   /* copies unused for 10 s first */
    if (page_resp) { page_req = 0; return; }
    page_resp = ar_steal_page();
    if (!page_resp) page_resp = page_from_reclaim(0);   /* rather a missing old picture than a stop */
    if (!page_resp) {
        /* the arena is held by models still loading (a stage start's scene load reserves memory for
           thousands; the profiling builds, 64 KB shorter, ran out of memory at stage 2 here): wait
           for them to land, then flush and try again (the game waits up to 3 s) */
        uint64_t t0 = timer_ms_gettime64();
        for (;;) {
            int loading = 0;
            for (int k = 0; k < MC_SLOTS && !loading; k++) loading = mc[k].loading;
            if (!loading || timer_ms_gettime64() - t0 > 2500) break;
            thd_sleep(5);
        }
        page_resp = ar_steal_page();
    }
    if (page_resp) g_pages_taken++;
    dbglog(DBG_INFO, "model cache gave a 64 KB page to the game: %s (%lu so far)\n", page_resp ? "yes" : "no",
           (unsigned long)g_pages_taken);
    page_req = 0;
}
extern kthread_t *g_render_thd, *g_loader_thd;
void *render_take_page(void)
{
    if (!ar_base) return NULL;
    if (thd_get_current() == g_render_thd) {
        void *p = page_from_reclaim(600);
        if (p) return p;
        p = ar_steal_page();
        if (!p) p = page_from_reclaim(0);
        if (p) g_pages_taken++;
        return p;
    }
    page_resp = NULL;
    page_req = 1;
    dbglog(DBG_INFO, "heap full: asking the model cache for a 64 KB page\n");
    uint64_t t0 = timer_ms_gettime64();
    while (page_req && timer_ms_gettime64() - t0 < 3000) thd_sleep(1);   /* served within a frame */
    if (page_req) dbglog(DBG_ERROR, "the renderer did not answer the page request\n");
    return page_req ? NULL : page_resp;
}

static uint32_t mc_gen;   /* bumped whenever entries move or keys go (flush, compaction): pointers into mc[] are stale */
static void mc_flush(void)
{
    mc_gen++;
    mc_used = mc_bytes = 0;
    for (int k = 0; k < MC_SLOTS; k++) {
        if (mc[k].loading) { mc_used++; mc_bytes += ar_bytes(mc[k].m); continue; }   /* the loader is writing it: keep */
        ar_free(mc[k].m); mc[k].m = NULL; mc[k].addr = 0;
    }
}
/* drop the keys of evicted models (their data is gone; the key only remembered where they were):
   linear-probing deletion with backward shift, so no model in memory is lost. Moves entries, so only
   while nothing is queued for loading (queued loads refer to their slot). */
uint32_t g_mc_compactions;
static inline uint32_t mc_home(const mc_t *e)
{
    uint32_t addr = e->addr & 0x7FFFFFFFu;
    return ((addr * 2654435761u) ^ (e->ctab * 40503u)) & (MC_SLOTS - 1);
}
static void mc_compact(void)
{
    mc_gen++;
    for (uint32_t i = 0; i < MC_SLOTS; i++) {
        while (mc[i].addr && !mc[i].m && !mc[i].loading) {   /* a dead key: remove it, pull later ones back */
            uint32_t hole = i, j = i;
            mc[hole].addr = 0;
            mc_used--;
            for (;;) {
                j = (j + 1) & (MC_SLOTS - 1);
                if (!mc[j].addr) break;
                uint32_t h = mc_home(&mc[j]);
                int stays = hole <= j ? (hole < h && h <= j) : (hole < h || h <= j);
                if (stays) continue;
                mc[hole] = mc[j];
                mc[j].addr = 0; mc[j].m = NULL; mc[j].loading = 0;
                hole = j;
            }
        }
    }
    g_mc_compactions++;
}
#ifdef ECA_MVICTIM
/* ---- evicted pack models kept in sound RAM (a victim cache). Stages 2-3 read ~56,000 models from
   the pack in 17,000 frames (the pack has 26,328): the working set does not fit the cache, models
   are evicted and read again, and every read waits in the loader's queue with the frame's own
   (the frames drawn with a model missing were 16-17%; prefetching further ahead made it worse).
   A model the cache evicts is copied into a ring in sound RAM (most of what the sound leaves; the
   VROM cache keeps the rest, its blocks are rarely read since the pack); asked for again, it comes
   back over the G2 bus in the same frame instead of from the disc. Pack models are not changed in
   the cache, so the copy is exact. Lookup: 2-way sets keyed by pack index; an entry is valid while
   the ring has not written its length past it. */
#define MV_SETS 2048
static struct { uint16_t key, size4; uint32_t pos; } mv[MV_SETS][2];   /* key: pack index + 1 */
uint32_t g_mv_saved, g_mv_hits, g_mv_stale, g_mv_us, g_mv_kept, g_mv_scene, g_mv_ahead;
static int mp_find(uint32_t addr, uint32_t ctab);
static uint32_t mp_size(uint32_t o);
static int mc_evict_before(uint32_t limit);
static inline uint32_t mv_set(uint32_t o) { return ((o * 2654435761u) >> 16) & (MV_SETS - 1); }
static inline int mv_live(uint32_t set, int w) { return mv[set][w].key && mv_wp - mv[set][w].pos <= mv_len; }
static void mv_save(uint32_t addr, uint32_t ctab, const void *m)
{
    if (!mv_len || addr < 0x100000) return;
    const int o = mp_find(addr, ctab);
    if (o < 0) return;
    const uint32_t size = mp_size((uint32_t)o);
    if (!size || (size & 3) || size > mv_len / 16 || size > 0x3FFFCu) return;
#ifdef MV_KEEP   /* a copy still in the ring is the same bytes: none written again */
    { const uint32_t s0 = mv_set((uint32_t)o);
      if ((mv[s0][0].key == o + 1 && mv_live(s0, 0)) || (mv[s0][1].key == o + 1 && mv_live(s0, 1))) { g_mv_kept++; return; } }
#endif
    uint64_t t0 = timer_us_gettime64();
    uint32_t off = mv_wp % mv_len;
    if (off + size > mv_len) { mv_wp += mv_len - off; off = 0; }
    spu_memload(mv_base + off, m, size);
    const uint32_t set = mv_set((uint32_t)o);
    int w = mv[set][0].key == o + 1 ? 0 : mv[set][1].key == o + 1 ? 1 :
            !mv_live(set, 0) ? 0 : !mv_live(set, 1) ? 1 : mv[set][0].pos < mv[set][1].pos ? 0 : 1;
    mv[set][w].key = (uint16_t)(o + 1); mv[set][w].size4 = (uint16_t)(size >> 2); mv[set][w].pos = mv_wp;
    mv_wp += size;
    g_mv_saved++;
    g_mv_us += (uint32_t)(timer_us_gettime64() - t0);
}
static inline int mv_has(uint32_t o)
{
    const uint32_t set = mv_set(o);
    return (mv[set][0].key == o + 1 && mv_live(set, 0)) || (mv[set][1].key == o + 1 && mv_live(set, 1));
}
/* pack model o back from sound RAM into e (making room from models last drawn before frame `limit`;
   0: no eviction); 1 if it is there now */
static int mv_restore(mc_t *e, uint32_t o, uint32_t limit)
{
    if (!mv_len) return 0;
    const uint32_t set = mv_set(o);
    int w = mv[set][0].key == o + 1 ? 0 : mv[set][1].key == o + 1 ? 1 : -1;
    if (w < 0 || !mv_live(set, w)) return 0;
    const uint32_t size = (uint32_t)mv[set][w].size4 << 2;
    void *m;
    while (!(m = ar_alloc(size)) && limit && mc_evict_before(limit)) {}
    if (!m) return 0;
    if (!mv_live(set, w) || mv[set][w].key != o + 1) { ar_free(m); g_mv_stale++; return 0; }   /* the evictions' saves wrote over it */
    uint64_t t0 = timer_us_gettime64();
    spu_memread(m, mv_base + mv[set][w].pos % mv_len, size);
    g_mv_us += (uint32_t)(timer_us_gettime64() - t0);
#ifndef MV_KEEP
    mv[set][w].key = 0;
#endif
    e->m = m;
    e->loading = 0;
    mc_bytes += ar_bytes(m);
    g_mv_hits++;
    return 1;
}
#endif
/* evict every model last drawn in the oldest frame still cached (one scan frees many); the scan
   also finds the next-oldest frame, so repeated evictions need one pass each */
static uint32_t mc_next_oldest = 0xFFFFFFFFu;
/* frees the least recently drawn models, if they were last drawn before frame `limit` (never this
   frame's): mc_evict_one for a conversion or demand load, an older limit for the route prefetch */
static int mc_evict_before(uint32_t limit)
{
    uint32_t oldest = mc_next_oldest;
    if (oldest == 0xFFFFFFFFu || oldest >= mc_frame) {
        for (int k = 0; k < MC_SLOTS; k++)
            if (mc[k].m && !mc[k].loading && mc[k].last != mc_frame && mc[k].last < oldest) oldest = mc[k].last;
        if (oldest == 0xFFFFFFFFu) return 0;
    }
    if (oldest >= limit) return 0;
    uint32_t next = 0xFFFFFFFFu;
    int freed = 0;
    for (int k = 0; k < MC_SLOTS; k++) {
        if (!mc[k].m || mc[k].loading || mc[k].last == mc_frame) continue;
        if (mc[k].last <= oldest) {
            mc_bytes -= ar_bytes(mc[k].m);
#ifdef ECA_MVICTIM
            if (mc[k].addr != 0x80000000u) mv_save(mc[k].addr & 0x7FFFFFFFu, mc[k].ctab, mc[k].m);
#endif
            ar_free(mc[k].m);
            mc[k].m = NULL;
            g_mc_evict++;
            freed = 1;
        } else if (mc[k].last < next)
            next = mc[k].last;
    }
    mc_next_oldest = next;
    if (!freed) {   /* the hint was stale (those models were drawn again): a full search */
        mc_next_oldest = 0xFFFFFFFFu;
        return next != 0xFFFFFFFFu ? mc_evict_before(limit) : 0;
    }
    return 1;
}
static int mc_evict_one(void) { return mc_evict_before(mc_frame); }
/* ---- pre-converted models (build/disc/data/models.pack, dc/game/modelpack.c): index sorted by
   (address, colour table); data in first-use order. A request also queues the models that follow
   on the disc (used next) up to MP_AHEAD bytes; the loader reads neighbours in one go. */
/* in memory, by file order o (26,000+ models with the route pack: 10 bytes each, not the file's 16
   plus 2): w0 = address << 8 | colour table bits 12-19, w1 = colour table bits 0-11 << 20 | offset
   from the first model in 32-byte units; mp_sorted lists the orders by (address, colour table) */
static uint32_t (*mp_ent)[2];
static uint16_t *mp_sorted;
static uint32_t mp_base;
static inline uint32_t mp_addr(uint32_t o) { return mp_ent[o][0] >> 8; }
static inline uint32_t mp_ctab(uint32_t o) { return (mp_ent[o][0] & 0xFF) << 12 | mp_ent[o][1] >> 20; }
static uint32_t mp_count, mp_end;
static inline uint32_t mp_off(uint32_t o) { return o < mp_count ? mp_base + ((mp_ent[o][1] & 0xFFFFF) << 5) : mp_end; }
static file_t mp_file = -1;
uint32_t g_mp_loaded, g_mp_requested, g_mp_fail_alloc, g_mp_fail_slot, g_mp_fail_queue, g_mp_notfound;
#ifndef MP_AHEAD
#define MP_AHEAD (48 * 1024)
#endif
#define MQ_N 256
static struct { int slot; uint32_t off, size; uint8_t pre; } mq[MQ_N];   /* pre: a route prefetch (after the frame's own) */
static volatile uint32_t mq_head, mq_tail;
static mc_t *mc_slot(uint32_t addr, uint32_t ctab, int create);

static void route_init(void);
static void modelpack_init(void)
{
#ifdef ECA_NO_MODELPACK   /* diagnostics: every model converted at run time */
    mp_file = -1;
    return;
#endif
    uint32_t hdr[2];
    mp_file = fs_open("/cd/data/models.pack", O_RDONLY);
    if (mp_file < 0 || fs_read(mp_file, hdr, 8) != 8 || hdr[0] != 0x32504D45u) {   /* "EMP2" (format 2: modelconv.h) */
        mp_file = -1;
        dbglog(DBG_INFO, "model pack: none (models are converted at run time)\n");
        return;
    }
    if (hdr[1] > 65535) { mp_file = -1; dbglog(DBG_ERROR, "model pack: too many models\n"); return; }
    mp_ent = malloc(hdr[1] * sizeof *mp_ent);
    mp_sorted = malloc(hdr[1] * 2);
    if (!mp_ent || !mp_sorted) { mp_file = -1; return; }
    mp_count = hdr[1];
    mp_base = 8 + 16 * mp_count;   /* the first model (every offset is this plus a multiple of 32) */
    static uint32_t chunk[256][4];
    for (uint32_t k = 0; k < mp_count;) {   /* the file's index, 4 KB at a time */
        uint32_t n = mp_count - k < 256 ? mp_count - k : 256;
        if (fs_read(mp_file, chunk, n * 16) != (ssize_t)(n * 16)) { mp_file = -1; return; }
        for (uint32_t i = 0; i < n; i++, k++) {
            uint32_t addr = chunk[i][0], ctab = chunk[i][1], off = (chunk[i][2] - mp_base) >> 5, o = chunk[i][3];
            if (o >= mp_count) { mp_file = -1; return; }
            mp_ent[o][0] = addr << 8 | (ctab >> 12 & 0xFF);
            mp_ent[o][1] = (ctab & 0xFFF) << 20 | (off & 0xFFFFF);
            mp_sorted[k] = (uint16_t)o;
        }
    }
    mp_end = (uint32_t)fs_total(mp_file);
    dbglog(DBG_INFO, "model pack: %lu models\n", (unsigned long)mp_count);
#ifndef ECA_NO_ROUTE
    route_init();
#endif
}
/* ---- route prefetch: the pack is in the order a drive first shows the models (tools: ECA_ROUTEPACK
   in the Mac runner, modelpack.c), and models.route gives, per stage and course node (10 m apart),
   how far into that order the models first seen up to the node go. Each frame the renderer keeps the
   models from a little behind the ambulance to a stretch ahead loaded (and recent, so they are not
   evicted), reading them in disc order before they come into view instead of a frame too late. */
#ifndef ROUTE_BACK
#define ROUTE_BACK 4      /* nodes behind */
#endif
#ifndef ROUTE_AHEAD
#define ROUTE_AHEAD 24    /* nodes ahead (240 m; less when the window would not fit the cache) */
#endif
#ifndef ROUTE_PER_FRAME
#define ROUTE_PER_FRAME 24   /* prefetch requests per frame */
#endif
#ifndef ROUTE_KEEP
#define ROUTE_KEEP 90     /* the prefetch evicts models not drawn for this many frames (0: never evicts) */
#endif
uint32_t g_route_blk[4];
/* models a drawn frame lacked while driving: on their way (loading), or requested now and in the pack
   before the window (seen earlier on the route, evicted since), inside it, or after it */
uint32_t g_route_miss[4], g_route_lo, g_route_hi;   /* prefetch requests held back: demand loads queued, queue full, cache keys, memory */
#define ROUTE_LEGS 8
typedef struct { uint32_t header, nodes, begin, *end, ntex, *tend, *tex; } route_leg_t;   /* a course line of a stage (tex: EMR3) */
static route_leg_t route_legs[4][ROUTE_LEGS];
static int route_nlegs[4], route_ok;
uint32_t g_route_requests, g_route_node = 0xFFFFFFFFu, g_route_window_kb, g_route_ahead;
static void route_init(void)
{
    file_t f = fs_open("/cd/data/models.route", O_RDONLY);
    uint32_t hdr[2];
    if (f < 0) return;
    if (fs_read(f, hdr, 8) == 8 && (hdr[0] == 0x32524D45u || hdr[0] == 0x33524D45u) && hdr[1] <= 4) {   /* "EMR2", "EMR3" (with textures) */
        int with_tex = hdr[0] == 0x33524D45u;
        route_ok = 1;
        for (uint32_t s = 0; s < hdr[1] && route_ok; s++) {
            uint32_t nl;
            if (fs_read(f, &nl, 4) != 4 || nl > ROUTE_LEGS) { route_ok = 0; break; }
            route_nlegs[s] = (int)nl;
            for (uint32_t l = 0; l < nl; l++) {
                uint32_t h3[3];
                route_leg_t *L = &route_legs[s][l];
                if (fs_read(f, h3, 12) != 12 || h3[1] > 4096) { route_ok = 0; break; }
                L->header = h3[0]; L->nodes = h3[1]; L->begin = h3[2];
                L->end = malloc(h3[1] * 4 + 4);
                if (!L->end || fs_read(f, L->end, h3[1] * 4) != (ssize_t)(h3[1] * 4)) { route_ok = 0; break; }
                if (!with_tex) continue;
                uint32_t nt;
                if (fs_read(f, &nt, 4) != 4 || nt > 65536) { route_ok = 0; break; }
                L->ntex = nt;
                L->tend = malloc(h3[1] * 4 + 4);
                L->tex = malloc(nt * 4 + 4);
                if (!L->tend || !L->tex || fs_read(f, L->tend, h3[1] * 4) != (ssize_t)(h3[1] * 4) ||
                    fs_read(f, L->tex, nt * 4) != (ssize_t)(nt * 4)) { route_ok = 0; break; }
            }
        }
    }
    fs_close(f);
    dbglog(DBG_INFO, "model route: %s (legs per stage %d %d %d %d)\n", route_ok ? "loaded" : "none", route_nlegs[0], route_nlegs[1],
           route_nlegs[2], route_nlegs[3]);
}
/* the pack order of a model, or -1 */
static int mp_find(uint32_t addr, uint32_t ctab)
{
    uint32_t lo = 0, hi = mp_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2, o = mp_sorted[mid], a = mp_addr(o);
        if (a < addr || (a == addr && mp_ctab(o) < ctab)) lo = mid + 1;
        else hi = mid;
    }
    return (lo < mp_count && mp_addr(mp_sorted[lo]) == addr && mp_ctab(mp_sorted[lo]) == ctab) ? (int)mp_sorted[lo] : -1;
}
static uint32_t mp_size(uint32_t o) { return mp_off(o + 1) - mp_off(o); }
/* queue pack model o (and, when ahead, the next ones in file order) for the loader */
static void mp_request(uint32_t o, int ahead)
{
    uint32_t budget = ahead ? MP_AHEAD : 0;
    for (int first = 1;; first = 0) {
        mc_t *e = mc_slot(mp_addr(o), mp_ctab(o), 1);
        uint32_t size = mp_size(o);
        /* read-ahead may use half the queue: a model a frame needs must always find room */
        uint32_t room = first ? MQ_N : MQ_N / 2;
        if (!first && mq_head - mq_tail >= room) return;
        if (e && !e->m && !e->loading && mq_head - mq_tail < room) {
            void *m = ar_alloc(size);
            if (!m && first) { while (!(m = ar_alloc(size)) && mc_evict_one()) {} }
            if (!m) { if (first) g_mp_fail_alloc++; return; }
            e->m = m;
            e->loading = 1;
            mc_bytes += ar_bytes(m);
            mq[mq_head % MQ_N].slot = (int)(e - mc);
            mq[mq_head % MQ_N].off = mp_off(o);
            mq[mq_head % MQ_N].size = size;
            mq[mq_head % MQ_N].pre = 0;
            mq_head++;
            g_mp_requested++;
            sem_signal(&ld_sem);
        } else if (first && (!e || (!e->m && !e->loading))) {
            if (!e) g_mp_fail_slot++; else g_mp_fail_queue++;
            return;   /* queue full or no slot: asked again next frame */
        }
        if (size >= budget || ++o >= mp_count) return;
        budget -= size;
    }
}
static int cmp_mq(const void *a, const void *b)   /* the frame's own requests first, then prefetches; each in disc order */
{
    int i = *(const int *)a % MQ_N, j = *(const int *)b % MQ_N;
    if (mq[i].pre != mq[j].pre) return mq[i].pre - mq[j].pre;
    uint32_t x = mq[i].off, y = mq[j].off;
    return x < y ? -1 : x > y;
}
/* loader thread: read queued models in disc order, neighbours together, into their memory */
static void mq_service(void)
{
    uint8_t *bounce = ld_bounce;
    static int idx[MQ_N];
    if (mq_tail != mq_head) {   /* one batch per pass: textures and VROM get their turn */
        int n = 0;
        uint32_t head = mq_head;
        for (uint32_t q = mq_tail; q != head; q++) idx[n++] = (int)q;
        qsort(idx, n, sizeof idx[0], cmp_mq);
        for (int i = 0; i < n;) {
            uint32_t start = mq[idx[i] % MQ_N].off & ~2047u, end = mq[idx[i] % MQ_N].off + mq[idx[i] % MQ_N].size;
            int j = i + 1;
            while (j < n && mq[idx[j] % MQ_N].off >= end &&
                   ((mq[idx[j] % MQ_N].off + mq[idx[j] % MQ_N].size + 2047) & ~2047u) - start <= LD_BOUNCE) {
                end = mq[idx[j] % MQ_N].off + mq[idx[j] % MQ_N].size;
                j++;
            }
            if (bulk_pending()) {   /* a scene load goes first: these are asked for again */
                for (int k = i; k < n; k++) {
                    mc_t *e = &mc[mq[idx[k] % MQ_N].slot];
                    e->addr = 0x80000000u;   /* never matched; its memory is evicted later */
                    e->loading = 0;
                }
                break;
            }
            ssize_t got = -1;
            uint32_t len = ((end + 2047) & ~2047u) - start;
            if (len > mp_end - start) len = mp_end - start;
            if (len <= LD_BOUNCE) {
                DISC_YIELD();
                fs_seek(mp_file, start, SEEK_SET);
                got = fs_read(mp_file, bounce, len);
                if (got >= (ssize_t)(end - start)) got = (ssize_t)(end - start);
            }
            for (int k = i; k < j; k++) {
                int q = idx[k] % MQ_N;
                mc_t *e = &mc[mq[q].slot];
                if (got == (ssize_t)(end - start))
                    memcpy(e->m, bounce + (mq[q].off - start), mq[q].size);
                else
                    e->addr = 0x80000000u;   /* unusable: never matched (address 0, colour table kept) */
                e->loading = 0;
                g_mp_loaded++;
            }
            i = j;
        }
        mq_tail = head;
    }
}

/* ---- scene loading: at a scene start, the next models in first-use order (what the scene
   needs) are read in one sequential pass into the model cache while the game is held */
#define BULK_MAX 3072
typedef struct { uint32_t off, size; uint16_t slot; } bulk_t;
static bulk_t bulk[BULK_MAX];
static volatile uint32_t bulk_n, bulk_done;
volatile int g_scene_loading;
static uint32_t frame_min_order = 0xFFFFFFFFu;   /* earliest missing pack model this frame */
static uint16_t frame_missing[256];                /* this frame's missing pack models (index entries) */
static int n_frame_missing;
static int cmp_bulk(const void *a, const void *b)
{
    uint32_t x = ((const bulk_t *)a)->off, y = ((const bulk_t *)b)->off;
    return x < y ? -1 : x > y;
}
uint32_t g_scene_loads, g_scene_bytes, g_scene_ms;
uint32_t g_pop_frames, g_pop_bad, g_pop_models, g_pop_tex, g_pop_groups;   /* pop-in statistics (drawn frames) */
static uint64_t scene_t0;

static void scene_preload(uint32_t order)
{
    /* room is made as it goes, oldest models first (emptying the cache first threw away models the
       next frames needed: with the route-ordered pack each drive reloaded every model ~5 times) */
    uint32_t budget = MC_BUDGET - ar_stolen - 64 * 1024, used = 0, n = 0;
    /* first the models this frame is missing (they can be far apart in first-use order: a scene
       that reuses models first seen elsewhere made each load fetch the wrong ones and start
       another), then the ones that follow in first-use order */
    for (int f = 0; f <= n_frame_missing && n < BULK_MAX; f++) {
      uint32_t o0 = f < n_frame_missing ? frame_missing[f] : order;
      uint32_t o1 = f < n_frame_missing ? o0 + 1 : mp_count;
      for (uint32_t o = o0; o < o1 && n < BULK_MAX; o++) {
        uint32_t size = mp_size(o);
        if (used + size > budget) break;
        mc_t *e = mc_slot(mp_addr(o), mp_ctab(o), 1);
        if (!e) break;
        if (e->m || e->loading) continue;
#if defined(ECA_MVICTIM) && defined(MV_SCENE)
        if (mv_restore(e, o, mc_frame)) { used += size; g_mv_scene++; continue; }   /* from sound RAM, not the disc */
#endif
        void *m;
        while (!(m = ar_alloc(size)) && mc_evict_one()) {}
        if (!m) break;
        e->m = m; e->loading = 1;
        mc_bytes += ar_bytes(m);
        used += size;
        bulk[n].slot = (uint16_t)(e - mc);
        bulk[n].off = mp_off(o);
        bulk[n].size = size;
        n++;
      }
    }
    n_frame_missing = 0;
    if (!n) return;
    qsort(bulk, n, sizeof bulk[0], cmp_bulk);   /* the loader reads in disc order */
    bulk_done = 0;
    bulk_n = n;
    g_scene_loading = 1;
    g_scene_loads++;
    g_scene_bytes += used;
    scene_t0 = timer_ms_gettime64();
    sem_signal(&ld_sem);
}
/* loader thread: the bulk list in 64 KB reads */
uint32_t g_bulk_reads, g_bulk_us;
static void bulk_service(void)
{
    /* reads start and end on 2 KB sector boundaries: the drive DMAs whole sectors straight into
       the buffer (unaligned reads go a sector at a time through the file system's cache) */
    uint8_t *bounce = ld_bounce;
    uint64_t tp = bulk_done < bulk_n ? timer_ms_gettime64() : 0;
    uint32_t r0 = g_bulk_us;
    while (bulk_done < bulk_n) {
        uint32_t i = bulk_done, start = bulk[i].off & ~2047u, end = bulk[i].off + bulk[i].size, j = i + 1;
        while (j < bulk_n && ((bulk[j].off + bulk[j].size + 2047) & ~2047u) - start <= LD_BOUNCE) {
            end = bulk[j].off + bulk[j].size;
            j++;
        }
        uint32_t len = ((end + 2047) & ~2047u) - start;
        if (len > mp_end - start) len = mp_end - start;
        ssize_t got = -1;
        if (len <= LD_BOUNCE) {
            DISC_YIELD();
            uint64_t t0 = timer_us_gettime64();
            fs_seek(mp_file, start, SEEK_SET);
            got = fs_read(mp_file, bounce, len);
            g_bulk_us += (uint32_t)(timer_us_gettime64() - t0);
            g_bulk_reads++;
        }
        for (uint32_t k = i; k < j; k++) {
            mc_t *e = &mc[bulk[k].slot];
            if (got >= (ssize_t)(end - start))
                memcpy(e->m, bounce + (bulk[k].off - start), bulk[k].size);
            else
                e->addr = 0x80000000u;   /* unusable */
            e->loading = 0;
        }
        bulk_done = j;
    }
    if (g_scene_loading) {
#ifdef ECA_SCENELOG
        if (tp) dbglog(DBG_INFO, "SCENE %lu models, picked up after %lu ms, %lu ms total, %lu ms reading; longest tex %lu mdl %lu vrom %lu ms; wants %d; tex reads %lu wait %lu ms read %lu ms\n", (unsigned long)bulk_n,
                       (unsigned long)(tp - scene_t0), (unsigned long)(timer_ms_gettime64() - scene_t0), (unsigned long)((g_bulk_us - r0) / 1000),
                       (unsigned long)g_lt_max[0] / 1000, (unsigned long)g_lt_max[1] / 1000, (unsigned long)g_lt_max[2] / 1000, (int)g_game_wants_disc,
                       (unsigned long)g_tq_reads, (unsigned long)g_tq_wait_us / 1000, (unsigned long)g_tq_read_us / 1000);
#else
        (void)tp; (void)r0;
#endif
        g_lt_max[0] = g_lt_max[1] = g_lt_max[2] = 0;
        g_scene_ms += (uint32_t)(timer_ms_gettime64() - scene_t0);
        g_scene_loading = 0;
    }
}

static int bulk_pending(void) { return bulk_done < bulk_n; }
static int queues_pending(void) { return mq_tail != mq_head || tq_tail != tq_head || bulk_done < bulk_n; }

static mc_t *mc_slot(uint32_t addr, uint32_t ctab, int create)
{
    uint32_t key = addr | 0x80000000u;
    uint32_t h = ((addr * 2654435761u) ^ (ctab * 40503u)) & (MC_SLOTS - 1);
    for (int n = 0; n < MC_SLOTS; n++) {
        mc_t *e = &mc[h];
        if (e->addr == key && e->ctab == ctab) return e;
        if (!e->addr) {
            if (!create || mc_used > MC_SLOTS * 3 / 4) return NULL;
            e->addr = key; e->ctab = ctab; e->m = NULL; e->loading = 0;
            mc_used++;
            return e;
        }
        h = (h + 1) & (MC_SLOTS - 1);
    }
    return NULL;
}

extern uint8_t *g_ram_pages[128];   /* guest RAM, 64 KB pages, words native (never-written pages: the zero page) */
static inline uint32_t guest_r32(uint32_t a) { a &= 0x7FFFFF; return *(const uint32_t *)(g_ram_pages[a >> 16] + (a & 0xFFFC)); }
static uint32_t mp_offset_of(uint32_t order) { return mp_off(order); }
static int mc_flush_pending;   /* clear the cache's dead keys between frames (mc_compact) */
static void route_prefetch(void)
{
    if (!route_ok || mp_file < 0 || g_scene_loading) return;
    if (guest_r32(0x1F036C) != 6 || guest_r32(0x2AD0E8) != 6) { g_route_node = 0xFFFFFFFFu; return; }   /* not driving */
    uint32_t st = guest_r32(0x1F0208), tr = guest_r32(0x1F0368);
    if (st >= 4 || !tr || tr >= 0x800000) return;
    uint32_t hdr = guest_r32(tr + 0x3C);
    int l = 0;
    while (l < route_nlegs[st] && route_legs[st][l].header != hdr) l++;
    if (l == route_nlegs[st] || !route_legs[st][l].nodes) return;   /* a course line the recording never drove */
    const route_leg_t *L = &route_legs[st][l];
    uint32_t node = guest_r32(tr + 0x28), nodes = L->nodes;
    if (node >= nodes) node = nodes - 1;
    g_route_node = st << 16 | (uint32_t)l << 12 | node;
    uint32_t lo = node >= ROUTE_BACK ? L->end[node - ROUTE_BACK] : L->begin;
    /* as far ahead as fits half the cache (the frame's own models need the rest) */
    uint32_t ahead = ROUTE_AHEAD, hi;
    uint32_t budget = (MC_BUDGET - ar_stolen) / 2;
    for (;;) {
        uint32_t k = node + ahead < nodes ? node + ahead : nodes - 1;
        hi = L->end[k];
        if (hi <= lo || mp_offset_of(hi) - mp_offset_of(lo) <= budget || ahead <= 2) break;
        ahead -= 2;
    }
    g_route_ahead = ahead;
    g_route_window_kb = hi > lo ? (mp_offset_of(hi) - mp_offset_of(lo)) >> 10 : 0;
    g_route_lo = lo; g_route_hi = hi;
#if defined(ECA_MVICTIM) && defined(MV_AHEAD)
    {   /* models in the sound-RAM ring, further ahead than the disc prefetch goes: a G2 copy each,
           no disc read, so not held for the frame's loads; the window as much as fits 3/4 of the cache */
#ifndef MV_PER_FRAME
#define MV_PER_FRAME 32
#endif
        uint32_t a2 = MV_AHEAD, hi2;
        const uint32_t budget2 = (MC_BUDGET - ar_stolen) / 4 * 3;
        for (;;) {
            uint32_t k = node + a2 < nodes ? node + a2 : nodes - 1;
            hi2 = L->end[k];
            if (hi2 <= lo || mp_offset_of(hi2) - mp_offset_of(lo) <= budget2 || a2 <= ahead) break;
            a2 -= 4;
        }
        int r = 0;
        for (uint32_t o = lo; o < hi2 && o < mp_count && r < MV_PER_FRAME; o++) {
            if (!mv_has(o)) continue;
            mc_t *e = mc_slot(mp_addr(o), mp_ctab(o), 0);
            if (e && (e->m || e->loading)) { if (e->m && e->last < mc_frame - 1) e->last = mc_frame - 1; continue; }
            if (!e && !(e = mc_slot(mp_addr(o), mp_ctab(o), 1))) continue;
            if (mv_restore(e, o, ROUTE_KEEP && mc_frame > ROUTE_KEEP ? mc_frame - ROUTE_KEEP : 0)) { e->last = mc_frame - 1; r++; g_mv_ahead++; }
        }
    }
#endif
    /* only while the frame's own loads are done, a few at a time (they would wait behind these) */
    int issued = 0, demand = 0;
    for (uint32_t q = mq_tail; q != mq_head; q++) demand += !mq[q % MQ_N].pre;
    /* the window's cache entries found last frame, while the window and the table stay put (a hash
       lookup per model per frame was most of this function); each still checked against its key (the
       loader thread re-keys failed loads), and entries not found are looked up again */
    enum { RP_MAX = 2048 };
    static mc_t *rp_slot[RP_MAX];
    static uint32_t rp_lo, rp_hi, rp_gen = 0xFFFFFFFFu;
    if (lo != rp_lo || hi != rp_hi || mc_gen != rp_gen) {
        memset(rp_slot, 0, sizeof rp_slot);
        rp_lo = lo; rp_hi = hi; rp_gen = mc_gen;
    }
    for (uint32_t o = lo; o < hi && o < mp_count; o++) {
#ifdef ECA_RBENCH
        g_route_scanned++;
#endif
        uint32_t ri = o - lo;
        mc_t *e = ri < RP_MAX ? rp_slot[ri] : NULL;
        if (e && (e->addr != (mp_addr(o) | 0x80000000u) || e->ctab != mp_ctab(o))) e = NULL;   /* the loader re-keys failed loads */
        if (!e) {
            e = mc_slot(mp_addr(o), mp_ctab(o), 0);   /* (no new key until a load starts: keys fill the table) */
            if (ri < RP_MAX) rp_slot[ri] = e;
        }
        if (e && (e->m || e->loading)) {   /* in the window: keep it (just older than this frame's models) */
            if (e->last < mc_frame - 1) e->last = mc_frame - 1;
            continue;
        }
        if (issued >= ROUTE_PER_FRAME) continue;
        if (demand) { g_route_blk[0]++; issued = ROUTE_PER_FRAME; continue; }
        if (mq_head - mq_tail >= MQ_N / 2) { g_route_blk[1]++; issued = ROUTE_PER_FRAME; continue; }
        if (mc_used > MC_SLOTS / 2) {   /* most keys are evicted models': have them cleared between frames */
            g_route_blk[2]++; issued = ROUTE_PER_FRAME; mc_flush_pending = 1; continue;
        }
        if (!e && !(e = mc_slot(mp_addr(o), mp_ctab(o), 1))) continue;
#ifdef ECA_MVICTIM
        if (mv_restore(e, o, ROUTE_KEEP && mc_frame > ROUTE_KEEP ? mc_frame - ROUTE_KEEP : 0)) { e->last = mc_frame - 1; issued++; continue; }
#endif
        uint32_t size = mp_size(o);
        void *m;
        /* room from models not drawn for ROUTE_KEEP frames (the window's own are marked drawn
           last frame above, the frame's models this frame): without it the prefetch stopped for
           good once the cache had filled */
        while (!(m = ar_alloc(size)) && ROUTE_KEEP && mc_frame > ROUTE_KEEP && mc_evict_before(mc_frame - ROUTE_KEEP)) {}
        if (!m) { g_route_blk[3]++; issued = ROUTE_PER_FRAME; continue; }   /* the window waits */
        e->m = m; e->loading = 1; e->last = mc_frame - 1;
        mc_bytes += ar_bytes(m);
        mq[mq_head % MQ_N].slot = (int)(e - mc);
        mq[mq_head % MQ_N].off = mp_off(o);
        mq[mq_head % MQ_N].size = size;
        mq[mq_head % MQ_N].pre = 1;
        mq_head++;
        g_route_requests++;
        issued++;
        sem_signal(&ld_sem);
    }
}
/* the textures the route first draws from a little behind the ambulance to a stretch ahead
   (models.route EMR3): kept loaded, and missing ones read before they come into view. After the
   frame's emission, so its own requests are queued first. */
#ifndef ROUTE_TEX_AHEAD
#define ROUTE_TEX_AHEAD 24
#endif
#define ROUTE_TEX_GETS 16   /* texture cache searches per frame (a search scans every entry) */
static void route_tex_prefetch(void)
{
    if (g_route_node == 0xFFFFFFFFu || tq_head - tq_tail > 8) return;
    uint32_t st = g_route_node >> 16, l = (g_route_node >> 12) & 15, node = g_route_node & 0xFFF;
    const route_leg_t *L = &route_legs[st][l];
    if (!L->ntex) return;
    uint32_t lo = node >= ROUTE_BACK ? L->tend[node - ROUTE_BACK] : 0;
    uint32_t k = node + ROUTE_TEX_AHEAD < L->nodes ? node + ROUTE_TEX_AHEAD : L->nodes - 1, hi = L->tend[k];
    uint32_t calls = g_tex_get_calls;
    tex_pf = 1;
    for (uint32_t i = lo; i < hi && i < L->ntex && g_tex_get_calls - calls < ROUTE_TEX_GETS; i++) {
        if (tq_head - tq_tail >= TQ_N / 2) break;
        tex_for_desc(L->tex[i]);
    }
    tex_pf = 0;
}
static const pmodel_t *get_model(uint32_t addr, uint32_t ctab)
{
    /* the game's start-up pass (frames ~4-400, behind the boot check screen) touches every object
       once: 3.4 MB nobody sees. Loading it would only evict what the attract needs. */
    if (g_r3d_frames < 400) return NULL;
    uint32_t key = addr | 0x80000000u;   /* addr 0 is a valid key */
    uint32_t h = ((addr * 2654435761u) ^ (ctab * 40503u)) & (MC_SLOTS - 1);
    mc_t *e;
    for (;;) {
        e = &mc[h];
        if (!e->addr || (e->addr == key && e->ctab == ctab)) break;
        h = (h + 1) & (MC_SLOTS - 1);
    }
    if (!e->addr) {
        /* full of keys: start over at the next frame. Flushing here freed models that earlier draws
           of this frame still pointed to (the next conversions reused that memory: garbage models,
           and a render pass looping over billions of groups) */
        if (mc_used > MC_SLOTS * 3 / 4) mc_flush_pending = 1;
        if (mc_used >= MC_SLOTS - 64) return NULL;
        e->addr = key; e->ctab = ctab; e->m = NULL;
        mc_used++;
#ifdef ECA_USELOG
        if (addr >= 0x100000) {   /* first use of each model (polygon RAM ones change every frame) */
            static uint8_t seen_m[1 << 15];   /* hash of (address, colour table) */
            uint32_t hh = (addr * 2654435761u ^ ctab * 40503u) >> 14;
            if (!(seen_m[hh >> 3] & (1 << (hh & 7)))) {
                seen_m[hh >> 3] |= (uint8_t)(1 << (hh & 7));
                dbglog(DBG_INFO, "U M %06lX %05lX %lu\n", (unsigned long)addr, (unsigned long)ctab, (unsigned long)g_r3d_frames);
            }
        }
#endif
    }
    if (e->loading) { e->last = mc_frame; g_cv_deferred++; if (g_route_node != 0xFFFFFFFFu) g_route_miss[0]++; return NULL; }   /* on its way from the model pack */
    if (e->m && addr < 0x100000 && e->last != mc_frame) {   /* polygon RAM: convert each frame (they change: a
                                                                   hash of what each conversion read matched 1,228
                                                                   times in 35,700, the radio portrait's head always) */
        mc_bytes -= ar_bytes(e->m); ar_free(e->m); e->m = NULL;
    }
    if (!e->m) {
        if (addr >= 0x100000 && e->last + 1 == mc_frame) g_flick_models++;   /* drawn last frame, gone now: flicker */
        int pk = addr >= 0x100000 ? mp_find(addr, ctab) : -1;
        if (pk < 0 && addr >= 0x100000) g_mp_notfound++;
#ifdef ECA_MVICTIM
        if (pk >= 0 && mv_restore(e, (uint32_t)pk, mc_frame)) goto have;   /* back from sound RAM, this frame */
#endif
        if (pk >= 0) {   /* pre-converted: queue it and the models used after it */
            if ((uint32_t)pk < frame_min_order) frame_min_order = (uint32_t)pk;
            if (n_frame_missing < 256) frame_missing[n_frame_missing++] = (uint16_t)pk;
            if (g_route_node != 0xFFFFFFFFu) g_route_miss[(uint32_t)pk < g_route_lo ? 1 : (uint32_t)pk < g_route_hi ? 2 : 3]++;
            if (g_scene_loading) { e->last = mc_frame; g_cv_deferred++; return NULL; }
            mp_request(pk, 1);
            e->last = mc_frame;
            g_cv_deferred++;   /* pending: counts for the frame hold */
            return NULL;
        }
        e->m = convert_model(addr, ctab);
        if (!e->m) return NULL;
        mc_bytes += ar_bytes(e->m);
    }
#ifdef ECA_MVICTIM
have:
#endif
    if (e->last != mc_frame) { g_ws_cur += e->m->bytes; g_ws_models++; }
    e->last = mc_frame;
    g_mc_bytes = mc_bytes;
    return e->m;
}

/* ---- draws collected during the walk, then emitted list by list */
#define MAX_VPS 16
static vp_t vps[MAX_VPS];
static int nvps;
typedef struct { const pmodel_t *m; float mat[12]; uint8_t vp, mask; uint16_t toff; float nscale; } draw_t;

/* a culling node's texture offset (node word 2, bit 15: x/32 in bits 7-12, y/32 in bits 0-4, page
   in bit 14) moves the textures of every model below it on the sheet, as Supermodel's New3D does
   (base x + offset x, base y + offset y, page ^ offset page). Kept as a descriptor delta: x/32 in
   bits 0-5, y/32 in 6-10, page in 11. Stage 1's intro drew its buildings and road from the wrong
   part of the sheet without it. */
static inline uint32_t td_offset(uint32_t d, uint32_t toff)
{
    if (!toff || d == TD_NONE) return d;
    uint32_t x = ((d & 63) + (toff & 63)) & 63, y = (((d >> 6) & 31) + ((toff >> 6) & 31)) & 31;
    return (d & ~0xFFFu) | x | (y << 6) | ((d ^ toff) & 0x800);
}
#define MAX_DRAWS 2048
static draw_t draws[MAX_DRAWS];
static int ndraws;

/* -1 when the sphere (model centre c, radius r, matrix m with scale s) is outside the viewport,
   else a mask of the planes it crosses (bit 0 near, 1 left, 2 right, 3 bottom, 4 top) */
uint32_t g_vp_draws[16], g_vp_info[16], g_vp_count, g_vp_culled[16];
/* ECA_RTT_EVERY=<n>: the small viewport (the patient's portrait, rendered to a texture) walked and
   rendered every n-th drawn frame; between, the last texture is shown again */
#ifndef ECA_RTT_EVERY
#define ECA_RTT_EVERY 1
#endif
static uint32_t vp_node[16], rtt_last_node, rtt_ctr, g_rtt_reused;
static int rtt_reuse_now;
volatile int g_prof_small;   /* the renderer is on a small viewport (ECA_PCPROF_SMALLVP) */
uint64_t g_clip_strips[3], g_vp_walk_us[2], g_vp_emit_us[2];
static int sphere_planes(const float *m, const float *c, float r, const vp_t *vp)
{
    float x = m[0] * c[0] + m[1] * c[1] + m[2] * c[2] + m[3];
    float y = m[4] * c[0] + m[5] * c[1] + m[6] * c[2] + m[7];
    float z = m[8] * c[0] + m[9] * c[1] + m[10] * c[2] + m[11];
    float d = -z;
    float dist[5] = { d - NEAR_Z, (x - vp->l * d) * vp->inv_n[0], (vp->r * d - x) * vp->inv_n[1],
                      (y - vp->b * d) * vp->inv_n[2], (vp->t * d - y) * vp->inv_n[3] };
    int mask = 0;
    for (int k = 0; k < 5; k++) {
        if (dist[k] < -r) return -1;
        if (dist[k] < r) mask |= 1 << k;
    }
    return mask;
}

/* the colour table: one register, as Supermodel's New3D (m_colorTableAddr): a node with one sets it
   (after its siblings were walked) for everything drawn after it, in its subtree or not, and in later
   frames; 0x400 at power-on. Scoped to the node's subtree, as before (-DECA_CTAB_SCOPED), walls on
   Cermak Street read another table: their colour was black, and the texture is multiplied by it. */
static uint32_t g_ctab = 0x400;
static void draw_model(uint32_t addr, const mat34 *mm, const vp_t *vp, uint32_t ctab, uint32_t toff)
{
#ifndef ECA_CTAB_SCOPED
    ctab = g_ctab;   /* the colour table register as the walk left it (see g_ctab) */
#endif
    if (ndraws >= MAX_DRAWS) return;
#ifdef ECA_ONLY_MODEL   /* diagnostics: the small viewports draw only this model */
    if (!vp->full && (addr & 0xFFFFFF) != ECA_ONLY_MODEL) return;
#endif
#ifdef ECA_SKIP_MODEL   /* diagnostics: ... or all but this one */
    if (!vp->full && (addr & 0xFFFFFF) == ECA_SKIP_MODEL) return;
#endif
    const pmodel_t *m = get_model(addr & 0xFFFFFF, ctab); WK(5);
#ifdef ECA_VPLOG
    if (!vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done) {
        const float *A = mm->m;
        dbglog(DBG_INFO, "SVM f %lu model %06lX ctab %05lX %s groups %lu r %.1f at %.1f %.1f %.1f\n", (unsigned long)g_r3d_frames,
               (unsigned long)(addr & 0xFFFFFF), (unsigned long)ctab, m ? "ok" : "MISSING", m ? (unsigned long)m->groups : 0,
               m ? m->r : 0.0f, A[3], A[7], A[11]);
    }
#endif
#ifdef ECA_VPLOG
    if (m && !vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done && m->groups) {
        const pgroup_t *gr = pm_groups(m);
        const ppoly_t *st = (const ppoly_t *)(gr + 1);
        dbglog(DBG_INFO, "SVS model %06lX grp0 tex %08lX flags %04X poly0 colour %08lX info %02X nrm %d %d %d\n", (unsigned long)(addr & 0xFFFFFF),
               (unsigned long)gr->tex, gr->flags, (unsigned long)pm_cols(m)[st->info & 63], st->info, st->nx, st->ny, st->nz);
    }
#endif
    if (!m || !m->groups) { WK(7); return; }
    const float *a = mm->m;
    float sc = 0;
    for (int col = 0; col < 3; col++) {
        float l = a[col] * a[col] + a[4 + col] * a[4 + col] + a[8 + col] * a[8 + col];
        if (l > sc) sc = l;
    }
    sc = sqrtf(sc);
    int mask = sphere_planes(a, m->c, m->r * sc, vp);
#ifdef ECA_VPLOG
    if (!vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done) {
        float cx = a[0] * m->c[0] + a[1] * m->c[1] + a[2] * m->c[2] + a[3], cy = a[4] * m->c[0] + a[5] * m->c[1] + a[6] * m->c[2] + a[7],
              cz = a[8] * m->c[0] + a[9] * m->c[1] + a[10] * m->c[2] + a[11];
        dbglog(DBG_INFO, "SVC model %06lX mask %d centre %.2f %.2f %.2f r %.2f scale %.3f vp l %.3f r %.3f b %.3f t %.3f\n", (unsigned long)(addr & 0xFFFFFF),
               mask, cx, cy, cz, m->r * sc, sc, vp->l, vp->r, vp->b, vp->t);
    }
#endif
    if (mask < 0) { g_render_culled++; WK(6); g_vp_culled[(vp - vps) & 15]++; return; }
    if (vp->full) mask &= 1;   /* the PVR clips to the screen; only the near plane matters */
    g_vp_draws[(vp - vps) & 15]++;
    draw_t *d = &draws[ndraws++];
    d->m = m;
    mat_copy((mat34 *)d->mat, mm);
    d->vp = (uint8_t)(vp - vps);
    d->mask = (uint8_t)(mask | (m->lists & 7) << 5);   /* bits 0-4 the planes to clip, 5-7 the lists the model is in */
    d->toff = (uint16_t)toff;
    d->nscale = (sc > 0 ? 1.0f / sc : 1.0f) / 127.0f;
}

/* ---- emission (as dc/viewer: direct rendering, ftrv) */
static pvr_dr_state_t dr_state;
typedef struct { float x, y, z, u, v; uint32_t argb; } vv_t;
static matrix_t xm __attribute__((aligned(32)));
static float e_sun[3], e_amb, e_sun_i;
static uint32_t e_verts;
uint32_t g_vert_limit_hits, g_vert_max;   /* draws dropped at the vertex buffer's limit; the most vertices a frame sent */
#ifndef VBUF_BYTES   /* the TA's vertex buffer (KOS keeps two): a busy street sends ~41,000 vertices; at 1 MB the
                        limit below dropped the frame's last draws, the translucent list (glass walls: their
                        inner sky shells showed instead) */
#define VBUF_BYTES (1536 * 1024)
#endif
#define VERT_LIMIT ((VBUF_BYTES / 32) * 9 / 10)

static inline uint32_t shade_colour(uint32_t c, const ppoly_t *s, int lit)
{
#ifdef ECA_NO_LIGHTING   /* diagnostics: every polygon at full brightness */
    lit = 0;
#endif
    if (lit) {
        float dot = s->nx * e_sun[0] + s->ny * e_sun[1] + s->nz * e_sun[2];
        float shade = e_amb + (dot > 0 ? dot : 0) * e_sun_i;
        if (shade < 1.0f) {
            uint32_t sh = (uint32_t)(int32_t)(shade * 256.0f);   /* 0 <= sh < 256: a signed conversion (an unsigned one tests against 2^31 first) */
            c = (((c >> 16) & 0xFF) * sh >> 8) << 16 | (((c >> 8) & 0xFF) * sh >> 8) << 8 | ((c & 0xFF) * sh >> 8);
        }
    }
    return c;
}

static void emit_poly(const vv_t *in, int n, const vp_t *vp, int mask)
{
    const float vl = vp->l, vr = vp->r, vb = vp->b, vt = vp->t;   /* (locals: see emit_list) */
    const float pxa = vp->px_a, pxb = vp->px_b, pya = vp->py_a, pyb = vp->py_b, zs = vp->zscale;
    vv_t buf_a[12], buf_b[12];
    const vv_t *src = in;
    vv_t *dst = buf_a;
    int count = n;
    for (int plane = 0; plane < 5; plane++) {
        if (!(mask & (1 << plane))) continue;
        int out = 0;
        for (int i = 0; i < count; i++) {
            const vv_t *a = &src[i], *b = &src[i + 1 == count ? 0 : i + 1];   /* (a modulo: a library division per edge) */
            float za = -a->z, zb = -b->z, da, db;
            switch (plane) {
            case 0: da = za - NEAR_Z; db = zb - NEAR_Z; break;
            case 1: da = a->x - vl * za; db = b->x - vl * zb; break;
            case 2: da = vr * za - a->x; db = vr * zb - b->x; break;
            case 3: da = a->y - vb * za; db = b->y - vb * zb; break;
            default: da = vt * za - a->y; db = vt * zb - b->y; break;
            }
            if (da >= 0 && out < 11) dst[out++] = *a;
            if ((da >= 0) != (db >= 0) && out < 11) {
                float t = da / (da - db);
                vv_t *o = &dst[out++];
                o->x = a->x + (b->x - a->x) * t;
                o->y = a->y + (b->y - a->y) * t;
                o->z = a->z + (b->z - a->z) * t;
                o->u = a->u + (b->u - a->u) * t;
                o->v = a->v + (b->v - a->v) * t;
                o->argb = a->argb;
            }
        }
        if (out < 3) return;
        count = out;
        src = dst;
        dst = (dst == buf_a) ? buf_b : buf_a;
    }
    int order[12], k = 0, lo = 1, hi = count - 1;
    order[k++] = 0;
    while (lo <= hi) { order[k++] = lo++; if (lo <= hi) order[k++] = hi--; }
    for (int i = 0; i < count; i++) {
        const vv_t *p = &src[order[i]];
        float iz = shz_inv_sqrtf_fsrra(p->z * p->z);   /* -1/z, z < 0 after near clipping */
        pvr_vertex_t *v = pvr_dr_target(dr_state);
        v->flags = (i == count - 1) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v->x = pxb + pxa * p->x * iz;
        v->y = pyb - pya * p->y * iz;
        v->z = iz * zs;
        v->u = p->u; v->v = p->v;
        v->argb = p->argb; v->oargb = 0;
        pvr_dr_commit(v);
    }
    e_verts += count;
    g_render_polys++;
}

static void emit_strip(const vv_t *in, int n, const vp_t *vp)
{
    const float pxa = vp->px_a, pxb = vp->px_b, pya = vp->py_a, pyb = vp->py_b, zs = vp->zscale;
    for (int i = 0; i < n; i++) {
        const vv_t *p = &in[i];
        float iz = shz_inv_sqrtf_fsrra(p->z * p->z);   /* -1/z, z < 0 after near clipping */
        pvr_vertex_t *v = pvr_dr_target(dr_state);
        v->flags = (i == n - 1) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v->x = pxb + pxa * p->x * iz;
        v->y = pyb - pya * p->y * iz;
        v->z = iz * zs;
        v->u = p->u; v->v = p->v;
        v->argb = p->argb; v->oargb = 0;
        pvr_dr_commit(v);
    }
    e_verts += n;
    g_render_polys++;
}

/* The inside path (a draw no plane crosses) in SH-4 assembly: ea_group_b / ea_group_w (byte or
   16-bit corner indices) send one group's polygons, doing what emit_polys does for them in C
   (ECA_EMIT_C: the C version; ECA_EMIT_VERIFY: both, compared). Per polygon: the back-face test,
   the colour (lit: the sun and ambient light), then the corners. The C version's floating-point
   operations are kept in the same order, so the two give the same bits.
   The corners (3 or 4) fill the 16 float registers, one 4-vector each: every corner's index and
   16-bit position are loaded and converted first, then the transforms (FTRV) are issued back to
   back, then every corner's 1/w (FSRRA), then the scaling and the stores, so on the SH-4 no result
   is used right after the instruction making it (FTRV takes 4-7 cycles). A 32-byte vertex goes
   straight into the store queue: integers at displacements from the queue address, the three
   floats by pre-decrement (FMOV has no displacement form), then PREF sends it. KOS's store-queue
   address (pvr_dr_addr, alternating between the two queues) stays in a register for the group.
   Registers: r4 the polygon (its indices once past the header), r5 polygons left, r6 the
   vertices, r7 the ea_k_t below, r8 the queue address, r9 the colour, r10 PVR_CMD_VERTEX, r11 32;
   corner pointers r1, r2, r3, r12; r13, r14 temporaries. */
typedef struct {
    uint32_t sq;            /*  0: in: pvr_dr_addr; out: the address after the group */
    const uint32_t *cols;   /*  4 */
    uint32_t a8;            /*  8: alpha << 24 */
    uint32_t lit;           /* 12 */
    uint32_t culled, quads; /* 16, 20: out, added to */
    float eye[3];           /* 24: the eye in the model's quantized coordinates */
    float sun[3], amb, sun_i, k256;   /* 36 .. 56: e_sun, e_amb, e_sun_i, 256 */
    uint32_t m00ff00ff;     /* 60: the red and blue channels' mask */
} ea_k_t;
uint32_t ea_group_b(const uint8_t *pp, uint32_t np, const pqv_t *V, ea_k_t *k);
uint32_t ea_group_w(const uint8_t *pp, uint32_t np, const pqv_t *V, ea_k_t *k);
#define EA_IX8(P)  "mov.b @r4+," P "\n\textu.b " P "," P "\n\t"
#define EA_IX16(P) "mov.w @r4+," P "\n\textu.w " P "," P "\n\t"
#define EA_Q8  "mov.b @r1,r2\n\textu.b r2,r2\n\t"   /* the first corner's index, r1 at the indices */
#define EA_Q16 "mov.w @r1,r2\n\textu.w r2,r2\n\t"
/* corner pointer P = V + 10 * index; x, y, z (16-bit) -> F0, F1, F2; F3 = 1; P is left at uh */
#define EA_LOAD(IX, P, F0, F1, F2, F3) \
    IX(P) "mov " P ",r13\n\tshll2 r13\n\tadd r13," P "\n\tadd " P "," P "\n\tadd r6," P "\n\t" \
    "mov.w @" P "+,r13\n\tmov.w @" P "+,r14\n\tlds r13,fpul\n\tmov.w @" P "+,r13\n\t" \
    "float fpul," F0 "\n\tlds r14,fpul\n\tfloat fpul," F1 "\n\tlds r13,fpul\n\tfloat fpul," F2 "\n\tfldi1 " F3 "\n\t"
#define EA_RW(F3) "fmul " F3 "," F3 "\n\tfsrra " F3 "\n\t"   /* 1/w (w > 0 on this path) */
#define EA_SCALE(F0, F1, F2, F3) "fmul " F3 "," F0 "\n\tfmul " F3 "," F1 "\n\tfmul " F3 "," F2 "\n\t"
#ifdef ECA_EMIT_VERIFY   /* the corners one after another into a RAM buffer (see emit_list) */
#define EA_NEXT "add r11,r8\n\t"
#else
#define EA_NEXT "xor r11,r8\n\t"
#endif
#ifdef ECA_EMIT_VERIFY
#define EA_OZ "mov #0,r13\n\tmov.l r13,@(28,r8)\n\t"   /* each corner has its own slot */
#define EA_OZ0 ""
#else   /* oargb: both store queues' word 28 zeroed once per call (they keep it; nothing else is sent in between) */
#define EA_OZ ""
#define EA_OZ0 "mov #0,r13\n\tmov r8,r14\n\tmov.l r13,@(28,r14)\n\txor r11,r14\n\tmov.l r13,@(28,r14)\n\t"
#endif
#define EA_FL "mov.l r10,@r8\n\t"
#define EA_EOL "mov #-16,r13\n\tshll16 r13\n\tshll8 r13\n\tmov.l r13,@r8\n\t"   /* 0xF0000000 */
/* flags, x, y, z, u, v, argb, oargb = 0 */
#define EA_STORE(FLAG, P, F0, F1, F2) \
    EA_NEXT FLAG "mov.w @" P "+,r13\n\tmov.w @" P ",r14\n\tshll16 r13\n\tshll16 r14\n\t" \
    "mov.l r13,@(16,r8)\n\tmov.l r14,@(20,r8)\n\tmov.l r9,@(24,r8)\n\t" EA_OZ \
    "mov r8,r14\n\tadd #16,r14\n\tfmov.s " F2 ",@-r14\n\tfmov.s " F1 ",@-r14\n\tfmov.s " F0 ",@-r14\n\tpref @r8\n\t"
#define EA_TRI(IX) \
    EA_LOAD(IX, "r1", "fr0", "fr1", "fr2", "fr3") EA_LOAD(IX, "r2", "fr4", "fr5", "fr6", "fr7") \
    EA_LOAD(IX, "r3", "fr8", "fr9", "fr10", "fr11") \
    "ftrv xmtrx,fv0\n\tftrv xmtrx,fv4\n\tftrv xmtrx,fv8\n\t" EA_RW("fr3") EA_RW("fr7") EA_RW("fr11") \
    EA_SCALE("fr0", "fr1", "fr2", "fr3") EA_SCALE("fr4", "fr5", "fr6", "fr7") EA_SCALE("fr8", "fr9", "fr10", "fr11") \
    EA_STORE(EA_FL, "r1", "fr0", "fr1", "fr2") EA_STORE(EA_FL, "r2", "fr4", "fr5", "fr6") \
    EA_STORE(EA_EOL, "r3", "fr8", "fr9", "fr10")
#define EA_QUAD(IX) \
    EA_LOAD(IX, "r1", "fr0", "fr1", "fr2", "fr3") EA_LOAD(IX, "r2", "fr4", "fr5", "fr6", "fr7") \
    EA_LOAD(IX, "r3", "fr8", "fr9", "fr10", "fr11") EA_LOAD(IX, "r12", "fr12", "fr13", "fr14", "fr15") \
    "ftrv xmtrx,fv0\n\tftrv xmtrx,fv4\n\tftrv xmtrx,fv8\n\tftrv xmtrx,fv12\n\t" \
    EA_RW("fr3") EA_RW("fr7") EA_RW("fr11") EA_RW("fr15") \
    EA_SCALE("fr0", "fr1", "fr2", "fr3") EA_SCALE("fr4", "fr5", "fr6", "fr7") \
    EA_SCALE("fr8", "fr9", "fr10", "fr11") EA_SCALE("fr12", "fr13", "fr14", "fr15") \
    EA_STORE(EA_FL, "r1", "fr0", "fr1", "fr2") EA_STORE(EA_FL, "r2", "fr4", "fr5", "fr6") \
    EA_STORE(EA_FL, "r3", "fr8", "fr9", "fr10") EA_STORE(EA_EOL, "r12", "fr12", "fr13", "fr14")
/* single-sided polygons: corner 0 was loaded and converted by the back-face test (fr12-fr14, its
   pointer at uh in r14); only its index is stepped over (ISZ bytes) */
#define EA_TRI0(IX, ISZ) \
    "mov r14,r1\n\tadd #" ISZ ",r4\n\tfldi1 fr15\n\t" \
    EA_LOAD(IX, "r2", "fr4", "fr5", "fr6", "fr7") EA_LOAD(IX, "r3", "fr8", "fr9", "fr10", "fr11") \
    "ftrv xmtrx,fv12\n\tftrv xmtrx,fv4\n\tftrv xmtrx,fv8\n\t" EA_RW("fr15") EA_RW("fr7") EA_RW("fr11") \
    EA_SCALE("fr12", "fr13", "fr14", "fr15") EA_SCALE("fr4", "fr5", "fr6", "fr7") EA_SCALE("fr8", "fr9", "fr10", "fr11") \
    EA_STORE(EA_FL, "r1", "fr12", "fr13", "fr14") EA_STORE(EA_FL, "r2", "fr4", "fr5", "fr6") \
    EA_STORE(EA_EOL, "r3", "fr8", "fr9", "fr10")
#define EA_QUAD0(IX, ISZ) \
    "mov r14,r1\n\tadd #" ISZ ",r4\n\tfldi1 fr15\n\t" \
    EA_LOAD(IX, "r2", "fr4", "fr5", "fr6", "fr7") EA_LOAD(IX, "r3", "fr8", "fr9", "fr10", "fr11") \
    EA_LOAD(IX, "r12", "fr0", "fr1", "fr2", "fr3") \
    "ftrv xmtrx,fv12\n\tftrv xmtrx,fv4\n\tftrv xmtrx,fv8\n\tftrv xmtrx,fv0\n\t" \
    EA_RW("fr15") EA_RW("fr7") EA_RW("fr11") EA_RW("fr3") \
    EA_SCALE("fr12", "fr13", "fr14", "fr15") EA_SCALE("fr4", "fr5", "fr6", "fr7") \
    EA_SCALE("fr8", "fr9", "fr10", "fr11") EA_SCALE("fr0", "fr1", "fr2", "fr3") \
    EA_STORE(EA_FL, "r1", "fr12", "fr13", "fr14") EA_STORE(EA_FL, "r2", "fr4", "fr5", "fr6") \
    EA_STORE(EA_FL, "r3", "fr8", "fr9", "fr10") EA_STORE(EA_EOL, "r12", "fr0", "fr1", "fr2")
/* NAME: the function; IX: the index load; Q: the first corner's index; SKIP3: a triangle's bytes;
   QX: a quad's extra index (1 in r0) in bytes; ISZ: an index's bytes */
#define EA_GROUP(NAME, IX, Q, SKIP3, QX, ISZ) \
    "\t.text\n\t.align 2\n\t.global _" NAME "\n_" NAME ":\n\t" \
    "mov.l r8,@-r15\n\tmov.l r9,@-r15\n\tmov.l r10,@-r15\n\tmov.l r11,@-r15\n\tmov.l r12,@-r15\n\t" \
    "mov.l r13,@-r15\n\tmov.l r14,@-r15\n\tsts.l macl,@-r15\n\tfmov.s fr12,@-r15\n\tfmov.s fr13,@-r15\n\tfmov.s fr14,@-r15\n\tfmov.s fr15,@-r15\n\t" \
    "mov.l @r7,r8\n\tmov #-32,r10\n\tshll16 r10\n\tshll8 r10\n\tmov #32,r11\n\t" EA_OZ0 \
    "tst r5,r5\n\tbf .L" NAME "_poly\n\tbra .L" NAME "_done\n\tnop\n" \
    ".L" NAME "_poly:\n\t" \
    /* the normal (nx, ny, nz -> fr4, fr5, fr6) and info (r13); r1 = the indices */ \
    "mov r4,r1\n\tmov.b @r1+,r2\n\tlds r2,fpul\n\tfloat fpul,fr4\n\tmov.b @r1+,r2\n\tlds r2,fpul\n\tfloat fpul,fr5\n\t" \
    "mov.b @r1+,r2\n\tlds r2,fpul\n\tfloat fpul,fr6\n\tmov.b @r1+,r13\n\tmov r13,r0\n\ttst #128,r0\n\t" \
    "bf .L" NAME "_front\n\t" \
    /* single-sided: culled when n . (q0 - eye) > 0, as C: ny dy, + nx dx, + nz dz. Here d = eye - q0,
       the exact negation (so the dot is too), culled when 0 > it; q0 stays in fr12-fr14 for the
       corners and its pointer (at uh) in r14 */ \
    Q "mov r2,r3\n\tshll2 r3\n\tadd r3,r2\n\tadd r2,r2\n\tadd r6,r2\n\t" \
    "mov.w @r2+,r3\n\tlds r3,fpul\n\tfloat fpul,fr12\n\tmov.w @r2+,r3\n\tlds r3,fpul\n\tfloat fpul,fr13\n\t" \
    "mov.w @r2+,r3\n\tlds r3,fpul\n\tfloat fpul,fr14\n\tmov r2,r14\n\tmov r7,r3\n\tadd #24,r3\n\t" \
    "fmov.s @r3+,fr0\n\tfmov.s @r3+,fr1\n\tfmov.s @r3+,fr2\n\tfsub fr12,fr0\n\tfsub fr13,fr1\n\tfsub fr14,fr2\n\t" \
    "fmov fr1,fr3\n\tfmul fr5,fr3\n\tfmac fr0,fr4,fr3\n\tfmov fr2,fr0\n\tfmac fr0,fr6,fr3\n\t" \
    "fldi0 fr7\n\tfcmp/gt fr3,fr7\n\tbf .L" NAME "_front\n\t" \
    /* culled: count it, step over it */ \
    "mov.l @(16,r7),r0\n\tadd #1,r0\n\tmov.l r0,@(16,r7)\n\tmov r13,r0\n\tshlr2 r0\n\tshlr2 r0\n\tshlr2 r0\n\t" \
    "and #1,r0\n\t" QX "add r0,r4\n\tbra .L" NAME "_next\n\tadd #" SKIP3 ",r4\n" \
    ".L" NAME "_front:\n\t" \
    /* the colour: cols[info & 63]; lit: amb + max(n . sun, 0) * sun_i, below 1 scales r, g, b */ \
    "mov r13,r0\n\tand #63,r0\n\tshll2 r0\n\tmov.l @(4,r7),r2\n\tmov.l @(r0,r2),r9\n\t" \
    "mov.l @(12,r7),r0\n\ttst r0,r0\n\tbt .L" NAME "_unlit\n\t" \
    "mov r7,r3\n\tadd #36,r3\n\tfmov.s @r3+,fr8\n\tfmov.s @r3+,fr9\n\tfmov.s @r3+,fr10\n\t" \
    "fmov fr5,fr1\n\tfmul fr9,fr1\n\tfmov fr4,fr0\n\tfmac fr0,fr8,fr1\n\tfmov fr6,fr0\n\tfmac fr0,fr10,fr1\n\t" \
    "fldi0 fr0\n\tfcmp/gt fr0,fr1\n\tbf 1f\n\tfmov fr1,fr0\n1:\n\t" \
    "fmov.s @r3+,fr1\n\tfmov.s @r3+,fr2\n\tfmac fr0,fr2,fr1\n\tfldi1 fr2\n\tfcmp/gt fr1,fr2\n\tbf .L" NAME "_unlit\n\t" \
    "fmov.s @r3+,fr2\n\tfmul fr2,fr1\n\tftrc fr1,fpul\n\tsts fpul,r2\n\t" \
    /* green, then red and blue together ((c & 0xFF00FF) * sh >> 8, masked: b * sh < 65536 does not reach red) */ \
    "mov.l @(60,r7),r12\n\tmov r9,r1\n\tshlr8 r1\n\textu.b r1,r1\n\tmul.l r2,r1\n\tand r12,r9\n\tsts macl,r1\n\t" \
    "mul.l r2,r9\n\tshlr8 r1\n\tshll8 r1\n\tsts macl,r9\n\tshlr8 r9\n\tand r12,r9\n\tor r1,r9\n" \
    ".L" NAME "_unlit:\n\t" \
    "shll8 r9\n\tshlr8 r9\n\tmov.l @(8,r7),r0\n\tor r0,r9\n\t" \
    /* the corners */ \
    "add #4,r4\n\tmov r13,r0\n\ttst #64,r0\n\tbf .L" NAME "_q\n\ttst #128,r0\n\tbt .L" NAME "_tri0\n\tbra .L" NAME "_tri\n\tnop\n" \
    ".L" NAME "_q:\n\t" "mov.l @(20,r7),r0\n\tadd #1,r0\n\tmov.l r0,@(20,r7)\n\tmov r13,r0\n\ttst #128,r0\n\tbt .L" NAME "_q0\n\t" \
    "bra .L" NAME "_quad\n\tnop\n" \
    ".L" NAME "_q0:\n\tbra .L" NAME "_quad0\n\tnop\n" \
    ".L" NAME "_tri0:\n\t" EA_TRI0(IX, ISZ) "bra .L" NAME "_next\n\tnop\n" \
    ".L" NAME "_quad0:\n\t" EA_QUAD0(IX, ISZ) "bra .L" NAME "_next\n\tnop\n" \
    ".L" NAME "_tri:\n\t" EA_TRI(IX) "bra .L" NAME "_next\n\tnop\n" \
    ".L" NAME "_quad:\n\t" EA_QUAD(IX) \
    ".L" NAME "_next:\n\t" "dt r5\n\tbt .L" NAME "_done\n\tbra .L" NAME "_poly\n\tnop\n" \
    ".L" NAME "_done:\n\t" \
    "mov.l r8,@r7\n\tfmov.s @r15+,fr15\n\tfmov.s @r15+,fr14\n\tfmov.s @r15+,fr13\n\tfmov.s @r15+,fr12\n\t" \
    "lds.l @r15+,macl\n\tmov.l @r15+,r14\n\tmov.l @r15+,r13\n\tmov.l @r15+,r12\n\tmov.l @r15+,r11\n\tmov.l @r15+,r10\n\t" \
    "mov.l @r15+,r9\n\trts\n\tmov.l @r15+,r8\n"
__asm__(EA_GROUP("ea_group_b", EA_IX8, EA_Q8, "7", "", "1") EA_GROUP("ea_group_w", EA_IX16, EA_Q16, "10", "add r0,r0\n\t", "2"));
#ifdef ECA_EMIT_VERIFY
uint64_t g_ev_verts, g_ev_bad, g_ev_skipped, g_ev_xm_bad;
#define EV_MAX 1024
static pvr_vertex_t ev_asm[EV_MAX] __attribute__((aligned(32))), ev_c[EV_MAX] __attribute__((aligned(32)));
static int ev_n = -1;   /* corners the C version sent in the group being checked; -1: not checking */
#endif

uint64_t g_path_verts[3], g_draw_path_us[2], g_draw_path_n[2], g_backface_strips, g_draw_setups;   /* vertices by path: inside, near plane only, other planes (ECA_RBENCH) */
/* small viewports (the radio portrait) are drawn into a texture first, a scene of their own, where the
   PVR clips them to the viewport for nothing; clipping them here in software cost ~4 ms a frame */
static int e_vp_only = -1, e_vp_skip = -1;
/* one group's polygons (format 2, modelconv.h): indices into the model's vertices, a byte each, or
   16 bits (wide, models over 256 vertices); inlined twice so the index size is a constant */
static inline __attribute__((always_inline)) void emit_polys(const uint8_t *pp, uint32_t np, const pqv_t *V, const uint32_t *cols,
                                                             const int wide, uint32_t a8, int lit, int fast, int cmask, int mask,
                                                             const vp_t *vp, float cl, float cr, float cb, float ct, float ex, float ey, float ez)
{
    (void)mask;
    for (uint32_t pi = 0; pi < np; pi++) {
        const ppoly_t *P = (const ppoly_t *)pp;
        int n = 3 + ((P->info >> 6) & 1);   /* PP_QUAD */
        const uint8_t *ix8 = (const uint8_t *)(P + 1);
        const uint16_t *ix16 = (const uint16_t *)(P + 1);
        pp += 4 + n * (wide ? 2 : 1);
#define IX(i) (wide ? ix16[i] : ix8[i])
        /* single-sided and facing away from the eye: not drawn (the Real3D, and Supermodel, cull
           on the face normal; drawing both sides put the back of the ambulance's walls in front
           of the people in the radio portrait) */
        const pqv_t *q0 = &V[IX(0)];
#ifdef ECA_NO_BACKFACE
        if (0 &&
#else
        if (!(P->info & PP_TWO_SIDED) &&
#endif
            P->nx * (q0->x - ex) + P->ny * (q0->y - ey) + P->nz * (q0->z - ez) > 0) {
#ifdef ECA_RBENCH
            g_backface_strips++;
#endif
            continue;
        }
        uint32_t col = (a8 << 24) | (shade_colour(cols[P->info & 63], P, lit) & 0xFFFFFF);
#ifdef ECA_RBENCH
        g_path_verts[fast ? 0 : mask == 1 ? 1 : 2] += n;
#endif
        if (fast) {
            for (int i = 0; i < n; i++) {
                const pqv_t *q = &V[IX(i)];
                float x = q->x, y = q->y, z = q->z, w;
                mat_trans_single3_nodivw(x, y, z, w);
                float iw = shz_inv_sqrtf_fsrra(w * w);   /* 1/w, w > 0 on this path */
                pvr_vertex_t *v = pvr_dr_target(dr_state);
                v->flags = i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                v->x = x * iw; v->y = y * iw; v->z = z * iw;
                v->u = uv_from_hi(q->uh); v->v = uv_from_hi(q->vh);
                v->argb = col; v->oargb = 0;
#ifdef ECA_EMIT_VERIFY   /* (the store queue cannot be read back: the same values again) */
                if (ev_n >= 0 && ev_n < EV_MAX) {
                    pvr_vertex_t lv = { i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, x * iw, y * iw, z * iw,
                                        uv_from_hi(q->uh), uv_from_hi(q->vh), col, 0 };
                    ev_c[ev_n++] = lv;
                }
#endif
                pvr_dr_commit(v);
            }
            e_verts += n;
            g_render_polys++;
            continue;
        }
        /* clipped path (view space): inside every crossed plane -> whole polygon; outside
           one plane -> dropped; else clipped triangle by triangle */
        vv_t sbuf[4];
        uint8_t scode[4];
        int any_out = 0, all_out = 0x1F;
        for (int i = 0; i < n; i++) {
            const pqv_t *q = &V[IX(i)];
            vv_t *o = &sbuf[i];
            float x = q->x, y = q->y, z = q->z, w;
            mat_trans_single3_nodivw(x, y, z, w);
            (void)w;
            o->x = x; o->y = y; o->z = z;
            o->u = uv_from_hi(q->uh); o->v = uv_from_hi(q->vh);
            o->argb = col;
            /* only the planes the model crosses (the plane values are locals: read through vp
               each time, the compiler recomputed vps[dr->vp] with a multiply per compare) */
            float d = -z;
            int oc = 0;
            if ((cmask & 1) && d < NEAR_Z) oc |= 1;
            if (cmask & 6) { if (x < cl * d) oc |= 2; if (x > cr * d) oc |= 4; }
            if (cmask & 24) { if (y < cb * d) oc |= 8; if (y > ct * d) oc |= 16; }
            oc &= cmask;
            scode[i] = (uint8_t)oc;
            any_out |= oc;
            all_out &= oc;
        }
#ifdef ECA_RBENCH
        g_clip_strips[all_out ? 0 : !any_out ? 1 : 2]++;
#endif
        if (all_out) continue;
        if (!any_out) { emit_strip(sbuf, n, vp); continue; }
        for (int k = 0; k + 2 < n; k++) {
            if (scode[k] & scode[k + 1] & scode[k + 2]) continue;
            vv_t tri[3] = { sbuf[k], sbuf[k + 1], sbuf[k + 2] };
            emit_poly(tri, 3, vp, scode[k] | scode[k + 1] | scode[k + 2]);   /* only the planes this triangle crosses */
        }
    }
#undef IX
}

/* each list's draws, in draw order, split into those of one viewport (the render-to-texture pass)
   and the rest: six passes over every draw (lists x passes) were a fifth of emit_list */
static uint16_t pl_idx[2][3][MAX_DRAWS];
static int pl_n[2][3];
static void emit_lists_build(int only_vp)
{
    pl_n[0][0] = pl_n[0][1] = pl_n[0][2] = pl_n[1][0] = pl_n[1][1] = pl_n[1][2] = 0;
    for (int di = 0; di < ndraws; di++) {
        const draw_t *dr = &draws[di];
        int set = dr->vp == only_vp;
        for (int list = 0; list < 3; list++)
            if (dr->mask & (0x20u << list)) pl_idx[set][list][pl_n[set][list]++] = (uint16_t)di;
    }
}
static void emit_list(int list)
{
    int state = -3;   /* last header sent: -1 untextured, else texture * 4 + flip */
    const int set = e_vp_only >= 0;
    const uint16_t *pl = pl_idx[set][list];
    for (int pi = 0, pn = pl_n[set][list]; pi < pn; pi++) {
        const draw_t *dr = &draws[pl[pi]];
        if (e_vp_only >= 0 ? dr->vp != e_vp_only : dr->vp == e_vp_skip) continue;   /* render-to-texture pass / main pass */
        const pmodel_t *pm = dr->m;
        if (e_verts > VERT_LIMIT) { g_vert_limit_hits++; return; }
        const vp_t *vp = &vps[dr->vp];
        const float *m = dr->mat;
        /* rendered to a texture, the viewport's edges are the texture's: only the near plane is clipped here */
        int cmask = dr->mask & (e_vp_only >= 0 ? 1 : 31), fast = cmask == 0;
        const float cl = vp->l, cr = vp->r, cb = vp->b, ct = vp->t;
#ifdef ECA_RBENCH
        g_prof_small = !vp->full;
        uint64_t td0 = timer_us_gettime64();
        g_draw_path_n[fast ? 0 : 1]++;
        g_draw_setups++;
#endif
        /* model matrix with the 16-bit position decoding folded in: M * (c + q * s) */
        float mq[12];
        for (int r = 0; r < 3; r++) {
            const float *row = &m[r * 4];
            mq[r * 4 + 0] = row[0] * pm->s; mq[r * 4 + 1] = row[1] * pm->s; mq[r * 4 + 2] = row[2] * pm->s;
            mq[r * 4 + 3] = row[0] * pm->c[0] + row[1] * pm->c[1] + row[2] * pm->c[2] + row[3];
        }
        /* the eye in the model's (quantized) coordinates, for back-face culling: -A^-1 t */
        float ex, ey, ez;
        {
            const float a = mq[0], b = mq[1], c = mq[2], d = mq[4], e = mq[5], f = mq[6], g = mq[8], h = mq[9], k = mq[10];
            float c00 = e * k - f * h, c01 = c * h - b * k, c02 = b * f - c * e;
            float c10 = f * g - d * k, c11 = a * k - c * g, c12 = c * d - a * f;
            float c20 = d * h - e * g, c21 = b * g - a * h, c22 = a * e - b * d;
            float det = a * c00 + b * c10 + c * c20, id = det != 0 ? -1.0f / det : 0.0f;
            float tx = mq[3], ty = mq[7], tz = mq[11];
            ex = (c00 * tx + c01 * ty + c02 * tz) * id;
            ey = (c10 * tx + c11 * ty + c12 * tz) * id;
            ez = (c20 * tx + c21 * ty + c22 * tz) * id;
        }
        /* (the viewport's values in locals: stores to xm, a float array, made the compiler reload them) */
        const float pxa = vp->px_a, pxb = vp->px_b, pya = vp->py_a, pyb = vp->py_b, zsc = vp->zscale;
        /* (each column written out: the loop tested fast and c == 3 for every element) */
        if (fast) {   /* -> (screen x * w, screen y * w, layer scale, w) */
#define XM_COL(c, Z) { float r0 = mq[c], r1 = mq[4 + c], r2 = mq[8 + c]; \
                       xm[c][0] = pxa * r0 - pxb * r2; xm[c][1] = -pya * r1 - pyb * r2; xm[c][2] = Z; xm[c][3] = -r2; }
            XM_COL(0, 0.0f) XM_COL(1, 0.0f) XM_COL(2, 0.0f) XM_COL(3, zsc)
#undef XM_COL
        } else {      /* -> view space */
            xm[0][0] = mq[0]; xm[0][1] = mq[4]; xm[0][2] = mq[8]; xm[0][3] = 0.0f;
            xm[1][0] = mq[1]; xm[1][1] = mq[5]; xm[1][2] = mq[9]; xm[1][3] = 0.0f;
            xm[2][0] = mq[2]; xm[2][1] = mq[6]; xm[2][2] = mq[10]; xm[2][3] = 0.0f;
            xm[3][0] = mq[3]; xm[3][1] = mq[7]; xm[3][2] = mq[11]; xm[3][3] = 1.0f;
        }
#ifdef ECA_EMIT_VERIFY   /* the previous loop, compared */
        {
            matrix_t xo;
            for (int c = 0; c < 4; c++) {
                float r0 = mq[c], r1 = mq[4 + c], r2 = mq[8 + c];
                if (fast) {
                    xo[c][0] = pxa * r0 - pxb * r2;
                    xo[c][1] = -pya * r1 - pyb * r2;
                    xo[c][2] = (c == 3) ? zsc : 0.0f;
                    xo[c][3] = -r2;
                } else {
                    xo[c][0] = r0; xo[c][1] = r1; xo[c][2] = r2;
                    xo[c][3] = (c == 3) ? 1.0f : 0.0f;
                }
            }
            g_ev_xm_bad += memcmp(xo, xm, sizeof xo) != 0;
        }
#endif
        mat_load(&xm);
        {
            const float s0 = vp->sun[0], s1 = vp->sun[1], s2 = vp->sun[2], ns = dr->nscale;
            for (int k = 0; k < 3; k++)
                e_sun[k] = -(m[k] * s0 + m[4 + k] * s1 + m[8 + k] * s2) * ns;
        }
        e_amb = vp->ambient;
        e_sun_i = vp->sun_i;
#ifndef ECA_EMIT_C
        ea_k_t ek;
        ek.cols = pm_cols(pm);
        ek.eye[0] = ex; ek.eye[1] = ey; ek.eye[2] = ez;
        ek.sun[0] = e_sun[0]; ek.sun[1] = e_sun[1]; ek.sun[2] = e_sun[2];
        ek.amb = e_amb; ek.sun_i = e_sun_i; ek.k256 = 256.0f; ek.m00ff00ff = 0x00FF00FFu;
#endif
        const uint32_t *cols = pm_cols(pm);
        const pqv_t *V = pm_verts(pm);
        const int wide = pm->wide;
        const pgroup_t *gr = pm_groups(pm);
        for (uint32_t g = 0; g < pm->groups; g++, gr = (const pgroup_t *)((const uint8_t *)(gr + 1) + gr->bytes)) {
            int hl = (gr->flags >> 2) & 3;   /* header variant: 0 opaque, 1 punch-through, 2/3 translucent */
            if (DRAW_LIST(hl) != list) continue;
            int st = -1;
            const pvr_poly_hdr_t *hp = &col_hdr[list];
#ifdef ECA_NO_TEXTURES   /* diagnostics: polygon colours only */
            if (0) {
#else
            if (gr->tex != TD_NONE) {
#endif
                int ti = tex_for_desc(td_offset(gr->tex, dr->toff));
                if (ti >= 0) {
                    int flip = ((gr->tex >> 22) & 1 ? PVR_UVFLIP_U : 0) | ((gr->tex >> 23) & 1 ? PVR_UVFLIP_V : 0);
                    st = (ti * 4 + flip) * 2 + (hl == 3);
                    if (st != state) hp = tex_header(ti, hl, flip);
                }
            }
            if (st != state) {
                pvr_poly_hdr_t *h = (pvr_poly_hdr_t *)pvr_dr_target(dr_state);
                memcpy(h, hp, sizeof *h);
                pvr_dr_commit(h);
                state = st;
            }
            const uint8_t *pp = (const uint8_t *)(gr + 1);
            uint32_t a8 = (gr->flags >> 8) & 0xFF;
            int lit = gr->flags & 1;
            /* byte or 16-bit indices: two copies of the loop, no test per corner */
#ifndef ECA_EMIT_C
            if (fast) {
                ek.a8 = a8 << 24;
                ek.lit = (uint32_t)lit;
                ek.culled = ek.quads = 0;
#ifdef ECA_EMIT_VERIFY   /* the assembly into ev_asm, then the C version sends; the two compared */
                if (gr->npolys * 4 <= EV_MAX) {
                    ek.sq = (uint32_t)ev_asm - 32;
                    (wide ? ea_group_w : ea_group_b)(pp, gr->npolys, V, &ek);
                    int na = (int)(ek.sq - ((uint32_t)ev_asm - 32)) / 32;
                    ev_n = 0;
                    emit_polys(pp, gr->npolys, V, cols, wide, a8, lit, fast, cmask, dr->mask & 31, vp, cl, cr, cb, ct, ex, ey, ez);
                    g_ev_verts += (uint32_t)ev_n;
                    if (na != ev_n || memcmp(ev_asm, ev_c, (size_t)ev_n * 32)) g_ev_bad++;
                    ev_n = -1;
                } else {
                    g_ev_skipped++;
                    emit_polys(pp, gr->npolys, V, cols, wide, a8, lit, fast, cmask, dr->mask & 31, vp, cl, cr, cb, ct, ex, ey, ez);
                }
                continue;
#endif
                ek.sq = pvr_dr_addr;
                (wide ? ea_group_w : ea_group_b)(pp, gr->npolys, V, &ek);
                pvr_dr_addr = ek.sq;
                uint32_t drawn = gr->npolys - ek.culled, nv = drawn * 3 + ek.quads;
                e_verts += nv;
                g_render_polys += drawn;
#ifdef ECA_RBENCH
                g_path_verts[0] += nv;
                g_backface_strips += ek.culled;
#endif
                continue;
            }
#endif
            if (wide) emit_polys(pp, gr->npolys, V, cols, 1, a8, lit, fast, cmask, dr->mask & 31, vp, cl, cr, cb, ct, ex, ey, ez);
            else emit_polys(pp, gr->npolys, V, cols, 0, a8, lit, fast, cmask, dr->mask & 31, vp, cl, cr, cb, ct, ex, ey, ez);
        }
#ifdef ECA_RBENCH
        g_draw_path_us[fast ? 0 : 1] += timer_us_gettime64() - td0;
        g_vp_emit_us[vp->full ? 0 : 1] += timer_us_gettime64() - td0;
        g_prof_small = 0;
#endif
    }
}

static void descend_ptr(uint32_t p, const mat34 *m, const vp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms);

/* a node at the view-space point (x, y, z) with cull radius r entirely outside the frustum? Against
   the culling planes the game gives in the viewport node (as the Real3D and Supermodel's New3D do),
   not the planes of the projection: the radio portrait's are wider, and the narrower ones culled
   the people's bodies there. Side planes only: a node at the eye (a sky dome around the camera)
   must not be culled by the near plane. */
static int sphere_outside(float x, float y, float z, float r, const vp_t *vp)
{
    return z * vp->bnlu - x * vp->bnlv > r || z * vp->bntu + y * vp->bntw > r ||
           z * vp->bnru - x * vp->bnrv > r || z * vp->bnbu + y * vp->bnbw > r;
}

static void descend_node(uint32_t a, const mat34 *m, const vp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms)
{
    if (depth > 128)
        return;
    /* the node's words in place (the scene snapshot does not change during the walk; a copy here
       was a library memcpy per node), copied only across a page end */
    uint32_t nb[10];
    const uint32_t *n = cull_ptr(a, 10);
    if (!n) {
        for (int k = 0; k < 10; k++) nb[k] = cull(a + k);
        n = nb;
    }
    if ((n[0] & 3) == 0 || (n[0] & 0x300) == 0x300)
        return;
    g_render_nodes++; WK(0);
    uint32_t child = n[7] & 0x7FFFFFF, sib = n[8] & 0x1FFFFFF;
    if (((n[0] & 7) != 6 || (n[0] & 0x10000000)) && sib && !(sib & 0x1000000))
        descend_node(sib, m, vp, ctab, toff, depth + 1, nc, ms);   /* siblings get the parent's attributes */
#ifdef ECA_VPLOG
    if (!vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done)
        dbglog(DBG_INFO, "SVN node %06lX w0 %08lX w2 %08lX toff-in %03lX child %08lX\n", (unsigned long)a, (unsigned long)n[0],
               (unsigned long)n[2], (unsigned long)toff, (unsigned long)n[7]);
#endif
    if (n[2] & 0x8000)   /* texture offset, else the parent's is kept */
        toff = ((n[2] >> 7) & 63) | ((n[2] & 31) << 6) | (((n[2] >> 14) & 1) << 11);
    if (n[0] & 4)
        ctab = g_ctab = (((n[3] >> 19) << 0) | ((n[7] >> 28) << 13) | ((n[8] >> 25) << 17)) & 0xFFFFF;
    /* the node's matrix: its origin (view space) first, for the culling and LOD tests below; the
       rotation columns only for a node that is drawn (the same arithmetic as mat_mul) */
    mat34 m2;
    const float *A = m->m;
    const float *B = NULL;   /* a table matrix to multiply in, else the parent's rotation is kept */
    uint32_t tw[12];
    if (n[0] & 0x10) {   /* a translation: the rotation stays, the origin moves (same arithmetic as the full product) */
        float tx = f32(n[4]), ty = f32(n[5]), tz = f32(n[6]); WK(4);
        m2.m[3] = A[0] * tx + A[1] * ty + A[2] * tz + A[3];
        m2.m[7] = A[4] * tx + A[5] * ty + A[6] * tz + A[7];
        m2.m[11] = A[8] * tx + A[9] * ty + A[10] * tz + A[11];
    } else if (n[3] & 0xFFF) {   /* a table matrix: words translation x y z, then the rotation by rows */
        uint32_t ma = vp->mbase + (n[3] & 0xFFF) * 12;
        const uint32_t *w = cull_ptr(ma, 12);
        if (!w) { for (int k = 0; k < 12; k++) tw[k] = cull(ma + k); w = tw; }
        B = (const float *)w; WK(3);
        /* as mat_mul's R[i * 4 + 3] = a0 * B[3] + a1 * B[7] + a2 * B[11] + a3 with table_matrix's layout */
        m2.m[3] = A[0] * B[0] + A[1] * B[1] + A[2] * B[2] + A[3];
        m2.m[7] = A[4] * B[0] + A[5] * B[1] + A[6] * B[2] + A[7];
        m2.m[11] = A[8] * B[0] + A[9] * B[1] + A[10] * B[2] + A[11];
    } else {
        m2.m[3] = A[3]; m2.m[7] = A[7]; m2.m[11] = A[11];
    }
    /* node culling, as the Real3D does: cull radius (16-bit float, word 9) times the node's model
       scale, around the node's view-space origin; node[1] bit 1 disables culling */
    int nocull = nc || (n[1] & 2) != 0;   /* disable-culling applies to the whole subtree */
    float scale = (n[1] & 1) ? f32(n[1] & ~3u) : ms;
#ifdef ECA_NO_NODE_CULL
    if (0) {
#else
    if (!nocull) {
#endif
        float radius = r3d_float16(n[9] & 0xFFFF) * scale;
#ifdef ECA_VPLOG
        if (!vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done && sphere_outside(m2.m[3], m2.m[7], m2.m[11], radius, vp))
            dbglog(DBG_INFO, "SVX node %06lX culled: at %.2f %.2f %.2f radius %.3f (w9 %08lX scale %.3f) planes %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n",
                   (unsigned long)a, m2.m[3], m2.m[7], m2.m[11], radius, (unsigned long)n[9], scale, vp->bnlu, vp->bnlv, vp->bntu, vp->bntw,
                   vp->bnru, vp->bnrv, vp->bnbu, vp->bnbw);
#endif
        if (sphere_outside(m2.m[3], m2.m[7], m2.m[11], radius, vp)) {
            g_render_culled++; WK(1);
            return;
        }
    }
    /* level of detail, as the Real3D (Supermodel New3D): blend radius over distance against the
       viewport's LOD table; nodes smaller than the last level's delete size are not drawn */
    uint32_t lodp = (n[3] >> 12) & 0x7F;
    float lods = 3.4e38f;
    const uint32_t *lodt = NULL;
    uint32_t lodb[8];
    if (!nocull && lodp != 0x7F) {
        float x = m2.m[3], y = m2.m[7], z = m2.m[11];
        float dist = sqrtf(x * x + y * y + z * z);
        float blend = r3d_float16(n[9] >> 16) * scale;
        lods = dist > 0 ? blend / dist : 3.4e38f;
        lodt = cull_ptr(vp->lodbase + lodp * 8, 8);   /* the viewport's LOD entry: thresholds at words 0, 2, 4, 6 */
        if (!lodt) { for (int k = 0; k < 8; k++) lodb[k] = cull(vp->lodbase + lodp * 8 + k); lodt = lodb; }
#ifndef ECA_NO_LOD_DELETE
        if (lods < f32(lodt[3 * 2])) {
#else
        if (0) {
#endif
            g_render_culled++; WK(2);
            return;
        }
    }
    if (B) {   /* table_matrix's rotation rows are words 3-5, 6-8, 9-11 */
        for (int i = 0; i < 3; i++) {
            float a0 = A[i * 4], a1 = A[i * 4 + 1], a2 = A[i * 4 + 2];
            m2.m[i * 4 + 0] = a0 * B[3] + a1 * B[6] + a2 * B[9];
            m2.m[i * 4 + 1] = a0 * B[4] + a1 * B[7] + a2 * B[10];
            m2.m[i * 4 + 2] = a0 * B[5] + a1 * B[8] + a2 * B[11];
        }
    } else {
        m2.m[0] = A[0]; m2.m[1] = A[1]; m2.m[2] = A[2];
        m2.m[4] = A[4]; m2.m[5] = A[5]; m2.m[6] = A[6];
        m2.m[8] = A[8]; m2.m[9] = A[9]; m2.m[10] = A[10];
    }
    if (n[0] & 0x80) {   /* reset rotation to the coordinate system (sky domes, billboards), keeping scale */
        for (int c = 0; c < 3; c++) {
            float sc = sqrtf(m2.m[c] * m2.m[c] + m2.m[4 + c] * m2.m[4 + c] + m2.m[8 + c] * m2.m[8 + c]);
            for (int r = 0; r < 3; r++)
                m2.m[r * 4 + c] = vp->base.m[r * 4 + c] * sc;
        }
    }
    if (n[0] & 8) {   /* LOD table: four children */
        uint32_t lt = child & 0xFFFFFF;
        int k = 0;
#ifndef ECA_LOD0
        if (lodp != 0x7F && !nocull)
#else
        if (0)
#endif
            for (k = 0; k < 3; k++)
                if (lods >= f32(lodt[k * 2]) && (cull(lt + k) & 0x1000000))
                    break;
        uint32_t e = cull(lt + k) & 0xFFFFFF;
        if (child & 0x1000000)
            draw_model(e, &m2, vp, ctab, toff);
        else
            descend_node(e, &m2, vp, ctab, toff, depth + 1, nocull, scale);
    } else {
        descend_ptr(child, &m2, vp, ctab, toff, depth + 1, nocull, scale);
    }
}

static void descend_ptr(uint32_t p, const mat34 *m, const vp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms)
{
    if ((p & 0xFFFFFF) == 0)
        return;
    uint32_t t = (p >> 24) & 5;
    if (t == 0) descend_node(p & 0xFFFFFF, m, vp, ctab, toff, depth, nc, ms);
    else if (t == 1) draw_model(p & 0xFFFFFF, m, vp, ctab, toff);
    else if (t == 4) {
        uint32_t a = p & 0xFFFFFF;
        for (int k = 0; k < 1024; k++) {
            uint32_t e = cull(a + k);
            if (!(e & 0x1000000))
                descend_node(e & 0xFFFFFF, m, vp, ctab, toff, depth + 1, nc, ms);
            if (e & 0x2000000)
                break;
        }
    }
}

#ifdef ECA_WALK_CHECK   /* the walk as it was (927912d), run on the same scene and compared */
static void descend_ptr_ref(uint32_t p, const mat34 *m, const vp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms);
static void descend_node_ref(uint32_t a, const mat34 *m, const vp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms)
{
    if (depth > 128)
        return;
    uint32_t n[10];
    const uint32_t *w = cull_ptr(a, 10);
    if (w)
        for (int k = 0; k < 10; k++) n[k] = w[k];
    else
        for (int k = 0; k < 10; k++) n[k] = cull(a + k);
    if ((n[0] & 3) == 0 || (n[0] & 0x300) == 0x300)
        return;
    
    uint32_t child = n[7] & 0x7FFFFFF, sib = n[8] & 0x1FFFFFF;
    if (((n[0] & 7) != 6 || (n[0] & 0x10000000)) && sib && !(sib & 0x1000000))
        descend_node_ref(sib, m, vp, ctab, toff, depth + 1, nc, ms);   /* siblings get the parent's attributes */
#ifdef ECA_VPLOG
    if (!vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done)
        dbglog(DBG_INFO, "SVN node %06lX w0 %08lX w2 %08lX toff-in %03lX child %08lX\n", (unsigned long)a, (unsigned long)n[0],
               (unsigned long)n[2], (unsigned long)toff, (unsigned long)n[7]);
#endif
    if (n[2] & 0x8000)   /* texture offset, else the parent's is kept */
        toff = ((n[2] >> 7) & 63) | ((n[2] & 31) << 6) | (((n[2] >> 14) & 1) << 11);
    if (n[0] & 4)
        ctab = g_ctab = (((n[3] >> 19) << 0) | ((n[7] >> 28) << 13) | ((n[8] >> 25) << 17)) & 0xFFFFF;
    mat34 m2;
    if (n[0] & 0x10) {   /* a translation: the rotation stays, the origin moves (same arithmetic as the full product) */
        float tx = f32(n[4]), ty = f32(n[5]), tz = f32(n[6]);
        const float *A = m->m;
        mat_copy(&m2, m);
        m2.m[3] = A[0] * tx + A[1] * ty + A[2] * tz + A[3];
        m2.m[7] = A[4] * tx + A[5] * ty + A[6] * tz + A[7];
        m2.m[11] = A[8] * tx + A[9] * ty + A[10] * tz + A[11];
    } else if (n[3] & 0xFFF) {
        mat34 t = table_matrix(vp->mbase, n[3] & 0xFFF);
        mat_mul(&m2, m, &t);
    } else
        mat_copy(&m2, m);
    if (n[0] & 0x80) {   /* reset rotation to the coordinate system (sky domes, billboards), keeping scale */
        for (int c = 0; c < 3; c++) {
            float sc = sqrtf(m2.m[c] * m2.m[c] + m2.m[4 + c] * m2.m[4 + c] + m2.m[8 + c] * m2.m[8 + c]);
            for (int r = 0; r < 3; r++)
                m2.m[r * 4 + c] = vp->base.m[r * 4 + c] * sc;
        }
    }
    /* node culling, as the Real3D does: cull radius (16-bit float, word 9) times the node's model
       scale, around the node's view-space origin; node[1] bit 1 disables culling */
    int nocull = nc || (n[1] & 2) != 0;   /* disable-culling applies to the whole subtree */
    float scale = (n[1] & 1) ? f32(n[1] & ~3u) : ms;
#ifdef ECA_NO_NODE_CULL
    if (0) {
#else
    if (!nocull) {
#endif
        float radius = r3d_float16(n[9] & 0xFFFF) * scale;
#ifdef ECA_VPLOG
        if (!vp->full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done && sphere_outside(m2.m[3], m2.m[7], m2.m[11], radius, vp))
            dbglog(DBG_INFO, "SVX node %06lX culled: at %.2f %.2f %.2f radius %.3f (w9 %08lX scale %.3f) planes %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n",
                   (unsigned long)a, m2.m[3], m2.m[7], m2.m[11], radius, (unsigned long)n[9], scale, vp->bnlu, vp->bnlv, vp->bntu, vp->bntw,
                   vp->bnru, vp->bnrv, vp->bnbu, vp->bnbw);
#endif
        if (sphere_outside(m2.m[3], m2.m[7], m2.m[11], radius, vp)) {
            
            return;
        }
    }
    /* level of detail, as the Real3D (Supermodel New3D): blend radius over distance against the
       viewport's LOD table; nodes smaller than the last level's delete size are not drawn */
    uint32_t lodp = (n[3] >> 12) & 0x7F;
    float lods = 3.4e38f;
    if (!nocull && lodp != 0x7F) {
        float x = m2.m[3], y = m2.m[7], z = m2.m[11];
        float dist = sqrtf(x * x + y * y + z * z);
        float blend = r3d_float16(n[9] >> 16) * scale;
        lods = dist > 0 ? blend / dist : 3.4e38f;
#ifndef ECA_NO_LOD_DELETE
        if (lods < f32(cull(vp->lodbase + lodp * 8 + 3 * 2))) {
#else
        if (0) {
#endif
            
            return;
        }
    }
    if (n[0] & 8) {   /* LOD table: four children */
        uint32_t lt = child & 0xFFFFFF;
        int k = 0;
#ifndef ECA_LOD0
        if (lodp != 0x7F && !nocull)
#else
        if (0)
#endif
            for (k = 0; k < 3; k++)
                if (lods >= f32(cull(vp->lodbase + lodp * 8 + k * 2)) && (cull(lt + k) & 0x1000000))
                    break;
        uint32_t e = cull(lt + k) & 0xFFFFFF;
        if (child & 0x1000000)
            draw_model(e, &m2, vp, ctab, toff);
        else
            descend_node_ref(e, &m2, vp, ctab, toff, depth + 1, nocull, scale);
    } else {
        descend_ptr_ref(child, &m2, vp, ctab, toff, depth + 1, nocull, scale);
    }
}

static void descend_ptr_ref(uint32_t p, const mat34 *m, const vp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms)
{
    if ((p & 0xFFFFFF) == 0)
        return;
    uint32_t t = (p >> 24) & 5;
    if (t == 0) descend_node_ref(p & 0xFFFFFF, m, vp, ctab, toff, depth, nc, ms);
    else if (t == 1) draw_model(p & 0xFFFFFF, m, vp, ctab, toff);
    else if (t == 4) {
        uint32_t a = p & 0xFFFFFF;
        for (int k = 0; k < 1024; k++) {
            uint32_t e = cull(a + k);
            if (!(e & 0x1000000))
                descend_node_ref(e & 0xFFFFFF, m, vp, ctab, toff, depth + 1, nc, ms);
            if (e & 0x2000000)
                break;
        }
    }
}
#endif

kthread_t *g_render_thd, *g_loader_thd;
static semaphore_t render_sem = SEM_INITIALIZER(0);
static volatile int render_busy;
uint32_t g_render_dropped;
int render_done(void) { return !render_busy; }
#ifdef ECA_PACING
static volatile uint32_t pace_handed;   /* the frame number handed to the renderer (frame pacing, below) */
#endif
#ifdef ECA_SKIP_DRAW
uint32_t g_render_nodraw;   /* frames not handed over because their step skipped drawing */
#ifndef ECA_DRAW_EVERY
#define ECA_DRAW_EVERY 0   /* 0: skip a step's drawing while the renderer is still busy; N: draw every Nth step only */
#endif
int skipdraw_decide(void)
{
#if ECA_DRAW_EVERY > 0
    extern uint32_t g_r3d_frames;
    return g_r3d_frames % ECA_DRAW_EVERY != 0;
#else
    return render_busy;   /* still drawing: this step's frame would be dropped */
#endif
}
#endif
int render_idle(void) { return !render_busy && !queues_pending() && ld_tail == ld_head; }

/* game thread, at the Real3D frame trigger: snapshot the scene, wake the renderer */
uint32_t g_snap_pages;
/* draw at most every ECA_RENDER_EVERY-th game step: the arcade advances its world one step per game
   frame (57.5 a second); every CPU millisecond the renderer leaves goes to steps */
#ifndef ECA_RENDER_EVERY
#define ECA_RENDER_EVERY 1
#endif
uint32_t g_render_skipped;
void render_trigger(void)
{
    static uint32_t since;
    if (++since < ECA_RENDER_EVERY) { g_render_skipped++; return; }
#ifdef ECA_SKIP_DRAW
    { extern int skipdraw_ended_step_skipped(void); extern uint32_t g_render_nodraw;
      if (skipdraw_ended_step_skipped()) { g_render_nodraw++; return; } }   /* its draw handlers did not run */
#endif
    if (render_busy) { g_render_dropped++; return; }
    since = 0;
    extern volatile uint32_t g_r3d_hi_dirty;
    uint32_t dirty = g_r3d_hi_dirty;   /* only pages the game wrote since the last snapshot */
    g_r3d_hi_dirty = 0;
    for (int p = 0; p < 16; p++) {
        if (!(dirty >> p & 1)) continue;
        const uint32_t *src = r3d_page(1, p);
        if (src[0] == 0 && src[16383] == 0) {   /* cheap check: page likely unused */
            int used = 0;
            for (int k = 0; k < 16384; k += 64) if (src[k]) { used = 1; break; }
            if (!used) { if (snap_hi[p]) memset(snap_hi[p], 0, 65536); continue; }
        }
        if (!snap_hi[p]) snap_hi[p] = memalign(32, 65536);
        if (!snap_hi[p]) snap_hi[p] = render_take_page();   /* heap full: a page from the model cache (the renderer is idle) */
        if (!snap_hi[p]) { dbglog(DBG_ERROR, "out of memory: scene snapshot\n"); continue; }
        if (snap_hi[p]) { shz_memcpy32(snap_hi[p], src, 65536); g_snap_pages++; }   /* 32-byte blocks (sh4zam) */
    }
#ifdef ECA_PACING
    { extern uint32_t g_r3d_frames; pace_handed = g_r3d_frames; }
#endif
    render_busy = 1;
    sem_signal(&render_sem);
}

static void render_frame(void);
static void draw_tilegen(int above);
#ifdef ECA_PACING
/* frame pacing (status "PACE" lines at the end of [ECA_PACING_START, ECA_PACING_END]): for every
   frame the renderer finishes, the time since the last one, the game steps between their scenes,
   and the time since the step that built it started (its inputs were read then) */
#ifndef ECA_PACING_START
#define ECA_PACING_START 2450
#endif
#ifndef ECA_PACING_END
#define ECA_PACING_END 29000
#endif
#define PACE_BINS 150   /* 2 ms bins */
static uint64_t pace_trig[64];
static uint32_t pace_iv[PACE_BINS], pace_lat[PACE_BINS], pace_ds[16], pace_n, pace_done;
static double pace_r, pace_rr, pace_dr;   /* steps per second between frames: sum, sum of squares, sum of |change| */
void pacing_trigger(uint32_t frame) { pace_trig[frame & 63] = timer_us_gettime64(); }
static void pacing_present(uint32_t f)
{
    static uint64_t last_t;
    static uint32_t last_f;
    static double last_r;
    uint64_t now = timer_us_gettime64();
    if (f >= ECA_PACING_START && f <= ECA_PACING_END) {
        uint64_t lat = now - pace_trig[(f - 1) & 63];
        pace_lat[lat / 2000 < PACE_BINS ? lat / 2000 : PACE_BINS - 1]++;
        if (last_t && last_f >= ECA_PACING_START && f > last_f) {
            uint64_t iv = now - last_t;
            uint32_t ds = f - last_f;
            pace_iv[iv / 2000 < PACE_BINS ? iv / 2000 : PACE_BINS - 1]++;
            pace_ds[ds < 15 ? ds : 15]++;
            double r = ds * 1e6 / (double)(iv ? iv : 1);
            if (pace_n) pace_dr += r > last_r ? r - last_r : last_r - r;
            pace_r += r; pace_rr += r * r; pace_n++;
            last_r = r;
        }
    } else if (f > ECA_PACING_END && !pace_done) {
        pace_done = 1;
        dbglog(DBG_INFO, "PACE frames %lu rate-sum %.1f rate-sq %.1f rate-change %.1f\n", (unsigned long)pace_n, pace_r, pace_rr, pace_dr);
        for (int k = 0; k < PACE_BINS; k++) if (pace_iv[k]) dbglog(DBG_INFO, "PACE iv %d %lu\n", 2 * k, (unsigned long)pace_iv[k]);
        for (int k = 0; k < PACE_BINS; k++) if (pace_lat[k]) dbglog(DBG_INFO, "PACE lat %d %lu\n", 2 * k, (unsigned long)pace_lat[k]);
        for (int k = 0; k < 16; k++) if (pace_ds[k]) dbglog(DBG_INFO, "PACE ds %d %lu\n", k, (unsigned long)pace_ds[k]);
    }
    last_t = now; last_f = f;
}
#endif
static void *render_thread(void *arg)
{
    (void)arg;
    for (;;) {
        int got = sem_wait_timed(&render_sem, 4);   /* wakes to serve page requests too */
        pg_guard_check();
        render_serve_page();
        if (got < 0) continue;
        render_frame();
#ifdef ECA_PACING
        pacing_present(pace_handed);
#endif
        render_busy = 0;
    }
    return NULL;
}
static void ar_init(void);
static void *loader_thread(void *arg);
void render_start(void)
{
    ar_init();   /* before the game fragments the heap */
    for (int k = 0; k < VBLK_COUNT; k++)   /* allocated now: a failure later would stop the game */
        if (!vblk_data[k]) vblk_data[k] = memalign(32, 1 << VBLK_SHIFT);
    ordered_init();
    modelpack_init();
    {
        kthread_attr_t la = { .stack_size = 16 * 1024, .prio = PRIO_DEFAULT, .label = "loader" };   /* runs as soon as the drive answers */
        extern kthread_t *g_loader_thd;
        g_loader_thd = thd_create_ex(&la, loader_thread, NULL);
    }
    kthread_attr_t attr = { .stack_size = 64 * 1024, .label = "render" };
    g_render_thd = thd_create_ex(&attr, render_thread, NULL);
}

/* 2D layers (TileGen): [0] the layers behind the 3D (title screens, backdrops), drawn first in the
   opaque list at the far end of the depth range; [1] the layers in front (text, HUD), drawn last
   in the translucent list. Each is a 512x512 texture rebuilt when TileGen memory changed. */
static pvr_ptr_t rtt_tex;   /* 256 x 256 RGB565: a small viewport rendered to a texture */
static pvr_poly_hdr_t rtt_hdr;
uint32_t g_rtt_frames;
static void rtt_init(void)
{
    rtt_tex = pvr_mem_malloc(256 * 256 * 2);
    if (!rtt_tex) return;
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, 256, 256, rtt_tex, PVR_FILTER_NONE);
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&rtt_hdr, &c);
}
static pvr_ptr_t tg_tex[2];
static pvr_poly_hdr_t tg_hdr[2];
/* PVR-tile drawing: converted 8x8 tiles (pattern + palette base) in a 256x256 atlas */
static pvr_ptr_t tg_atlas;
static pvr_poly_hdr_t tg_ahdr[2];
#define TA_HASH 4096
static uint32_t ta_key[TA_HASH];   /* entry | fourbit << 16 | 1 << 31 when used */
static int16_t ta_slot[TA_HASH];   /* atlas slot, or -1 for a fully transparent tile */
static int ta_used, ta_full, ta_entries;
static uint32_t ta_gen = 0xFFFFFFFFu;
uint32_t g_tg_tiles, g_tg_tile_frames;
static void tg_init(void)
{
    for (int k = 0; k < 2; k++) {
        tg_tex[k] = pvr_mem_malloc(512 * 512 * 2);
        if (!tg_tex[k]) continue;
        pvr_poly_cxt_t c2;
        pvr_poly_cxt_txr(&c2, k ? PVR_LIST_TR_POLY : PVR_LIST_OP_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                         512, 512, tg_tex[k], PVR_FILTER_NONE);
        c2.gen.culling = PVR_CULLING_NONE;
        if (k) {
            c2.blend.src = PVR_BLEND_SRCALPHA;
            c2.blend.dst = PVR_BLEND_INVSRCALPHA;
            c2.depth.comparison = PVR_DEPTHCMP_ALWAYS;
        }
        pvr_poly_compile(&tg_hdr[k], &c2);
    }
    tg_atlas = pvr_mem_malloc(256 * 256 * 2);
    for (int k = 0; tg_atlas && k < 2; k++) {
        pvr_poly_cxt_t c2;
        pvr_poly_cxt_txr(&c2, k ? PVR_LIST_TR_POLY : PVR_LIST_OP_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                         256, 256, tg_atlas, PVR_FILTER_NONE);
        c2.gen.culling = PVR_CULLING_NONE;
        if (k) {
            c2.blend.src = PVR_BLEND_SRCALPHA;
            c2.blend.dst = PVR_BLEND_INVSRCALPHA;
            c2.depth.comparison = PVR_DEPTHCMP_ALWAYS;
        }
        pvr_poly_compile(&tg_ahdr[k], &c2);
    }
}

/* the atlas slot of a tile, converting it on first use; -1: transparent, -2: atlas full */
static int ta_lookup(uint32_t e, int fourbit)
{
    uint32_t key = e | (uint32_t)fourbit << 16 | 1u << 31, h = (key * 2654435761u) >> 20;
    for (int probe = 0; probe < TA_HASH; probe++, h = (h + 1) & (TA_HASH - 1)) {
        if (ta_key[h] == key) return ta_slot[h];
        if (ta_key[h]) continue;
        if (ta_entries >= TA_HASH * 3 / 4) { ta_full = 1; return -2; }   /* flushed next frame */
        ta_entries++;
        static uint16_t px[64];
        int slot = -1;
        if (tilegen_tile_pixels(e, fourbit, px)) {
            if (ta_used >= 1024) { ta_full = 1; return -2; }
            slot = ta_used++;
            volatile uint16_t *t = (volatile uint16_t *)((uint8_t *)tg_atlas + (slot >> 5) * 8 * 512 + (slot & 31) * 16);
            for (int r = 0; r < 8; r++)
                for (int c = 0; c < 8; c++) t[r * 256 + c] = px[r * 8 + c];
        }
        ta_key[h] = key;
        ta_slot[h] = (int16_t)slot;
        return slot;
    }
    return -2;
}

/* one side's layers as PVR quads, a quad per visible non-empty tile; 0 if the side needs the
   CPU composer (mixed stencil, per-line scroll, no atlas) */
static int draw_tilegen_tiles(int above)
{
    int layers[2], n;
#ifndef ECA_TG_TILES   /* opt-in until the stall below is found (docs/PLAN-30FPS.md) */
    return 0;
#endif
    if (!tg_atlas || (n = tilegen_simple_side(above, layers)) < 0) return 0;
    if (ta_gen != g_tilegen_gen || ta_full) {   /* patterns or palette changed: convert again */
        ta_gen = g_tilegen_gen;
        ta_full = 0;
        ta_used = 0;
        ta_entries = 0;
        memset(ta_key, 0, sizeof ta_key);
    }
    if (!n) return 1;
    /* collect the quads first: a mostly filled layer (fades, full-screen art) is cheaper as one
       composed texture, and every quad costs vertex buffer space the 3D needs */
    enum { TQ_MAX = 1200 };
    static struct { int16_t x, y, slot; } tq[TQ_MAX];
    int nq = 0;
    for (int li = 0; li < n; li++) {
        int layer = layers[li], fourbit = tilegen_fourbit(layer);
        uint32_t sreg = tilegen_scroll(layer), xs = sreg & 0x3FF, ys = (sreg >> 16) & 0x1FF;
        for (int y = -(int)(ys & 7); y < 384; y += 8) {
            uint32_t ty = ((uint32_t)(y + (int)ys) >> 3) & 63;
            for (int x = -(int)(xs & 7); x < 496; x += 8) {
                uint32_t tx = ((uint32_t)(x + (int)xs) >> 3) & 63;
                int slot = ta_lookup(tilegen_entry(layer, tx, ty), fourbit);
                if (slot == -2) return 0;   /* atlas full: the composer this frame (flushed next) */
                if (slot < 0) continue;
                if (nq >= TQ_MAX || e_verts + 4 * (nq + 1) > VERT_LIMIT) return 0;
                tq[nq].x = (int16_t)x; tq[nq].y = (int16_t)y; tq[nq].slot = (int16_t)slot;
                nq++;
            }
        }
    }
    pvr_poly_hdr_t *hh = (pvr_poly_hdr_t *)pvr_dr_target(dr_state);
    memcpy(hh, &tg_ahdr[above], sizeof tg_ahdr[above]);
    pvr_dr_commit(hh);
    const float sx = 640.0f / 496.0f, sy = 480.0f / 384.0f, z = above ? 1e10f : 1e-7f, du = 8.0f / 256.0f;
    for (int i = 0; i < nq; i++) {
        int slot = tq[i].slot, x = tq[i].x, y = tq[i].y;
        float u0 = (slot & 31) * du, v0 = (slot >> 5) * du;
        float x0 = x * sx, x1 = (x + 8) * sx, y0 = y * sy, y1 = (y + 8) * sy;
        const float qx[4] = { x0, x1, x0, x1 }, qy[4] = { y0, y0, y1, y1 };
        const float qu[4] = { u0, u0 + du, u0, u0 + du }, qv[4] = { v0, v0, v0 + du, v0 + du };
        for (int k = 0; k < 4; k++) {
            pvr_vertex_t *q = pvr_dr_target(dr_state);
            q->flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            q->x = qx[k]; q->y = qy[k]; q->z = z; q->u = qu[k]; q->v = qv[k];
            q->argb = 0xFFFFFFFF; q->oargb = 0;
            pvr_dr_commit(q);
        }
    }
    e_verts += 4 * nq;
    g_tg_tiles += nq;
    g_tg_tile_frames++;
    return 1;
}

static void render_frame(void)
{
    if (!r_inited) {
        pvr_init_params_t params = {
            .opb_sizes = { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16 },
            .vertex_buf_size = VBUF_BYTES,
            .opb_overflow_count = 3,
        };
        pvr_init(&params);
        /* KOS puts the background plane at 1/w = 0.0001: anything farther than 10,000 units (sky
           domes, distant city blocks, the 2D backdrop) would be hidden behind it */
        pvr_set_zclip(1e-8f);
        for (int l = 0; l < 3; l++) {
            static const pvr_list_t lists[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
            pvr_poly_cxt_t cxt;
            pvr_poly_cxt_col(&cxt, lists[l]);
            cxt.gen.culling = PVR_CULLING_NONE;
            if (l == 2) { cxt.blend.src = PVR_BLEND_SRCALPHA; cxt.blend.dst = PVR_BLEND_INVSRCALPHA; }
            pvr_poly_compile(&col_hdr[l], &cxt);
        }
        tg_init();   /* the 2D layer's texture first, before textures fill video RAM */
        rtt_init();
        texpack_init();
        levels_init();
        tv_init();   /* last: the textures get the rest of video RAM */
        r_inited = 1;
    }
    uint64_t t0 = timer_us_gettime64();
    g_rstage = 1;
    if (mc_flush_pending) {   /* between frames: no draw points into the cache */
        if (!queues_pending()) { mc_flush_pending = 0; mc_compact(); }
        else if (mc_used >= MC_SLOTS - 64) { mc_flush_pending = 0; mc_flush(); }   /* full and loads in flight: the old way */
    }
    g_render_polys = g_render_nodes = g_render_culled = 0;
    e_verts = 0;
    ndraws = nvps = 0;
    memset(g_vp_draws, 0, sizeof g_vp_draws);
    rtt_reuse_now = ECA_RTT_EVERY > 1 && rtt_last_node && (++rtt_ctr % ECA_RTT_EVERY) != 0;
    memset(g_vp_culled, 0, sizeof g_vp_culled);
    g_ws_last = g_ws_cur; g_ws_models_last = g_ws_models;
    if (g_ws_cur > g_ws_max) g_ws_max = g_ws_cur;
    g_ws_cur = g_ws_models = 0;
    mc_frame++;
    tex_clock++;
    /* walk the scene: viewports by priority; models are converted (or found in the cache) and
       queued with their matrices */
    for (int pri = 0; pri < 4; pri++) {
        uint32_t addr = 0x800000;
        for (int guard = 0; guard < 32 && addr && addr != 0x01000000; guard++) {
            /* the viewport node's words in place (each priority pass reads every node's first two) */
            uint32_t vb[0x26];
            const uint32_t *v = cull_ptr(addr, 0x26);
            if (!v) { for (int k = 0; k < 0x26; k++) vb[k] = cull(addr + k); v = vb; }
            uint32_t next = v[1];
            if (((v[0] >> 3) & 3) == (uint32_t)pri && !(v[0] & 0x20) && nvps < MAX_VPS) {
                vp_t *vpp = &vps[nvps];
                vp_t vp;
                vp.x0 = (float)((v[0x1A] & 0xFFFF) >> 4);
                vp.y0 = (float)((v[0x1A] >> 16) >> 4);
                vp.w = (float)((v[0x14] & 0xFFFF) >> 2);
                vp.h = (float)((v[0x14] >> 16) >> 2);
                float cv = f32(v[8]), cw = f32(v[9]), io = f32(v[10]), jo = f32(v[11]);
                vp.l = (0 - jo) / cv; vp.r = (1 - jo) / cv;
                vp.b = -(1 - io) / cw; vp.t = -(0 - io) / cw;
                float sx = f32(v[5]), sy = -f32(v[6]), sz = -f32(v[4]);
                float sl = sqrtf(sx * sx + sy * sy + sz * sz);
                if (sl > 0) { sx /= sl; sy /= sl; sz /= sl; }
                vp.sun[0] = sx; vp.sun[1] = sy; vp.sun[2] = sz;
                vp.sun_i = f32(v[7]); if (vp.sun_i < 0) vp.sun_i = 0; if (vp.sun_i > 1) vp.sun_i = 1;
                vp.ambient = ((v[0x24] >> 8) & 0xFF) / 255.0f;
                vp.zscale = 1.0f;
                vp.inv_n[0] = 1.0f / sqrtf(1 + vp.l * vp.l);
                vp.inv_n[1] = 1.0f / sqrtf(1 + vp.r * vp.r);
                vp.inv_n[2] = 1.0f / sqrtf(1 + vp.b * vp.b);
                vp.inv_n[3] = 1.0f / sqrtf(1 + vp.t * vp.t);
                {
                    const float ssx = 640.0f / 496.0f, ssy = 480.0f / 384.0f;
                    vp.px_a = vp.w / (vp.r - vp.l) * ssx;
                    vp.px_b = (vp.x0 - vp.l * vp.w / (vp.r - vp.l)) * ssx;
                    vp.py_a = vp.h / (vp.t - vp.b) * ssy;
                    vp.py_b = (vp.y0 + vp.t * vp.h / (vp.t - vp.b)) * ssy;
                }
                vp.full = vp.x0 == 0 && vp.y0 == 0 && vp.w >= 480 && vp.h >= 368;
                for (int k = 0; k < pri; k++) vp.zscale *= 10000.0f;
#ifdef ECA_VPLOG
                static int vplogged;
                if (g_r3d_frames % 300 == 0 || (!(vp.x0 == 0 && vp.y0 == 0) && vplogged++ < 40))
                    dbglog(DBG_INFO, "VP %lu pri %d %dx%d at %d,%d env %03lX mbase %06lX lod %06lX\n", (unsigned long)g_r3d_frames, pri, (int)vp.w,
                           (int)vp.h, (int)vp.x0, (int)vp.y0, (unsigned long)(v[0x15] & 0xFFF), (unsigned long)(v[0x16] & 0xFFFFFF),
                           (unsigned long)(v[0x17] & 0xFFFFFF));
#endif
                vp.bnlu = f32(v[0x0C]); vp.bnlv = f32(v[0x0D]); vp.bntu = f32(v[0x0E]); vp.bntw = f32(v[0x0F]);
                vp.bnru = f32(v[0x10]); vp.bnrv = f32(v[0x11]); vp.bnbu = f32(v[0x12]); vp.bnbw = f32(v[0x13]);
                vp.mbase = v[0x16] & 0xFFFFFF;
                vp.lodbase = v[0x17] & 0xFFFFFF;
                mat34 base = { { 0, 1, 0, 0, 0, 0, -1, 0, -1, 0, 0, 0 } };
                mat34 m0 = table_matrix(vp.mbase, 0);
                mat_mul(&vp.base, &base, &m0);
                *vpp = vp;
                g_vp_info[nvps] = (uint32_t)pri | ((uint32_t)vp.w << 4) | ((uint32_t)vp.h << 16) | ((uint32_t)vp.full << 28);
                nvps++;
                g_vp_count = nvps;
                vp_node[(nvps - 1) & 15] = addr;
                if (rtt_reuse_now && !vp.full && addr == rtt_last_node) {
                    g_vp_draws[(nvps - 1) & 15] = 1;   /* not walked: last frame's texture stands in for it */
                } else
                if (vp.w > 0 && vp.h > 0 && cv != 0 && cw != 0) {
#ifdef ECA_RBENCH
                    uint64_t tw0 = timer_us_gettime64();
                    g_prof_small = !vp.full;
#endif
#ifdef ECA_WALK_CHECK
                    int nd0 = ndraws;
                    uint32_t ctab0 = g_ctab;
                    uint64_t wc0 = timer_us_gettime64();
#endif
                    descend_ptr(v[2], &vpp->base, vpp, 0, 0, 0, 0, 1.0f);
#ifdef ECA_WALK_CHECK
                    {
                        uint64_t wc1 = timer_us_gettime64();
                        static draw_t got[MAX_DRAWS];
                        int nn = ndraws - nd0;
                        memcpy(got, &draws[nd0], (size_t)nn * sizeof *got);
                        uint32_t ctab1 = g_ctab;
                        ndraws = nd0; g_ctab = ctab0;
                        descend_ptr_ref(v[2], &vpp->base, vpp, 0, 0, 0, 0, 1.0f);
                        g_wc_us[0] += wc1 - wc0; g_wc_us[1] += timer_us_gettime64() - wc1;
                        g_wc_draws += (uint64_t)nn;
                        if (ndraws - nd0 != nn || ctab1 != g_ctab) g_wc_bad_walks++;
                        else
                            for (int k = 0; k < nn; k++) {
                                const draw_t *x = &got[k], *y = &draws[nd0 + k];
                                if (x->m != y->m || memcmp(x->mat, y->mat, sizeof x->mat) || x->vp != y->vp || x->mask != y->mask ||
                                    x->toff != y->toff || memcmp(&x->nscale, &y->nscale, 4)) g_wc_bad_draws++;
                            }
                    }
#endif
#ifdef ECA_RBENCH
                    g_prof_small = 0;
#endif
#ifdef ECA_RBENCH
                    g_vp_walk_us[vp.full ? 0 : 1] += timer_us_gettime64() - tw0;
#endif
                }
            }
            if (next == addr) break;
            addr = next & 0xFFFFFF;
            if (!addr) break;
        }
    }
#ifdef ECA_RBENCH
    uint64_t trp0 = timer_us_gettime64();
#endif
    route_prefetch();   /* after the walk: this frame's own requests are queued first */
#ifdef ECA_RBENCH
    g_route_us += timer_us_gettime64() - trp0;
#endif
    uint64_t t_walk = timer_us_gettime64();
    g_sum_walk += t_walk - t0;
    g_rstage = 2;
    /* scene starts: if much of this frame is still loading (models deferred, textures in flight),
       keep showing the last complete frame for up to 1.5 s instead of drawing it half-built */
    {
        static uint32_t last_deferred;
        static uint64_t hold_since;
        uint32_t groups = 0, pending = g_cv_deferred - last_deferred, models_missing = pending, tex_missing = 0;
        last_deferred = g_cv_deferred;
        g_rstage = 3;
        for (int di = 0; di < ndraws; di++) {
            const pmodel_t *pm = draws[di].m;
            const uint8_t *p = (const uint8_t *)pm_groups(pm);
            g_rdi = di; g_rgroups = pm->groups;
            for (uint32_t g = 0; g < pm->groups; g++) {
                g_rg = g;
                const pgroup_t *gr = (const pgroup_t *)p;
                p += sizeof(pgroup_t) + gr->bytes;
                groups++;
                if (gr->tex != TD_NONE && tex_for_desc(td_offset(gr->tex, draws[di].toff)) < 0) { pending++; tex_missing++; }
#ifdef ECA_VPLOG
                if (!vps[draws[di].vp].full && g_r3d_frames == ECA_VPLOG_FRAME && !vplog_done) {
                    uint32_t d = gr->tex == TD_NONE ? TD_NONE : td_offset(gr->tex, draws[di].toff);
                    const r3d_tex_upload_t *u = d == TD_NONE ? NULL : r3d_tex_lookup((d >> 11) & 1, (d & 63) * 32, ((d >> 6) & 31) * 32);
                    dbglog(DBG_INFO, "SVT f %lu draw %d grp %lu flags %08lX tex %s x %lu y %lu page %lu fmt %lu %lux%lu ti %d up %s src %lu at %lu,%lu %lux%lu gen %lu\n",
                           (unsigned long)g_r3d_frames, di, (unsigned long)g, (unsigned long)gr->flags, d == TD_NONE ? "none" : "yes",
                           (unsigned long)((d & 63) * 32), (unsigned long)(((d >> 6) & 31) * 32), (unsigned long)((d >> 11) & 1),
                           (unsigned long)((d >> 12) & 15), (unsigned long)td_w(d), (unsigned long)td_h(d),
                           d == TD_NONE ? -9 : tex_for_desc(d), u ? "yes" : "NO", u ? (unsigned long)u->from_vrom : 0, u ? (unsigned long)u->x : 0,
                           u ? (unsigned long)u->y : 0, u ? (unsigned long)u->w : 0, u ? (unsigned long)u->h : 0, u ? (unsigned long)u->gen : 0);
                }
#endif
            }
        }
        uint64_t now = timer_ms_gettime64();
        if (g_scene_loading) { g_render_held++; return; }   /* the game is held too */
        /* a new scene: half of this frame's models are not loaded (missing textures alone don't
           count: they stream in during the hold below), and not within 60 frames of the last scene
           load. A fifth was too few: with the pack covering stage 1, a street turning a corner
           looked like a new scene, and each load evicted what the next frames needed (200+ loads
           in a minute of play). */
        static uint32_t last_scene_frame;
        if (models_missing >= 16 && models_missing * 2 > (uint32_t)ndraws + models_missing &&
            frame_min_order != 0xFFFFFFFFu && mp_file >= 0 && mc_frame - last_scene_frame >= 60) {
            last_scene_frame = mc_frame;
            scene_preload(frame_min_order);
            frame_min_order = 0xFFFFFFFFu;
            if (g_scene_loading) { g_render_held++; return; }
        }
        frame_min_order = 0xFFFFFFFFu;
        n_frame_missing = 0;
        if (groups && pending * 5 > groups + pending) {
            if (!hold_since) hold_since = now;
            if (now - hold_since < 1500) {
                g_render_held++;
                return;   /* the previous frame stays on screen */
            }
        } else
            hold_since = 0;
        /* pop-in, per drawn frame: models not drawn (loading) and textured groups drawn without
           their texture (loading) */
        g_pop_frames++;
        if (models_missing || tex_missing) g_pop_bad++;
        g_pop_models += models_missing;
        g_pop_tex += tex_missing;
        g_pop_groups += groups;
    }
    g_check_us = (uint32_t)(timer_us_gettime64() - t_walk);   /* the scene-load/hold checks */
    g_sum_check += g_check_us;
    g_rstage = 4;
    /* the first small viewport with draws, if it fits the texture: its own scene, into rtt_tex */
    int rtt_vp = -1;
    g_rtt_us = 0;
    float rtt_x = 0, rtt_y = 0, rtt_w = 0, rtt_h = 0;
#ifndef ECA_NO_RTT
    for (int k = 0; rtt_tex && k < nvps && rtt_vp < 0; k++) {
        const vp_t *v = &vps[k];
        float w = v->w * (640.0f / 496.0f), h = v->h * (480.0f / 384.0f);
        if (!v->full && g_vp_draws[k] && w <= 256 && h <= 256) {
            rtt_vp = k; rtt_x = v->x0 * (640.0f / 496.0f); rtt_y = v->y0 * (480.0f / 384.0f);
            rtt_w = w; rtt_h = h;
        }
    }
#endif
#ifdef ECA_PORTRAIT_FULL
    if (rtt_vp >= 0) {   /* diagnostics: only the small viewport, stretched over the whole screen */
        vp_t *v = &vps[rtt_vp];
        float sx = 640.0f / rtt_w, sy = 480.0f / rtt_h;
        v->px_b = (v->px_b - rtt_x) * sx; v->px_a *= sx;
        v->py_b = (v->py_b - rtt_y) * sy; v->py_a *= sy;
        e_vp_only = rtt_vp;
        rtt_vp = -1;
    }
#endif
    emit_lists_build(rtt_vp >= 0 ? rtt_vp : e_vp_only);   /* (e_vp_only: ECA_PORTRAIT_FULL's viewport) */
    const int rtt_reuse = rtt_vp >= 0 && rtt_reuse_now && vp_node[rtt_vp & 15] == rtt_last_node;
    rtt_last_node = rtt_vp >= 0 ? vp_node[rtt_vp & 15] : 0;
    g_rtt_reused += rtt_reuse;
    if (rtt_vp >= 0 && !rtt_reuse) {
        vp_t *v = &vps[rtt_vp];
        float pxb = v->px_b, pyb = v->py_b, zs = v->zscale;
        v->px_b -= rtt_x; v->py_b -= rtt_y;   /* screen -> texture coordinates */
        v->zscale = 1.0f;   /* its own scene: no priority layering (1e8 for priority 2 lost depth precision) */
        { uint64_t tw = timer_us_gettime64(); pvr_wait_ready(); g_t_pvrwait += timer_us_gettime64() - tw; }
        uint32_t rw = ((uint32_t)rtt_w + 3) & ~3u, rh = (uint32_t)rtt_h + 1;
        if (rw > 256) rw = 256;
        if (rh > 256) rh = 256;
        pvr_scene_begin_rtt(rtt_tex, rw, rh, 256);
        e_vp_only = rtt_vp;
        uint64_t te0 = timer_us_gettime64();
        for (int list = 0; list < 3; list++) {
            static const pvr_list_t lists[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
            pvr_list_begin(lists[list]);
            emit_list(list);
            pvr_list_finish();
        }
        g_rtt_us = (uint32_t)(timer_us_gettime64() - te0);
        pvr_scene_finish();
        e_vp_only = -1;
        v->px_b = pxb; v->py_b = pyb; v->zscale = zs;
        g_rtt_frames++;
    }
    e_vp_skip = rtt_vp;
    { uint64_t tw = timer_us_gettime64(); pvr_wait_ready(); g_t_pvrwait += timer_us_gettime64() - tw; }
    g_rstage = 5;
    pvr_scene_begin();
#ifdef ECA_PORTRAIT_FULL
    if (e_vp_only < 0) e_vp_only = 99;   /* no small viewport this frame: draw nothing */
#endif
    g_tg_us = g_emit_us = 0;
    for (int list = 0; list < 3; list++) {
        static const pvr_list_t lists[3] = { PVR_LIST_OP_POLY, PVR_LIST_PT_POLY, PVR_LIST_TR_POLY };
        pvr_list_begin(lists[list]);
        uint64_t ta = timer_us_gettime64();
        if (list == 0)
            draw_tilegen(0);
        uint64_t tb = timer_us_gettime64();
        emit_list(list);
        if (list == 0 && rtt_vp >= 0) {   /* the small viewport's texture, in front of the main 3D */
            pvr_poly_hdr_t *hh = (pvr_poly_hdr_t *)pvr_dr_target(dr_state);
            memcpy(hh, &rtt_hdr, sizeof rtt_hdr);
            pvr_dr_commit(hh);
            const float x0 = rtt_x, x1 = rtt_x + rtt_w, y0 = rtt_y, y1 = rtt_y + rtt_h;
            const float u1 = rtt_w / 256.0f, v1 = rtt_h / 256.0f;
            const float qx[4] = { x0, x1, x0, x1 }, qy[4] = { y0, y0, y1, y1 }, qu[4] = { 0, u1, 0, u1 }, qv[4] = { 0, 0, v1, v1 };
            for (int k = 0; k < 4; k++) {
                pvr_vertex_t *q = pvr_dr_target(dr_state);
                q->flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                q->x = qx[k]; q->y = qy[k]; q->z = 1e9f; q->u = qu[k]; q->v = qv[k];
                q->argb = 0xFFFFFFFF; q->oargb = 0;
                pvr_dr_commit(q);
            }
        }
        uint64_t tc = timer_us_gettime64();
        if (list == 2)
            draw_tilegen(1);
        g_tg_us += (uint32_t)(tb - ta + timer_us_gettime64() - tc);
        g_emit_us += (uint32_t)(tc - tb);
        pvr_list_finish();
    }
#ifdef ECA_PORTRAIT_FULL
    e_vp_only = -1;
#endif
    g_rstage = 6;
    uint64_t tf = timer_us_gettime64();
    pvr_scene_finish();
    g_sum_finish += timer_us_gettime64() - tf;
#ifndef ECA_NO_ROUTE_TEX
    route_tex_prefetch();
#endif
    g_sum_emit += g_emit_us + g_rtt_us;
    if (e_verts > g_vert_max) g_vert_max = e_verts;
    g_sum_verts += e_verts; g_sum_strips += g_render_polys; g_sum_draws += ndraws;
    g_sum_tg += g_tg_us;
    g_rstage = 7;
    g_render_frames_done++;
#ifdef ECA_VPLOG
    if (g_r3d_frames == ECA_VPLOG_FRAME) vplog_done = 1;
#endif
    g_render_us = (uint32_t)(timer_us_gettime64() - t0);
    g_walk_us = (uint32_t)(t_walk - t0);
#ifdef ECA_SCENELOG
    {   /* timeline: per rendered frame, draws, deferred conversions, loader backlog */
        static uint32_t last_def, last_conv, last_tc;
        static uint64_t last_pw, last_end;
        uint64_t now = timer_us_gettime64();
        {
            dbglog(DBG_INFO, "MP fails alloc %lu slot %lu queue %lu notfound %lu; find %d %d\n", (unsigned long)g_mp_fail_alloc,
                   (unsigned long)g_mp_fail_slot, (unsigned long)g_mp_fail_queue, (unsigned long)g_mp_notfound,
                   0, 0);
        }
        dbglog(DBG_INFO, "RS %lu walk-us %lu check-us %lu emit-us %lu tg-us %lu total-us %lu polys %lu\n", (unsigned long)mc_frame,
               (unsigned long)g_walk_us, (unsigned long)g_check_us, (unsigned long)g_emit_us, (unsigned long)g_tg_us,
               (unsigned long)g_render_us, (unsigned long)g_render_polys);
        dbglog(DBG_INFO, "RF %lu t %lu draws %d defer %lu conv %lu backlog %lu tq %lu walk %lu render %lu pvrwait %lu idle-before %lu texconv %lu\n",
               (unsigned long)mc_frame, (unsigned long)(now / 1000), ndraws,
               (unsigned long)(g_cv_deferred - last_def), (unsigned long)(g_cv_models - last_conv),
               (unsigned long)(ld_head - ld_tail), (unsigned long)(tq_head - tq_tail), (unsigned long)(g_walk_us / 1000),
               (unsigned long)(g_render_us / 1000), (unsigned long)((g_t_pvrwait - last_pw) / 1000),
               (unsigned long)((t0 - last_end) / 1000), (unsigned long)(g_tex_converted - last_tc));
        last_def = g_cv_deferred; last_conv = g_cv_models; last_pw = g_t_pvrwait; last_end = now; last_tc = g_tex_converted;
    }
#endif
    g_t_render += g_render_us;
}

uint64_t g_tg_compose_us, g_tg_upload_us, g_tg_dirty_us; uint32_t g_tg_strips[2];
#ifdef ECA_TG_CHECK   /* each composition against the previous composer (tilegen.c) */
void tilegen_compose_cols_ref(uint16_t *out, int above, int y0, int y1, int x0, int x1);
uint64_t g_tgc_px, g_tgc_bad;
#endif
static void draw_tilegen(int above)
{
    static uint16_t tg_rows[512 * 32] __attribute__((aligned(32)));   /* composed 32 rows at a time */
    static uint32_t tg_frame;
    static uint16_t pending[2][48];   /* per side and 8-line row: 32-pixel columns still to rebuild */
    if (!above) {
#ifdef ECA_TG_VERIFY
        if (g_tilegen_dirty) {   /* every frame, so the check below sees an up-to-date texture */
#else
        if (g_tilegen_dirty && (++tg_frame & 1) == 0) {   /* changes are gathered over two frames */
#endif
            g_tilegen_dirty = 0;
            uint64_t d0 = timer_us_gettime64();
            tilegen_dirty_cols(pending);
            g_tg_dirty_us += timer_us_gettime64() - d0;
        }
    }
    static int tiles_last[2];
    /* no enabled layer on this side (the attract and briefings put all four in front): nothing to
       compose or draw. Enabling one is a register write, which recomposes everything. */
    if (!tilegen_side_used(above)) {
        for (int k = 0; k < 48; k++) pending[above][k] = 0;
        return;
    }
    if (!getenv_tg_off && draw_tilegen_tiles(above)) {   /* drawn as PVR tiles: no composition */
        tiles_last[above] = 1;
        return;
    }
    if (tiles_last[above]) { tiles_last[above] = 0; for (int k = 0; k < 48; k++) pending[above][k] = 0xFFFF; }   /* back to the composer: all of it */
    if (!getenv_tg_off && tg_tex[above]) {
        for (int k = 0; k < 48;) {
            uint32_t m = pending[above][k];
            if (!m) { k++; continue; }
            /* the rows below with the same columns, up to 32 lines (the buffer) */
            int k1 = k + 1;
            while (k1 < 48 && k1 - k < 4 && pending[above][k1] == m) k1++;
            for (int j = k; j < k1; j++) pending[above][j] = 0;
            int y = k * 8, ny = (k1 - k) * 8;
            k = k1;
            while (m) {   /* each run of changed columns */
                int c0 = __builtin_ctz(m), c1 = c0;
                while (c1 < 16 && (m >> c1 & 1)) c1++;
                m &= ~((1u << c1) - 1);
                int x0 = c0 * 32, x1 = c1 * 32;
                uint64_t t0 = timer_us_gettime64();
                tilegen_compose_cols(tg_rows, above, y, y + ny, x0, x1);
                uint64_t t1 = timer_us_gettime64();
#ifdef ECA_TG_CHECK
                {
                    static uint16_t ref[512 * 32] __attribute__((aligned(32)));
                    tilegen_compose_cols_ref(ref, above, y, y + ny, x0, x1);
                    for (int r = 0; r < ny; r++)
                        for (int x = x0; x < x1; x++) g_tgc_bad += ref[r * 512 + x] != tg_rows[r * 512 + x];
                    g_tgc_px += (uint64_t)ny * (uint32_t)(x1 - x0);
                    t1 = timer_us_gettime64();
                }
#endif
                for (int r = 0; r < ny; r++)   /* the run's part of each row: 64-byte multiples */
                    pvr_txr_load(tg_rows + r * 512 + x0, (uint8_t *)tg_tex[above] + (y + r) * 1024 + x0 * 2, (size_t)(x1 - x0) * 2);
                g_tg_compose_us += t1 - t0; g_tg_upload_us += timer_us_gettime64() - t1;
                g_tg_strips[above] += (uint32_t)((c1 - c0) * ny);   /* 32-pixel column lines rebuilt (RBENCH: / 32 for blocks) */
            }
        }
#ifdef ECA_TG_VERIFY
        {   /* every 16th frame: the texture against a full composition (Flycast checks) */
            static uint32_t vf;
            if ((++vf & 15) == 0) {
                uint32_t bad = 0, badstrips = 0;
                for (int k = 0; k < 12; k++) {
                    tilegen_compose_cols(tg_rows, above, k * 32, k * 32 + 32, 0, 512);
                    uint32_t b0 = bad;
                    for (int r = 0; r < 32; r++) {
                        const volatile uint16_t *t = (const volatile uint16_t *)((uint8_t *)tg_tex[above] + (k * 32 + r) * 1024);
                        for (int x = 0; x < 496; x++) bad += t[x] != tg_rows[r * 512 + x];
                    }
                    if (bad != b0) badstrips |= 1u << k;
                }
                dbglog(DBG_INFO, "TGV %lu side %d: %lu pixels differ (strips %03lX)\n", (unsigned long)g_r3d_frames, above,
                       (unsigned long)bad, (unsigned long)badstrips);
            }
        }
#endif
    }
    if (!tg_tex[above])
        return;
    pvr_poly_hdr_t *hh = (pvr_poly_hdr_t *)pvr_dr_target(dr_state);
    memcpy(hh, &tg_hdr[above], sizeof tg_hdr[above]);
    pvr_dr_commit(hh);
    const float u1 = 496.0f / 512.0f, v1 = 384.0f / 512.0f, z = above ? 1e10f : 1e-7f;
    const float xs[4] = { 0, 640, 0, 640 }, ys[4] = { 0, 0, 480, 480 };
    const float us[4] = { 0, u1, 0, u1 }, vs[4] = { 0, 0, v1, v1 };
    for (int k = 0; k < 4; k++) {
        pvr_vertex_t *q = pvr_dr_target(dr_state);
        q->flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        q->x = xs[k]; q->y = ys[k]; q->z = z; q->u = us[k]; q->v = vs[k];
        q->argb = 0xFFFFFFFF; q->oargb = 0;
        pvr_dr_commit(q);
    }
}
