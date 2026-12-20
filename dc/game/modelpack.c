/* Mac runner: write the pre-converted model pack (docs/CONVERTER.md, "Model pack"). Linked into the
 * decompilation's host runner as its extension (make assets-runner: build/eca-host-assets; the hooks
 * host_ext_frame / host_ext_exit at the end). Run it from this repository's root (it reads gamedata/
 * and writes build/disc/data/).
 *
 * ECA_MODELPACK=<Flycast serial log of a -DECA_USELOG run> takes the "U M <address> <colour table>
 * <frame>" lines (models in first-use order) and, as the game replays to each model's frame (same
 * scripted input, ECA_INPUT), converts it with the Dreamcast's own converter (modelconv.h) using
 * the polygon RAM of that moment (colour tables). At exit it writes build/disc/data/models.pack:
 *   'EMP2', u32 count, then count x { u32 address, u32 colour table, u32 offset, u32 file order }
 *   sorted by (address, colour table), then the models (format 2, modelconv.h: equal vertices
 *   shared) in first-use order,
 *   each padded to 32 bytes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hw.h"

static const uint32_t *vrom;   /* gamedata/vrom.bin, little-endian words as in the file */
static inline uint32_t vrom_word(uint32_t a)
{
    a &= 0xFFFFFF;
    if (a < 0x100000) return r3d_word(2, a);
    return a < (64u << 20) / 4 ? vrom[a] : 0;
}
#define MC_WORD(a) vrom_word(a)
#define MC_CTAB(a) r3d_word(2, a)
#define MC_ALLOC(n) malloc(n)
#define MC_FREE(p) free(p)
#define MC_BEGIN() ((void)0)
#define MC_END() ((void)0)
#define MC_MISSING 0
#define MC_DEFERRED() ((void)0)
#define MC_DEDUP   /* equal corners share one vertex */
#include "modelconv.h"

typedef struct { uint32_t addr, ctab, frame; pmodel_t *m; } mp_t;
static mp_t *mp;
static int mp_n, mp_next;

void modelpack_frame(uint32_t frame)
{
    static int init;
    if (!init) {
        init = 1;
        const char *log = getenv("ECA_MODELPACK");
        if (!log) return;
        FILE *f = fopen("gamedata/vrom.bin", "rb");
        if (!f) { fprintf(stderr, "modelpack: gamedata/vrom.bin missing\n"); return; }
        uint32_t *v = malloc(64u << 20);
        fread(v, 1, 64u << 20, f);
        fclose(f);
        vrom = v;
        FILE *l = fopen(log, "rb");
        char line[256];
        unsigned a, c, fr;
        int cap = 0;
        while (l && fgets(line, sizeof line, l))
            if (sscanf(line, "U M %x %x %u", &a, &c, &fr) == 3) {
                if (mp_n == cap) mp = realloc(mp, (cap = cap ? cap * 2 : 4096) * sizeof *mp);
                mp[mp_n++] = (mp_t){ a, c, fr, NULL };
            }
        if (l) fclose(l);
        fprintf(stderr, "modelpack: %d models to convert\n", mp_n);
    }
    while (vrom && mp_next < mp_n && mp[mp_next].frame <= frame) {
        mp[mp_next].m = convert_model(mp[mp_next].addr, mp[mp_next].ctab);
        mp_next++;
    }
}

static int cmp_key(const void *x, const void *y)
{
    const uint32_t *a = x, *b = y;
    return a[0] != b[0] ? (a[0] < b[0] ? -1 : 1) : a[1] != b[1] ? (a[1] < b[1] ? -1 : 1) : 0;
}

void modelpack_write(void)
{
    if (!vrom || !mp_n) return;
    for (; mp_next < mp_n; mp_next++)   /* models first used after the replay stopped */
        mp[mp_next].m = convert_model(mp[mp_next].addr, mp[mp_next].ctab);
    uint32_t (*idx)[4] = calloc(mp_n, 16);
    uint32_t off = 8 + 16 * (uint32_t)mp_n, n = 0;
    for (int k = 0; k < mp_n; k++) {
        if (!mp[k].m) continue;
        idx[n][0] = mp[k].addr; idx[n][1] = mp[k].ctab; idx[n][2] = off; idx[n][3] = n;
        off += (mp[k].m->bytes + 31) & ~31u;
        n++;
    }
    /* file order is first-use order; the index is sorted by key */
    uint32_t (*sorted)[4] = malloc(n * 16);
    memcpy(sorted, idx, n * 16);
    qsort(sorted, n, 16, cmp_key);
    FILE *f = fopen("build/disc/data/models.pack", "wb");
    if (!f) return;
    fwrite("EMP2", 1, 4, f);
    fwrite(&n, 4, 1, f);
    fwrite(sorted, 16, n, f);
    /* index rows were written with header size for mp_n entries: pad to it */
    static const uint8_t zero[32];
    for (uint32_t k = n; k < (uint32_t)mp_n; k++) fwrite(zero, 16, 1, f);
    uint32_t total = 0;
    for (int k = 0; k < mp_n; k++) {
        if (!mp[k].m) continue;
        uint32_t b = mp[k].m->bytes;
        fwrite(mp[k].m, 1, b, f);
        fwrite(zero, 1, ((b + 31) & ~31u) - b, f);
        total += (b + 31) & ~31u;
    }
    fclose(f);
    fprintf(stderr, "modelpack: %u models, %.2f MB -> build/disc/data/models.pack\n", n, total / 1048576.0);
}

