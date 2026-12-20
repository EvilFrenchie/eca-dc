/* Model conversion shared by the Dreamcast renderer (dc/game/render.c) and the Mac runner's
   model pack writer (eca-decomp/host/host_main.c): Real3D models -> compact PVR strips grouped by texture
   and render state. The includer defines:
     MC_WORD(a)     model memory word at Real3D address a (VROM >= 0x100000, polygon RAM below)
     MC_CTAB(a)     polygon RAM word (colour tables)
     MC_ALLOC(n)    memory for a converted model, NULL when none can be found
     MC_FREE(p)
     MC_MISSING     nonzero when MC_WORD could not supply data (conversion is abandoned)
     MC_DEFERRED()  called when a conversion is abandoned for missing data */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static int pvr_fmt_of(uint32_t fmt) { return (fmt == 0 || fmt == 5 || fmt == 6 || fmt >= 8) ? 0 : 1; }
typedef struct { float x, y, z, u, v; } v3;
#define DRAW_LIST(hl) ((hl) == 3 ? 2 : (hl))
#define TD_NONE 0xFFFFFFFFu
static inline uint32_t td_w(uint32_t d) { uint32_t b = (d >> 16) & 7; return 32u << (b >= 6 ? 0 : b); }
static inline uint32_t td_h(uint32_t d) { uint32_t b = (d >> 19) & 7; return 32u << (b >= 6 ? 0 : b); }
/* ---- converted models (format 2, models.pack 'EMP2')
 * Each Real3D model is converted once, when first drawn, and kept in a RAM cache keyed by (model
 * address, colour table). Models in polygon RAM change every frame and are converted again each
 * frame. A model is its header, a colour palette, its vertices (16-bit positions around the centre
 * c, scaled by s; texture coordinates as the upper half of a float), then its groups (one per texture
 * and render state), each a list of polygons: a 4-byte header (face normal, colour index, triangle or
 * quad, one- or two-sided) and an index per corner (a byte, or 16 bits when the model has more than
 * 256 vertices). The Mac runner's pack writer (MC_DEDUP) shares equal vertices between polygons (58% of
 * the corners are distinct); the Dreamcast's run-time conversion gives each corner its own. */
typedef struct { int16_t x, y, z; uint16_t uh, vh; } pqv_t;                     /* position = c + q * s */
typedef struct { uint32_t tex; uint16_t flags, npolys; uint32_t bytes; } pgroup_t;   /* flags: bit0 lit, bits 2-3 list, 8-15 alpha */
typedef struct { int8_t nx, ny, nz; uint8_t info; } ppoly_t;   /* info: bits 0-5 colour, bit 6 quad, bit 7 two-sided */
typedef struct { float c[3], r, s; uint16_t nverts; uint8_t groups, lists, ncols, wide; uint16_t pad; uint32_t bytes; } pmodel_t;
#define PP_QUAD 0x40u
#define PP_TWO_SIDED 0x80u
static inline const uint32_t *pm_cols(const pmodel_t *m) { return (const uint32_t *)(m + 1); }
static inline const pqv_t *pm_verts(const pmodel_t *m) { return (const pqv_t *)(pm_cols(m) + m->ncols); }
static inline const pgroup_t *pm_groups(const pmodel_t *m)
{
    return (const pgroup_t *)((const uint8_t *)pm_verts(m) + (((uint32_t)m->nverts * sizeof(pqv_t) + 3) & ~3u));
}
static inline uint32_t poly_bytes(int n, int wide) { return 4 + (uint32_t)n * (wide ? 2 : 1); }
/* round to nearest (halves away from zero) and floor without libm calls: lrintf and floorf were
   library calls on the SH-4 (with errno handling), per vertex of every model converted each frame */
static inline int32_t cv_round(float f) { return (int32_t)(f + (f < 0 ? -0.5f : 0.5f)); }
static inline float cv_floor(float f) { float t = (float)(int32_t)f; return t > f ? t - 1.0f : t; }
static inline uint16_t f16hi(float f) { union { float f; uint32_t u; } x = { f }; return (uint16_t)(x.u >> 16); }
static inline float uv_from_hi(uint16_t hi) { union { uint32_t u; float f; } c = { (uint32_t)hi << 16 }; return c.f; }