/* ---- route-ordered pack (ECA_ROUTEPACK=1): models in the order a drive first shows them, with
 * the stretch of road where each first appears.
 *
 * Each Real3D frame this walks the scene as the Dreamcast renderer does (render.c: viewports,
 * node culling against the game's planes, level of detail, inherited model scale, the model's
 * sphere against the viewport; keep the two in step) and converts every model it meets for the
 * first time, with the polygon RAM of that moment (colour tables). Polygon RAM models change every
 * frame and are not packed. The route position is the stage (0x1F0208) and the node of the course
 * line the game traces the player along (PlayerPosTask *0x1F0368 + 0x28) while a stage is driven
 * (0x1F036C == 6, 0x2AD0E8 == 6); otherwise "not driving". Run it with the autopilot, e.g.
 *     ECA_ROUTEPACK=1 ECA_WARP=1 ECA_AUTOPILOT=1 ECA_AP_KEEPHP=1200 ECA_INPUT_VBLANK=1 \
 *       ECA_INPUT="$(python3 eca-decomp/tools/coverage_scenarios.py autopilot 80000)" ECA_FRAMES=80000 build/eca-host
 * At exit it writes build/disc/data/models.pack (file order = first use) and models.route:
 *     'EMR3', u32 stages (4), then per stage: u32 legs, then per leg (a course line: to the accident,
 *     to the hospital, ...): u32 course header address, u32 nodes, u32 begin (the first pack order
 *     index first used on the leg), nodes x u32 end[k]: one past the last order index first used at a
 *     node <= k of the leg (non-decreasing); then the leg's textures: u32 count, nodes x u32 tend[k]
 *     (the same for the texture list), count x u32 texture descriptor (render.c's, after the node's
 *     texture offset; bits 0-21) in the order the leg first draws them. Only the first pass through
 *     each stage counts. */
#include <math.h>
#include "cpu.h"

typedef struct { float m[12]; } rmat;
typedef struct {
    float l, r, b, t, inv_n[4];
    float bnlu, bnlv, bntu, bntw, bnru, bnrv, bnbu, bnbw;
    int full;
    uint32_t mbase, lodbase;
    rmat base;
} rvp_t;

static inline float rf32(uint32_t w) { union { uint32_t u; float f; } x = { w }; return x.f; }
static inline uint32_t rcull(uint32_t a)
{
    a &= 0xFFFFFF;
    if (a >= 0x800000 && a < 0x840000) return r3d_word(1, a & 0x3FFFF);
    if (a < 0x100000) return r3d_word(0, a);
    return 0;
}
static inline float rr3d_float32(uint32_t a)
{
    uint32_t e = (a & 0x7E000000) >> 25;
    e += (e <= 31) ? 127 : 127 - 64;
    return rf32((a & 0x80000000) | (e << 23) | ((a & 0x1FFFFFF) >> 2));
}
static inline float rr3d_float16(uint32_t a) { return rr3d_float32(a << 15); }
static void rmat_mul(rmat *o, const rmat *a, const rmat *b)
{
    for (int i = 0; i < 3; i++) {
        float a0 = a->m[i * 4], a1 = a->m[i * 4 + 1], a2 = a->m[i * 4 + 2], a3 = a->m[i * 4 + 3];
        o->m[i * 4 + 0] = a0 * b->m[0] + a1 * b->m[4] + a2 * b->m[8];
        o->m[i * 4 + 1] = a0 * b->m[1] + a1 * b->m[5] + a2 * b->m[9];
        o->m[i * 4 + 2] = a0 * b->m[2] + a1 * b->m[6] + a2 * b->m[10];
        o->m[i * 4 + 3] = a0 * b->m[3] + a1 * b->m[7] + a2 * b->m[11] + a3;
    }
}
static rmat rtable_matrix(uint32_t mbase, uint32_t n)
{
    rmat m;
    uint32_t a = mbase + n * 12;
    float s[12];
    for (int k = 0; k < 12; k++) s[k] = rf32(rcull(a + k));
    m.m[0] = s[3]; m.m[1] = s[4]; m.m[2] = s[5]; m.m[3] = s[0];
    m.m[4] = s[6]; m.m[5] = s[7]; m.m[6] = s[8]; m.m[7] = s[1];
    m.m[8] = s[9]; m.m[9] = s[10]; m.m[10] = s[11]; m.m[11] = s[2];
    return m;
}

typedef struct { uint32_t addr, ctab, order; int stage, node; pmodel_t *m; int dstage, dleg, dnode; uint32_t dframe; } rp_t;
static rp_t *rp;
static int rp_n, rp_cap;
#define RP_HASH (1 << 17)
static int32_t rp_hash[RP_HASH];   /* model + 1, 0 = empty */
static int rp_stage = -1, rp_node = -1, rp_leg = -1, rp_max_stage = -1, rp_moving;
static uint32_t rp_frame;
/* a stage's legs: the course lines the game traces (to the accident, then to the hospital, ...),
   each with its own node numbering, told apart by the course header's address in ROM */
#define RP_LEGS 8
typedef struct { uint32_t header, nodes, begin, end[4096]; uint32_t *tex, *tnode, ntex, tcap; } rp_leg_t;   /* tex: in first-drawn order */
static rp_leg_t rp_legs[4][RP_LEGS];
static int rp_nlegs[4];

static rp_t *rp_get(uint32_t addr, uint32_t ctab)
{
    uint32_t h = ((addr * 2654435761u) ^ (ctab * 40503u)) & (RP_HASH - 1);
    while (rp_hash[h]) {
        rp_t *e = &rp[rp_hash[h] - 1];
        if (e->addr == addr && e->ctab == ctab) return e;
        h = (h + 1) & (RP_HASH - 1);
    }
    if (rp_n == rp_cap) rp = realloc(rp, (rp_cap = rp_cap ? rp_cap * 2 : 8192) * sizeof *rp);
    rp_t *e = &rp[rp_n];
    e->addr = addr; e->ctab = ctab; e->order = (uint32_t)rp_n; e->stage = rp_stage; e->node = rp_node;
    e->dstage = -1; e->dleg = -1; e->dnode = -1; e->dframe = 0;
    e->m = convert_model(addr, ctab);
    rp_hash[h] = ++rp_n;
    return e;
}

/* a frame that would credit this many models at once is a camera cut (a fly-by or an overview
   of the city while the ambulance moves): its models are credited where a later, normal frame
   draws them */
#define RP_FRESH_MAX 100000   /* (off: a stage start legitimately shows hundreds of new models a frame) */
static int rp_fresh[RP_FRESH_MAX], rp_nfresh;
#define RP_TFRESH 65536
static uint32_t rp_tfresh[RP_TFRESH], rp_ntfresh;   /* texture descriptors drawn this frame */
#define RP_THASH (1 << 16)
static uint32_t rp_thash[RP_THASH];   /* (stage, leg, descriptor) + 1 already credited */
static int rp_tseen(uint32_t key)   /* 1 if seen, else records it */
{
    uint32_t h = (key * 2654435761u) & (RP_THASH - 1);
    while (rp_thash[h]) {
        if (rp_thash[h] == key + 1) return 1;
        h = (h + 1) & (RP_THASH - 1);
    }
    rp_thash[h] = key + 1;
    return 0;
}
/* the colour table: one register, as Supermodel's New3D (m_colorTableAddr): a node with one sets it
   (after its siblings were walked) for everything drawn after it, in its subtree or not, and in later
   frames; 0x400 at power-on. Scoped to the node's subtree, as before (-DECA_CTAB_SCOPED), walls on
   Cermak Street read another table: their colour was black, and the texture is multiplied by it. */
/* ---- texture keys (ECA_TEXKEYS=<file>): every texture a model the walk reaches uses, on every
 * frame (attract, briefings, cut scenes and standing still too, and the polygon RAM models), as a
 * "U Y" line the first time its pack key is seen: the same key and upload render.c's texture cache
 * looks up and logs (-DECA_USELOG), so tools/texpack_add.py builds the texture pack from host runs
 * alone (tools/make_assets.sh). Keys whose texels are not streamed from VROM or the banked CROM are
 * converted at run time on the Dreamcast and are not logged. */