#define CV_KEYS 64
#define CV_COLS 64
static struct { uint32_t tex, flags, polys, corners, cursor, c0, wpolys, wcorners; } cv_key[CV_KEYS];   /* w*: written by pass 2 */
uint32_t g_cv_changed;   /* polygons skipped: the model's data changed between the passes (polygon RAM is read while the game writes it) */
static uint32_t cv_cols[CV_COLS];
static float cv_o[3], cv_inv_s;
static int cv_nkeys, cv_ncols;
static uint32_t cv_corners, cv_nverts;
uint32_t g_cv_models, g_cv_us, g_cv_overflow, g_cv_deferred, g_cv_colour_overflow;

#ifdef MC_DEDUP   /* the Mac runner: one vertex for equal corners (a hash of the 10-byte vertices) */
#include <stdlib.h>
#include <string.h>
static pqv_t *dd_v;
static int32_t *dd_h;
static uint32_t dd_cap, dd_hcap, dd_lim;
static void dd_reset(uint32_t corners)
{
    if (corners > dd_cap) {   /* (a failed realloc keeps the old buffers: dd_lim then refuses the excess) */
        pqv_t *v = realloc(dd_v, corners * 2 * sizeof *dd_v);
        if (v) { dd_v = v; dd_cap = corners * 2; }
    }
    uint32_t hc = 64;
    while (hc < corners * 2) hc <<= 1;
    if (hc > dd_hcap) {
        int32_t *h = realloc(dd_h, hc * sizeof *dd_h);
        if (h) { dd_h = h; dd_hcap = hc; } else hc = dd_hcap;
    }
    if (!dd_h || !dd_v) { dd_hcap = 0; dd_lim = 0; cv_nverts = 0; return; }
    memset(dd_h, 0xFF, hc * sizeof *dd_h);
    dd_hcap = hc;
    dd_lim = dd_cap < hc / 2 ? dd_cap : hc / 2;   /* inserts past the corners counted (data that changed) are refused */
    cv_nverts = 0;
}
static uint32_t dd_index(const pqv_t *q)   /* the vertex's index, added if new */
{
    if (!dd_lim) return 0xFFFFFFFFu;   /* no table (out of memory) */
    uint32_t h = 2166136261u;
    const uint8_t *b = (const uint8_t *)q;
    for (int k = 0; k < (int)sizeof *q; k++) h = (h ^ b[k]) * 16777619u;
    for (h &= dd_hcap - 1;; h = (h + 1) & (dd_hcap - 1)) {
        if (dd_h[h] < 0) {
            if (cv_nverts >= dd_lim) return 0xFFFFFFFFu;
            dd_h[h] = (int32_t)cv_nverts; dd_v[cv_nverts] = *q; return cv_nverts++;
        }
        if (!memcmp(&dd_v[dd_h[h]], q, sizeof *q)) return (uint32_t)dd_h[h];
    }
}
#endif