static FILE *tk_f;
#define TK_HASH (1 << 17)
static uint64_t tk_seen[TK_HASH];
static uint32_t tk_count;
static int tk_new(uint64_t key)   /* 1 the first time */
{
    uint32_t h = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 47) & (TK_HASH - 1);
    while (tk_seen[h]) {
        if (tk_seen[h] == key + 1) return 0;
        h = (h + 1) & (TK_HASH - 1);
    }
    tk_seen[h] = key + 1;
    return 1;
}
static void tk_desc(uint32_t d)   /* d: after the node's texture offset, as render.c's tex_for_desc gets it */
{
    const uint32_t x = (d & 63) * 32, y = ((d >> 6) & 31) * 32, page = (d >> 11) & 1, fmt = (d >> 12) & 15;
    const uint32_t w = td_w(d), h = td_h(d);
    const r3d_tex_upload_t *u = r3d_tex_lookup(page, x, y);
    if (!u || !u->from_vrom) return;
    const uint32_t wc = (uint32_t)__builtin_ctz(w) - 5, hc = (uint32_t)__builtin_ctz(h) - 5;
    const uint32_t cell = u->from_vrom == 2 ? (u->vrom | 0x80000000u | (u->rom_swap ? 0x40000000u : 0u)) : u->vrom;
    const uint32_t kd = (x >> 5) | ((y >> 5) << 6) | (page << 11) | (fmt << 12) | (wc << 16) | (hc << 19);
    if (tk_count >= TK_HASH / 2 || !tk_new((uint64_t)kd << 32 | cell)) return;
    tk_count++;
    int one = u->sixteen && x >= u->x && y >= u->y && x + w <= u->x + u->w && y + h <= u->y + u->h && x + w <= 2048 && y + h <= 1024;
    for (uint32_t cy = y; one && cy < y + h; cy += 32)   /* render.c's tex_one_upload */
        for (uint32_t cx = x; one && cx < x + w; cx += 32)
            if (r3d_tex_lookup(page, cx, cy) != u) one = 0;
    fprintf(tk_f, "U Y %06X %06X %u %u %u %u %d %u\n", kd, cell, u->x, u->y, u->w, u->h, one, rp_frame);
}
static void tk_model(const pmodel_t *m, uint32_t toff)
{
    const pgroup_t *g = pm_groups(m);
    for (uint32_t k = 0; k < m->groups; k++, g = (const pgroup_t *)((const uint8_t *)(g + 1) + g->bytes))
        if (g->tex != TD_NONE) {
            uint32_t d = g->tex;
            if (toff) {
                uint32_t x = ((d & 63) + (toff & 63)) & 63, y = (((d >> 6) & 31) + ((toff >> 6) & 31)) & 31;
                d = (d & ~0xFFFu) | x | (y << 6) | ((d ^ toff) & 0x800);
            }
            tk_desc(d);
        }
}

static uint32_t rp_ctab = 0x400;
static void rp_draw_model(uint32_t addr, const rmat *mm, const rvp_t *vp, uint32_t ctab, uint32_t toff)
{
#ifndef ECA_CTAB_SCOPED
    ctab = rp_ctab;   /* the colour table register as the walk left it (see rp_ctab) */
#endif
    addr &= 0xFFFFFF;
    if (addr < 0x100000) {   /* polygon RAM: converted every frame on the Dreamcast (not packed) */
        if (tk_f) { pmodel_t *pm = convert_model(addr, ctab); if (pm) { tk_model(pm, toff); free(pm); } }
        return;
    }
    rp_t *e = rp_get(addr, ctab);
    if (tk_f && e->m) tk_model(e->m, toff);
    if (!e->m || rp_leg < 0 || !rp_moving) return;
    /* the node where the model is first drawn (its sphere in the viewport, as render.c's draw_model)
       while the ambulance moves along the course: where the Dreamcast needs it loaded */
    const float *a = mm->m;
    float sc = 0;
    for (int col = 0; col < 3; col++) {
        float l = a[col] * a[col] + a[4 + col] * a[4 + col] + a[8 + col] * a[8 + col];
        if (l > sc) sc = l;
    }
    sc = sqrtf(sc);
    float r = e->m->r * sc, *c = e->m->c;
    float x = a[0] * c[0] + a[1] * c[1] + a[2] * c[2] + a[3], y = a[4] * c[0] + a[5] * c[1] + a[6] * c[2] + a[7];
    float z = a[8] * c[0] + a[9] * c[1] + a[10] * c[2] + a[11], d = -z;
    float dist[5] = { d - 1.0f / 16.0f, (x - vp->l * d) * vp->inv_n[0], (vp->r * d - x) * vp->inv_n[1],
                      (y - vp->b * d) * vp->inv_n[2], (vp->t * d - y) * vp->inv_n[3] };
    for (int k = 0; k < 5; k++)
        if (dist[k] < -r) return;
    if (e->dstage < 0) {
        if (rp_nfresh < RP_FRESH_MAX) rp_fresh[rp_nfresh] = (int)(e - rp);
        rp_nfresh++;   /* credited at the end of the frame, unless the frame is a camera cut */
    }
    /* its textures, as the Dreamcast asks for them (render.c's td_offset): credited to the node where
       the leg first draws them */
    const pgroup_t *g = pm_groups(e->m);
    for (uint32_t k = 0; k < e->m->groups; k++, g = (const pgroup_t *)((const uint8_t *)(g + 1) + g->bytes)) {
        uint32_t d = g->tex;
        if (d == TD_NONE) continue;
        if (toff) {
            uint32_t x = ((d & 63) + (toff & 63)) & 63, y = (((d >> 6) & 31) + ((toff >> 6) & 31)) & 31;
            d = (d & ~0xFFFu) | x | (y << 6) | ((d ^ toff) & 0x800);
        }
        if (rp_ntfresh < RP_TFRESH) rp_tfresh[rp_ntfresh++] = d & 0x3FFFFF;
    }
}