/* a polygon's render state, colour and corners, decoded from the Real3D stream (shared by the passes) */
typedef struct { uint32_t td, tw, th, flags, argb; int nv, key; } cv_poly_t;
static int cv_state(const uint32_t *h, cv_poly_t *p)   /* 0: skipped (discarded, invisible) */
{
    if ((h[0] & 0x300) == 0x300) return 0;   /* discarded polygon */
    uint32_t alpha = (h[6] & 0x800000) ? 255 : (((h[6] >> 18) & 0x3F) * 255) / 32;
    if ((h[0] & 0x200) && !(h[0] & 0x100)) alpha /= 2;
    if (alpha < 8) return 0;
    if (alpha > 255) alpha = 255;
    uint32_t td = TD_NONE, tw = 1, th = 1, list = alpha < 255 ? 2 : 0;
    if (h[6] & 0x400) {
        uint32_t tx = ((((h[4] & 0x1F) << 1) | ((h[5] >> 7) & 1))) & 63;
        uint32_t ty = h[5] & 0x1F;
        uint32_t page = (h[4] & 0x40) >> 6;
        uint32_t fmt = (h[6] >> 7) & 7;
        if ((h[6] & 0x80000000u) && fmt >= 1 && fmt <= 4) fmt += 7;   /* alpha-test contour formats */
        uint32_t wb = (h[3] >> 3) & 7, hb = h[3] & 7;
        td = tx | (ty << 6) | (page << 11) | (fmt << 12) | (wb << 16) | (hb << 19) | ((h[2] & 2) ? 1u << 22 : 0) |
             ((h[2] & 1) ? 1u << 23 : 0);
        tw = td_w(td);
        th = td_h(td);
        /* texture alpha counts only when the polygon asks for it (Supermodel New3D): the alpha test
           (contour, not for RGBA4) cuts out texels below 1/8 and is opaque otherwise; the
           texture-alpha bits (h[6] & 7) blend with it. Without either, the texture is opaque. */
        int alpha_test = (h[6] & 0x80000000u) && fmt != 7;
        int tex_alpha = (h[6] & 7) != 0;
        if (list == 2)
            list = (tex_alpha || alpha_test) ? 2 : 3;   /* translucent polygon; 3: ignore texel alpha */
        else if (alpha_test)
            list = 1;                                   /* punch-through */
        else if (tex_alpha)
            list = 2;
    } else if (list == 2)
        list = 3;
    p->td = td; p->tw = tw; p->th = th;
    p->flags = (h[6] & 0x10000 ? 0 : 1) | (list << 2) | (alpha << 8);
    return 1;
}
static uint32_t cv_colour(const uint32_t *h, uint32_t ctab)
{
    uint32_t r, g, b;
    if (h[1] & 2) { r = h[4] >> 24; g = (h[4] >> 16) & 0xFF; b = (h[4] >> 8) & 0xFF; }
    else {
        uint32_t cw = MC_CTAB((ctab + ((h[4] >> 8) & 0xFFF)) & 0xFFFFF);
        r = (cw >> 16) & 0xFF; g = (cw >> 8) & 0xFF; b = cw & 0xFF;
    }
#ifndef ECA_NO_TRANSLATOR
    if (h[4] & 0x80) {   /* translator map (Supermodel New3D: colour x 16): the dark colours that made
                            walls black on Cermak Street */
        r = r * 16 > 255 ? 255 : r * 16; g = g * 16 > 255 ? 255 : g * 16; b = b * 16 > 255 ? 255 : b * 16;
    }
#endif
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}
/* the polygon's corners as stored vertices, in strip order (a quad 0 1 3 2) */
static void cv_corners_q(const uint32_t *h, const cv_poly_t *p, const v3 *pos, pqv_t *out)
{
    float du = 0, dv = 0;   /* UVs near 0 by whole periods (two tiles when mirrored), then normalised */
    if (p->td != TD_NONE) {
        float pu = (float)p->tw * ((h[2] & 2) ? 2 : 1), pv = (float)p->th * ((h[2] & 1) ? 2 : 1);
        float mu = pos[0].u, mv = pos[0].v;
        for (int k = 1; k < p->nv; k++) { if (pos[k].u < mu) mu = pos[k].u; if (pos[k].v < mv) mv = pos[k].v; }
        du = cv_floor(mu / pu) * pu;
        dv = cv_floor(mv / pv) * pv;
    }
    static const int quad[4] = { 0, 1, 3, 2 };
    for (int k = 0; k < p->nv; k++) {
        const v3 *v = &pos[p->nv == 4 ? quad[k] : k];
        out[k].x = (int16_t)cv_round((v->x - cv_o[0]) * cv_inv_s);
        out[k].y = (int16_t)cv_round((v->y - cv_o[1]) * cv_inv_s);
        out[k].z = (int16_t)cv_round((v->z - cv_o[2]) * cv_inv_s);
        out[k].uh = p->td != TD_NONE ? f16hi((v->u - du) / (float)p->tw) : 0;
        out[k].vh = p->td != TD_NONE ? f16hi((v->v - dv) / (float)p->th) : 0;
    }
}

/* one pass over a model's polygons: 0 collects groups, bounds, colours and counts; 1 (MC_DEDUP) the
   distinct vertices; 2 writes vertices and polygons into the model at base */
static void cv_pass(uint32_t addr, uint32_t ctab, int pass, uint8_t *base, float *lo, float *hi, float *c, float *r2)
{
    v3 prev[4] = { { 0, 0, 0, 0, 0 } };
    uint32_t i = addr & 0xFFFFFF, corner = 0;
    pqv_t *verts = NULL;
    int wide = 0;
    if (base) { pmodel_t *m = (pmodel_t *)base; verts = (pqv_t *)pm_verts(m); wide = m->wide; }
    for (int guard = 0; guard < 4000; guard++) {
        uint32_t h[7];
        for (int k = 0; k < 7; k++) h[k] = MC_WORD(i + k);
        if (h[6] == 0)
            break;
        int nv = (h[0] & 0x40) ? 4 : 3;
        v3 pos[4];
        int j = 0;
        for (int k = 0; k < 4; k++)
            if (h[0] & (1u << k)) pos[j++] = prev[k];
        uint32_t d = i + 7;
        float uvs = (h[1] & 0x40) ? 1.0f : 0.125f;
        while (j < nv) {
            pos[j].x = (float)((int32_t)MC_WORD(d) >> 8) * (1.0f / 2048.0f);
            pos[j].y = (float)((int32_t)MC_WORD(d + 1) >> 8) * (1.0f / 2048.0f);
            pos[j].z = (float)((int32_t)MC_WORD(d + 2) >> 8) * (1.0f / 2048.0f);
            uint32_t it = MC_WORD(d + 3);
            pos[j].u = (float)(it >> 16) * uvs;
            pos[j].v = (float)(it & 0xFFFF) * uvs;
            j++;
            d += 4;
        }
        for (int k = 0; k < 4; k++) prev[k] = pos[k < nv ? k : nv - 1];
        int last = (h[1] & 4) != 0;
        i = d;
        cv_poly_t P;
        P.nv = nv;
        if (!cv_state(h, &P)) { if (last) break; continue; }
        int key = 0;
        while (key < cv_nkeys && (cv_key[key].tex != P.td || cv_key[key].flags != P.flags)) key++;
        if (pass == 0) {
            if (key == cv_nkeys) {
                if (cv_nkeys == CV_KEYS) { g_cv_overflow++; if (last) break; continue; }
                cv_key[key].tex = P.td; cv_key[key].flags = P.flags; cv_key[key].polys = cv_key[key].corners = 0;
                cv_nkeys++;
            }
            cv_key[key].polys++;
            cv_key[key].corners += (uint32_t)nv;
            cv_corners += (uint32_t)nv;
            uint32_t col = cv_colour(h, ctab);
            int ci = 0;
            while (ci < cv_ncols && cv_cols[ci] != col) ci++;
            if (ci == cv_ncols) { if (cv_ncols < CV_COLS) cv_cols[cv_ncols++] = col; else g_cv_colour_overflow++; }
            for (int k = 0; k < nv; k++) {
                const float q[3] = { pos[k].x, pos[k].y, pos[k].z };
                for (int a = 0; a < 3; a++) {
                    if (q[a] < lo[a]) lo[a] = q[a];
                    if (q[a] > hi[a]) hi[a] = q[a];
                }
            }
        } else if (key < cv_nkeys) {
            pqv_t q[4];
            cv_corners_q(h, &P, pos, q);
#ifdef MC_DEDUP
            if (pass == 1) { for (int k = 0; k < nv; k++) dd_index(&q[k]); if (last) break; continue; }
#endif
            uint32_t col = cv_colour(h, ctab);
            int ci = 0;
            while (ci < cv_ncols - 1 && cv_cols[ci] != col) ci++;
            float nx = (float)((int32_t)h[1] >> 8) * (127.0f / 4194304.0f);
            float ny = (float)((int32_t)h[2] >> 8) * (127.0f / 4194304.0f);
            float nz = (float)((int32_t)h[3] >> 8) * (127.0f / 4194304.0f);
            /* never past what pass 0 counted: the data can change between the passes, and writing on
               ran into the next block of the model arena (a game RAM page, once the arena gave some) */
            uint32_t vis[4];
            int bad = cv_key[key].wpolys >= cv_key[key].polys || cv_key[key].wcorners + (uint32_t)nv > cv_key[key].corners;
            for (int k = 0; k < nv && !bad; k++) {
#ifdef MC_DEDUP
                vis[k] = dd_index(&q[k]);
#else
                vis[k] = corner + (uint32_t)k;
#endif
                bad = vis[k] >= ((pmodel_t *)base)->nverts;
            }
            if (bad) { g_cv_changed++; if (last) break; continue; }
            cv_key[key].wpolys++;
            cv_key[key].wcorners += (uint32_t)nv;
            ppoly_t *pp = (ppoly_t *)(base + cv_key[key].cursor);
            pp->nx = (int8_t)(nx > 127 ? 127 : nx < -127 ? -127 : nx);
            pp->ny = (int8_t)(ny > 127 ? 127 : ny < -127 ? -127 : ny);
            pp->nz = (int8_t)(nz > 127 ? 127 : nz < -127 ? -127 : nz);
            pp->info = (uint8_t)(ci | (nv == 4 ? PP_QUAD : 0) | ((h[1] & 0x10) ? PP_TWO_SIDED : 0));
            uint8_t *ix = (uint8_t *)(pp + 1);
            for (int k = 0; k < nv; k++) {
                const uint32_t vi = vis[k];
                verts[vi] = q[k];
                corner++;
                if (wide) ((uint16_t *)ix)[k] = (uint16_t)vi;
                else ix[k] = (uint8_t)vi;
                const v3 *v = &pos[k];
                float ex = v->x - c[0], ey = v->y - c[1], ez = v->z - c[2], dd = ex * ex + ey * ey + ez * ez;
                if (dd > *r2) *r2 = dd;
            }
            cv_key[key].cursor += poly_bytes(nv, wide);
        }
        if (last)
            break;
    }
}