static void rp_descend_ptr(uint32_t p, const rmat *m, const rvp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms);
static int rp_sphere_outside(float x, float y, float z, float r, const rvp_t *vp)
{
    return z * vp->bnlu - x * vp->bnlv > r || z * vp->bntu + y * vp->bntw > r ||
           z * vp->bnru - x * vp->bnrv > r || z * vp->bnbu + y * vp->bnbw > r;
}
static void rp_descend_node(uint32_t a, const rmat *m, const rvp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms)
{
    if (depth > 128) return;
    uint32_t n[10];
    for (int k = 0; k < 10; k++) n[k] = rcull(a + k);
    if ((n[0] & 3) == 0 || (n[0] & 0x300) == 0x300) return;
    uint32_t child = n[7] & 0x7FFFFFF, sib = n[8] & 0x1FFFFFF;
    if (((n[0] & 7) != 6 || (n[0] & 0x10000000)) && sib && !(sib & 0x1000000))
        rp_descend_node(sib, m, vp, ctab, toff, depth + 1, nc, ms);   /* siblings get the parent's attributes */
    if (n[2] & 0x8000)   /* texture offset (as render.c's descend_node) */
        toff = ((n[2] >> 7) & 63) | ((n[2] & 31) << 6) | (((n[2] >> 14) & 1) << 11);
    if (n[0] & 4)
        ctab = rp_ctab = (((n[3] >> 19) << 0) | ((n[7] >> 28) << 13) | ((n[8] >> 25) << 17)) & 0xFFFFF;
    rmat m2 = *m;
    if (n[0] & 0x10) {
        float tx = rf32(n[4]), ty = rf32(n[5]), tz = rf32(n[6]);
        const float *A = m->m;
        m2.m[3] = A[0] * tx + A[1] * ty + A[2] * tz + A[3];
        m2.m[7] = A[4] * tx + A[5] * ty + A[6] * tz + A[7];
        m2.m[11] = A[8] * tx + A[9] * ty + A[10] * tz + A[11];
    } else if (n[3] & 0xFFF) {
        rmat t = rtable_matrix(vp->mbase, n[3] & 0xFFF);
        rmat_mul(&m2, m, &t);
    }
    if (n[0] & 0x80)
        for (int c = 0; c < 3; c++) {
            float sc = sqrtf(m2.m[c] * m2.m[c] + m2.m[4 + c] * m2.m[4 + c] + m2.m[8 + c] * m2.m[8 + c]);
            for (int r = 0; r < 3; r++) m2.m[r * 4 + c] = vp->base.m[r * 4 + c] * sc;
        }
    int nocull = nc || (n[1] & 2) != 0;
    float scale = (n[1] & 1) ? rf32(n[1] & ~3u) : ms;
    if (!nocull && rp_sphere_outside(m2.m[3], m2.m[7], m2.m[11], rr3d_float16(n[9] & 0xFFFF) * scale, vp)) return;
    uint32_t lodp = (n[3] >> 12) & 0x7F;
    float lods = 3.4e38f;
    if (!nocull && lodp != 0x7F) {
        float x = m2.m[3], y = m2.m[7], z = m2.m[11], dist = sqrtf(x * x + y * y + z * z);
        lods = dist > 0 ? rr3d_float16(n[9] >> 16) * scale / dist : 3.4e38f;
        if (lods < rf32(rcull(vp->lodbase + lodp * 8 + 3 * 2))) return;
    }
    if (n[0] & 8) {
        uint32_t lt = child & 0xFFFFFF;
        int k = 0;
        if (lodp != 0x7F && !nocull)
            for (k = 0; k < 3; k++)
                if (lods >= rf32(rcull(vp->lodbase + lodp * 8 + k * 2)) && (rcull(lt + k) & 0x1000000)) break;
        uint32_t e = rcull(lt + k) & 0xFFFFFF;
        if (child & 0x1000000) rp_draw_model(e, &m2, vp, ctab, toff);
        else rp_descend_node(e, &m2, vp, ctab, toff, depth + 1, nocull, scale);
    } else
        rp_descend_ptr(child, &m2, vp, ctab, toff, depth + 1, nocull, scale);
}
static void rp_descend_ptr(uint32_t p, const rmat *m, const rvp_t *vp, uint32_t ctab, uint32_t toff, int depth, int nc, float ms)
{
    if ((p & 0xFFFFFF) == 0) return;
    uint32_t t = (p >> 24) & 5;
    if (t == 0) rp_descend_node(p & 0xFFFFFF, m, vp, ctab, toff, depth, nc, ms);
    else if (t == 1) rp_draw_model(p & 0xFFFFFF, m, vp, ctab, toff);
    else if (t == 4)
        for (int k = 0; k < 1024; k++) {
            uint32_t e = rcull((p & 0xFFFFFF) + k);
            if (!(e & 0x1000000)) rp_descend_node(e & 0xFFFFFF, m, vp, ctab, toff, depth + 1, nc, ms);
            if (e & 0x2000000) break;
        }
}

static void routepack_write(void);
void routepack_frame(uint32_t frame)
{
    static int on = -1;
    if (on < 0) {
        on = getenv("ECA_ROUTEPACK") != NULL || getenv("ECA_TEXKEYS") != NULL;
        if (!on) return;
        if (getenv("ECA_TEXKEYS") && !(tk_f = fopen(getenv("ECA_TEXKEYS"), "w"))) fprintf(stderr, "texkeys: cannot write %s\n", getenv("ECA_TEXKEYS"));
        FILE *f = fopen("gamedata/vrom.bin", "rb");
        if (!f) { fprintf(stderr, "routepack: gamedata/vrom.bin missing\n"); on = 0; return; }
        uint32_t *v = malloc(64u << 20);
        fread(v, 1, 64u << 20, f);
        fclose(f);
        vrom = v;
        if (getenv("ECA_ROUTEPACK")) atexit(routepack_write);
    }
    if (!on || frame < 400) return;   /* the boot pass touches every object once (as render.c) */
    rp_frame = frame;
    rp_nfresh = 0;
    rp_ntfresh = 0;
    rp_stage = -1; rp_node = -1; rp_leg = -1;
    if (mem_r32(0x1F036C) == 6 && mem_r32(0x2AD0E8) == 6) {
        uint32_t st = mem_r32(0x1F0208), tr = mem_r32(0x1F0368);
        if (st < 4 && (int)st >= rp_max_stage && tr && tr < 0x800000) {   /* the first pass through each stage */
            int idx = (int)mem_r32(tr + 0x28);
            uint32_t hdr = mem_r32(tr + 0x3C);
            if (idx >= 0 && idx < 4096 && hdr) {
                rp_max_stage = (int)st;
                int l = 0;
                while (l < rp_nlegs[st] && rp_legs[st][l].header != hdr) l++;
                if (l == rp_nlegs[st] && l < RP_LEGS) {
                    rp_legs[st][l].header = hdr; rp_legs[st][l].begin = 0xFFFFFFFFu;
                    rp_nlegs[st]++;
                    fprintf(stderr, "routepack: stage %u leg %d (course header %08X) from frame %u\n", st + 1, l, hdr, frame);
                }
                if (l < rp_nlegs[st]) {
                    uint32_t pl = mem_r32(0x1F0214) & 7, car = mem_r32(0x2A328C + 4 * pl);
                    float vx = car && car < 0x800000 ? rf32(mem_r32(car + 0x6C)) : 0, vz = car && car < 0x800000 ? rf32(mem_r32(car + 0x74)) : 0;
                    rp_moving = vx * vx + vz * vz > 1.0f;   /* not stopped at the accident or the hospital (cut scenes) */
                    /* the stage's closing sequence moves the tracer back (to node ~31 of 251 in stage 1)
                       with the ambulance still moving: only forward progress along the course counts */
                    static int maxnode[4][RP_LEGS];
                    if (idx > maxnode[st][l]) maxnode[st][l] = idx;
                    if (idx + 10 < maxnode[st][l]) rp_moving = 0;
                    rp_stage = (int)st; rp_node = idx; rp_leg = l;
                    if ((uint32_t)idx + 1 > rp_legs[st][l].nodes) rp_legs[st][l].nodes = (uint32_t)idx + 1;
                }
            }
        }
    }
    for (int pri = 0; pri < 4; pri++) {
        uint32_t addr = 0x800000;
        for (int guard = 0; guard < 32 && addr && addr != 0x01000000; guard++) {
            uint32_t v[0x26];
            for (int k = 0; k < 0x26; k++) v[k] = rcull(addr + k);
            uint32_t next = v[1];
            if (((v[0] >> 3) & 3) == (uint32_t)pri && !(v[0] & 0x20)) {
                rvp_t vp;
                float cv = rf32(v[8]), cw = rf32(v[9]), io = rf32(v[10]), jo = rf32(v[11]);
                vp.l = (0 - jo) / cv; vp.r = (1 - jo) / cv; vp.b = -(1 - io) / cw; vp.t = -(0 - io) / cw;
                vp.inv_n[0] = 1.0f / sqrtf(1 + vp.l * vp.l); vp.inv_n[1] = 1.0f / sqrtf(1 + vp.r * vp.r);
                vp.inv_n[2] = 1.0f / sqrtf(1 + vp.b * vp.b); vp.inv_n[3] = 1.0f / sqrtf(1 + vp.t * vp.t);
                vp.bnlu = rf32(v[0x0C]); vp.bnlv = rf32(v[0x0D]); vp.bntu = rf32(v[0x0E]); vp.bntw = rf32(v[0x0F]);
                vp.bnru = rf32(v[0x10]); vp.bnrv = rf32(v[0x11]); vp.bnbu = rf32(v[0x12]); vp.bnbw = rf32(v[0x13]);
                vp.mbase = v[0x16] & 0xFFFFFF;
                vp.lodbase = v[0x17] & 0xFFFFFF;
                rmat base = { { 0, 1, 0, 0, 0, 0, -1, 0, -1, 0, 0, 0 } };
                rmat m0 = rtable_matrix(vp.mbase, 0);
                rmat_mul(&vp.base, &base, &m0);
                float w = (float)((v[0x14] & 0xFFFF) >> 2), h = (float)((v[0x14] >> 16) >> 2);
                if (w > 0 && h > 0 && cv != 0 && cw != 0)
                    rp_descend_ptr(v[2], &vp.base, &vp, 0, 0, 0, 0, 1.0f);
            }
            if (next == addr) break;
            addr = next & 0xFFFFFF;
            if (!addr) break;
        }
    }
    if (getenv("ECA_ROUTEPACK_TRACE") && (frame % 60 == 0 || rp_nfresh > 40))
        fprintf(stderr, "RPT f %u stage %d leg %d node %d moving %d fresh %d\n", frame, rp_stage + 1, rp_leg, rp_node, rp_moving, rp_nfresh);
    if (rp_nfresh > RP_FRESH_MAX) {
        fprintf(stderr, "routepack: frame %u (stage %d node %d): %d models drawn for the first time, a camera cut: not credited\n",
                frame, rp_stage + 1, rp_node, rp_nfresh);
        return;
    }
    for (int k = 0; k < rp_nfresh; k++) {
        rp_t *e = &rp[rp_fresh[k]];
        if (e->dstage >= 0) continue;
        e->dstage = rp_stage; e->dleg = rp_leg; e->dnode = rp_node; e->dframe = rp_frame;
    }
    if (rp_stage >= 0 && rp_leg >= 0) {
        rp_leg_t *L = &rp_legs[rp_stage][rp_leg];
        for (uint32_t k = 0; k < rp_ntfresh; k++) {
            if (rp_tseen((uint32_t)rp_stage << 26 | (uint32_t)rp_leg << 22 | rp_tfresh[k])) continue;
            if (L->ntex == L->tcap) {
                L->tcap = L->tcap ? L->tcap * 2 : 1024;
                L->tex = realloc(L->tex, L->tcap * 4);
                L->tnode = realloc(L->tnode, L->tcap * 4);
            }
            L->tex[L->ntex] = rp_tfresh[k];
            L->tnode[L->ntex++] = (uint32_t)rp_node;
        }
    }
}