static pmodel_t *convert_model(uint32_t addr, uint32_t ctab)
{
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, c[3] = { 0, 0, 0 }, r2 = 0;
    cv_nkeys = 0; cv_ncols = 0; cv_corners = 0;
    MC_BEGIN();
    cv_pass(addr, ctab, 0, NULL, lo, hi, c, &r2);
    if (MC_MISSING) { MC_END(); MC_DEFERRED(); return NULL; }   /* loading; drawn later */
    if (!cv_ncols) cv_cols[cv_ncols++] = 0xFFFFFFFFu;
    float half = 0;
    if (cv_nkeys)
        for (int k = 0; k < 3; k++) {
            c[k] = (lo[k] + hi[k]) * 0.5f;
            if ((hi[k] - lo[k]) * 0.5f > half) half = (hi[k] - lo[k]) * 0.5f;
        }
    float qs = half > 0 ? half / 32000.0f : 1.0f;   /* 16-bit positions around the box centre */
    for (int k = 0; k < 3; k++) cv_o[k] = c[k];
    cv_inv_s = 1.0f / qs;
#ifdef MC_DEDUP
    dd_reset(cv_corners);
    cv_pass(addr, ctab, 1, NULL, lo, hi, c, &r2);
#else
    cv_nverts = cv_corners;
#endif
    if (cv_nverts > 65535) { MC_END(); return NULL; }
    int wide = cv_nverts > 256;
    size_t bytes = sizeof(pmodel_t) + 4u * (uint32_t)cv_ncols + ((cv_nverts * sizeof(pqv_t) + 3) & ~3u);
    for (int k = 0; k < cv_nkeys; k++) {
        uint32_t gb = (cv_key[k].polys * 4 + cv_key[k].corners * (wide ? 2 : 1) + 3) & ~3u;
        cv_key[k].cursor = (uint32_t)(bytes + sizeof(pgroup_t));
        bytes += sizeof(pgroup_t) + gb;
    }
    pmodel_t *m = MC_ALLOC((uint32_t)bytes);
    if (!m) { MC_END(); return NULL; }
    m->ncols = (uint8_t)cv_ncols;
    m->nverts = (uint16_t)cv_nverts;
    m->wide = (uint8_t)wide;
    m->pad = 0;
    memcpy((uint32_t *)pm_cols(m), cv_cols, 4u * (uint32_t)cv_ncols);
    for (int k = 0; k < cv_nkeys; k++) {
        pgroup_t *g = (pgroup_t *)((uint8_t *)m + cv_key[k].cursor - sizeof(pgroup_t));
        g->tex = cv_key[k].tex;
        g->flags = (uint16_t)cv_key[k].flags;
        g->npolys = (uint16_t)cv_key[k].polys;
        g->bytes = (cv_key[k].polys * 4 + cv_key[k].corners * (wide ? 2 : 1) + 3) & ~3u;
        memset((uint8_t *)(g + 1) + g->bytes - 3, 0, 3);   /* padding */
    }
    for (int k = 0; k < cv_nkeys; k++) { cv_key[k].wpolys = cv_key[k].wcorners = 0; cv_key[k].c0 = cv_key[k].cursor; }
    cv_pass(addr, ctab, 2, (uint8_t *)m, lo, hi, c, &r2);
    for (int k = 0; k < cv_nkeys; k++)
        if (cv_key[k].wpolys < cv_key[k].polys)   /* fewer than counted (changed data): draw only those written */
            ((pgroup_t *)((uint8_t *)m + cv_key[k].c0 - sizeof(pgroup_t)))->npolys = (uint16_t)cv_key[k].wpolys;
    MC_END();
    if (MC_MISSING) { MC_FREE(m); MC_DEFERRED(); return NULL; }
    m->c[0] = c[0]; m->c[1] = c[1]; m->c[2] = c[2];
    m->s = qs;
    m->r = sqrtf(r2);
    m->groups = (uint8_t)cv_nkeys;
    m->lists = 0;
    m->bytes = (uint32_t)bytes;
    for (int k = 0; k < cv_nkeys; k++)
        m->lists |= (uint8_t)(1u << DRAW_LIST((cv_key[k].flags >> 2) & 3));
    g_cv_models++;
    return m;
}