static int rp_cmp_frame(const void *x, const void *y)
{
    const rp_t *a = &rp[*(const int *)x], *b = &rp[*(const int *)y];
    return a->dframe != b->dframe ? (a->dframe < b->dframe ? -1 : 1) : (a->order < b->order ? -1 : a->order > b->order);
}
static void routepack_write(void)
{
    /* file order: the models never drawn while driving (attract, briefings, selection screens, the
       cut scenes at the accident and the hospital) in first-use order, then the driven ones in the
       order they are first drawn on the road */
    int *seq = malloc((size_t)rp_n * sizeof *seq), n = 0, nr = 0;
    for (int k = 0; k < rp_n; k++) if (rp[k].m && rp[k].dstage < 0) seq[n++] = k;
    int first_routed = n;
    for (int k = 0; k < rp_n; k++) if (rp[k].m && rp[k].dstage >= 0) seq[n++] = k, nr++;
    qsort(seq + first_routed, (size_t)nr, sizeof *seq, rp_cmp_frame);
    uint32_t (*idx)[4] = malloc((size_t)n * 16), off = 8 + 16 * (uint32_t)n;
    for (int j = 0; j < n; j++) {
        rp_t *e = &rp[seq[j]];
        idx[j][0] = e->addr; idx[j][1] = e->ctab; idx[j][2] = off; idx[j][3] = (uint32_t)j;
        off += (e->m->bytes + 31) & ~31u;
        if (e->dstage >= 0) {   /* the route table */
            rp_leg_t *L = &rp_legs[e->dstage][e->dleg];
            if (L->begin == 0xFFFFFFFFu || (uint32_t)j < L->begin) L->begin = (uint32_t)j;
            if ((uint32_t)j + 1 > L->end[e->dnode]) L->end[e->dnode] = (uint32_t)j + 1;
        }
    }
    qsort(idx, (size_t)n, 16, cmp_key);
    FILE *f = fopen("build/disc/data/models.pack", "wb");
    if (!f) return;
    uint32_t un = (uint32_t)n;
    fwrite("EMP2", 1, 4, f);
    fwrite(&un, 4, 1, f);
    fwrite(idx, 16, (size_t)n, f);
    static const uint8_t zero[32];
    uint32_t total = 0;
    for (int j = 0; j < n; j++) {
        rp_t *e = &rp[seq[j]];
        uint32_t b = e->m->bytes;
        fwrite(e->m, 1, b, f);
        fwrite(zero, 1, ((b + 31) & ~31u) - b, f);
        total += (b + 31) & ~31u;
    }
    fclose(f);
    f = fopen("build/disc/data/models.route", "wb");
    if (!f) return;
    uint32_t hdr[2] = { 0x33524D45u, 4 };   /* "EMR3": EMR2 plus each leg's textures */
    fwrite(hdr, 4, 2, f);
    for (int st = 0; st < 4; st++) {
        uint32_t nl = (uint32_t)rp_nlegs[st];
        fwrite(&nl, 4, 1, f);
        for (int l = 0; l < rp_nlegs[st]; l++) {
            rp_leg_t *L = &rp_legs[st][l];
            uint32_t begin = L->begin == 0xFFFFFFFFu ? 0 : L->begin, last = begin;
            fwrite(&L->header, 4, 1, f);
            fwrite(&L->nodes, 4, 1, f);
            fwrite(&begin, 4, 1, f);
            for (uint32_t k = 0; k < L->nodes; k++) {
                if (L->end[k] > last) last = L->end[k];
                fwrite(&last, 4, 1, f);   /* non-decreasing */
            }
            /* the leg's textures (descriptors, in first-drawn order) and, per node, how many of them
               are first drawn up to it */
            fwrite(&L->ntex, 4, 1, f);
            uint32_t *tend = calloc(L->nodes + 1, 4), tl = 0;
            for (uint32_t k = 0; k < L->ntex; k++)   /* as the models' end[]: the last one first drawn up to the node */
                if (L->tnode[k] < L->nodes && k + 1 > tend[L->tnode[k]]) tend[L->tnode[k]] = k + 1;
            for (uint32_t k = 0; k < L->nodes; k++) {
                if (tend[k] > tl) tl = tend[k];
                fwrite(&tl, 4, 1, f);   /* non-decreasing */
            }
            free(tend);
            fwrite(L->tex, 4, L->ntex, f);
            fprintf(stderr, "routepack: stage %d leg %d: %u nodes, models %u-%u, %u textures\n", st + 1, l, L->nodes, begin, last, L->ntex);
        }
    }
    fclose(f);
    fprintf(stderr, "routepack: %d models (%d drawn while driving), %.2f MB -> build/disc/data/models.pack, models.route\n", n, nr,
            total / 1048576.0);
}

/* the host runner's extension hooks (eca-decomp host/host_main.c) */
void host_ext_frame(uint32_t frame)
{
    modelpack_frame(frame);
    routepack_frame(frame);
}
void host_ext_exit(void)
{
    modelpack_write();
}
