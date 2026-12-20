/* TileGen (Model 3 2D layers) compositor, from Supermodel's documented layout (Render2D.cpp):
 * four 64x64 layers of 8x8 tiles (A, A', B, B'), a per-line stencil mask choosing A or A' and B or
 * B' in 32-pixel columns, 4- or 8-bit tiles, a 32768-colour palette (tbbbbbgggggrrrrr, t =
 * transparent), per-layer scroll (register or per-line table) and a priority bit per layer (above
 * or below the 3D). VRAM holds big-endian bytes as the CPU wrote them, so 32-bit reads give the
 * CPU's values: name table words hold the left tile in the high half.
 *
 * tilegen_compose() renders the 496x384 screen for the layers on one side of the 3D into a
 * 512-wide ARGB1555 image (alpha 0 = transparent). */
#include <string.h>
#include "hw.h"

/* TileGen is a little-endian device: the CPU's words arrive byte-reversed (as Supermodel stores
   them), so read VRAM words and registers with the byte order reversed */
static inline uint32_t rd32(const uint8_t *m, uint32_t o)
{
    o &= ~3u;
    if (__builtin_expect(o >= 0x120000u, 0))   /* 1 MB tiles and tables + 128 KB palette */
        o %= 0x120000u;
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    /* the bytes in reverse order: a little-endian load (VRAM is word-aligned; a memcpy here
       became a library call per pixel on the SH-4) */
    return *(const uint32_t *)__builtin_assume_aligned(m + o, 4);
#else
    return ((uint32_t)m[o + 3] << 24) | ((uint32_t)m[o + 2] << 16) | ((uint32_t)m[o + 1] << 8) | m[o];
#endif
}
static inline uint32_t reg(int i) { return __builtin_bswap32(g_tilegen_regs[i]); }

/* palette index of layer `layer` at tilemap pixel (x, y), or -1 if the pixel is transparent */
static int layer_pixel(const uint8_t *vram, int layer, int fourbit, uint32_t x, uint32_t y)
{
    uint32_t tx = (x >> 3) & 63, ty = (y >> 3) & 63;
    uint32_t nw = rd32(vram, 0xF8000 + layer * 0x2000 + (ty * 64 + tx) * 2 - ((tx & 1) * 2));
    uint32_t e = (tx & 1) ? (nw & 0xFFFF) : (nw >> 16);
    uint32_t px = x & 7, py = y & 7, color;
    if (fourbit) {
        uint32_t pat = ((e & 0x3FFF) << 1) | ((e >> 15) & 1);
        uint32_t row = rd32(vram, pat * 32 + py * 4);
        uint32_t nib = (row >> (28 - px * 4)) & 15;
        color = ((e & 0x7FF0) | nib);
    } else {
        uint32_t pat = e & 0x3FFF;
        uint32_t row = rd32(vram, pat * 64 + py * 8 + (px >> 2) * 4);
        uint32_t byte = (row >> (24 - (px & 3) * 8)) & 0xFF;
        color = ((e & 0x7F00) | byte);
    }
    return (int)(color & 0x7FFF);
}

static inline uint16_t pal(const uint8_t *vram, int idx, int *transparent)
{
    uint32_t c = rd32(vram, 0x100000 + idx * 4) & 0xFFFF;
    *transparent = (c >> 15) & 1;
    uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (uint16_t)(0x8000 | (r << 10) | (g << 5) | b);
}

/* the palette converted to ARGB1555 (0 = transparent), rebuilt when palette memory changes */
static uint16_t pal_cache[32768];
static void pal_update(const uint8_t *vram)
{
    if (!g_tilegen_pal_dirty) return;
    g_tilegen_pal_dirty = 0;
    for (int w = 0; w < 1024; w++) {   /* only the entries written since the last update */
        if (!g_tilegen_pal_bits[w]) continue;
        /* taken atomically: the game thread marks entries while this runs (a mark set between a
           read and a separate clear was lost, and that colour stayed stale) */
        uint32_t bits = __atomic_exchange_n(&g_tilegen_pal_bits[w], 0u, __ATOMIC_ACQUIRE);
        for (int b = 0; b < 32; b++) {
            if (!(bits >> b & 1)) continue;
            int tr, i = w * 32 + b;
            uint16_t c = pal(vram, i, &tr);
            pal_cache[i] = tr ? 0 : c;
        }
    }
}

/* A palette entry the game has queued (its copy queue: 0x9A948 queues, 0x9AA1C copies at vblank),
   shown now. The game writes tile patterns and name tables at once and their palettes through the
   queue; the Model 3 shows the screen after the vblank handler has copied them, but the 2D layers
   here are composed at the end of the game step, before it. The attract's picture montage (a
   picture a frame into two alternating tile buffers) then showed each picture with the colours of
   the one before it in that buffer. Presentation only: TileGen memory and the game are untouched,
   and the real write lands with the same colour when the queue runs. c: the 16-bit colour. */
void tilegen_palette_preview(uint32_t index, uint32_t c)
{
    index &= 0x7FFF;
    /* what TileGen memory holds for it is older: a pending mark (an earlier write not yet composed)
       must not put that back over the preview; the real write marks it again */
    __atomic_fetch_and(&g_tilegen_pal_bits[index >> 5], ~(1u << (index & 31)), __ATOMIC_RELAXED);
    pal_cache[index] = ((c >> 15) & 1) ? 0 : (uint16_t)(0x8000 | ((c & 31) << 10) | (((c >> 5) & 31) << 5) | ((c >> 10) & 31));
    g_tilegen_full = 1;   /* recompose with it */
    g_tilegen_gen++;
}

/* above = 1: layers whose priority bit puts them over the 3D; 0: the ones below */
void tilegen_compose(uint16_t *out, int above)
{
    tilegen_compose_rows(out, above, 0, 384);
}

/* rows y0..y1-1 into out (row y0 first, 512 pixels per row) */
void tilegen_compose_rows(uint16_t *out, int above, int y0, int y1)
{
    tilegen_compose_cols(out, above, y0, y1, 0, 512);
}

#ifdef ECA_TG_CHECK   /* the previous composer, pixel by pixel against the one below (render.c compares) */
/* rows y0..y1-1, pixels x0..x1-1 (x0 a multiple of 8) into out (row y0 first, 512 pixels per row) */
void tilegen_compose_cols_ref(uint16_t *out, int above, int y0, int y1, int x0, int x1)
{
    const uint8_t *vram = tilegen_vram();
    uint32_t ctrl = reg(0x20 >> 2);
    int xe = x1 < 496 ? x1 : 496;
    pal_update(vram);
    for (int y = y0; y < y1; y++) {
        uint32_t mask = rd32(vram, 0xF7000 + y * 4);
        uint16_t *line = out + (y - y0) * 512;
        memset(line + x0, 0, (x1 - x0) * 2);
        /* pairs drawn bottom to top: B/B' (2, 3), then A/A' (0, 1) */
        for (int pair = 1; pair >= 0; pair--) {
            int prim = pair * 2, alt = pair * 2 + 1;
            uint32_t pmask = pair == 0 ? (mask >> 16) : (mask & 0xFFFF);
            for (int which = 0; which < 2; which++) {
                int layer = which ? alt : prim;
                uint32_t sreg = reg((0x60 >> 2) + layer);
                if (!(sreg >> 31)) continue;
                if (((ctrl >> (8 + layer)) & 1) != (uint32_t)above) continue;
                int fourbit = (ctrl >> (12 + layer)) & 1;
                uint32_t ys = (sreg >> 16) & 0x1FF;
                uint32_t xs = sreg & 0x3FF;
                if (sreg & 0x8000) {   /* per-line horizontal scroll from the VRAM table */
                    uint32_t w = rd32(vram, 0xF6000 + layer * 0x400 + ((y & 511) >> 1) * 4);   /* by screen line */
                    xs = ((y & 1) ? (w & 0xFFFF) : (w >> 16)) & 0x3FF;
                }
                /* one 8-pixel tile row at a time (split at the stencil's 32-pixel columns) */
                uint32_t ty = ((y + ys) & 511) >> 3, py = (y + ys) & 7;
                for (int x = x0; x < xe;) {
                    uint32_t mx = (x + xs) & 511;
                    int run = 8 - (int)(mx & 7);
                    int colend = ((x >> 5) + 1) * 32;
                    if (x + run > colend) run = colend - x;
                    if (x + run > xe) run = xe - x;
                    /* stencil: bit per 32 pixels (the first 16 pixels are overscan), 1 = primary */
                    int use_primary = (pmask >> (15 - (x >> 5))) & 1;   /* bit per 32 screen pixels */
                    if (use_primary != !which) { x += run; continue; }
                    uint32_t tx = (mx >> 3) & 63;
                    uint32_t nw = rd32(vram, 0xF8000 + layer * 0x2000 + (ty * 64 + tx) * 2 - ((tx & 1) * 2));
                    uint32_t e = (tx & 1) ? (nw & 0xFFFF) : (nw >> 16);
                    uint32_t r0, r1 = 0, base;
                    if (fourbit) {
                        uint32_t pat = ((e & 0x3FFF) << 1) | ((e >> 15) & 1);
                        r0 = rd32(vram, pat * 32 + py * 4);
                        base = e & 0x7FF0;
                    } else {
                        uint32_t pat = e & 0x3FFF;
                        r0 = rd32(vram, pat * 64 + py * 8);
                        r1 = rd32(vram, pat * 64 + py * 8 + 4);
                        base = e & 0x7F00;
                    }
                    /* the tile row's pixels px0..px0+run-1: shift the row so pixel px0 is at the top */
                    uint32_t px0 = mx & 7;
                    const uint16_t *pc = pal_cache + (base & 0x7FFF);
                    uint16_t *o = line + x;
                    if (!(r0 | r1) && !pc[0]) { x += run; continue; }   /* an empty tile row (most of the HUD) */
                    if (fourbit) {
                        uint32_t bits = r0 << (px0 * 4);
                        for (int i = 0; i < run; i++, bits <<= 4) {
                            uint16_t c = pc[bits >> 28];
                            if (c) o[i] = c;
                        }
                    } else {   /* pixels 0-3 in r0, 4-7 in r1 (32-bit shifts: no 64-bit arithmetic on the SH-4) */
                        int i = 0;
                        uint32_t px = px0;
                        for (uint32_t bits = r0 << (px * 8); px < 4 && i < run; i++, px++, bits <<= 8) {
                            uint16_t c = pc[bits >> 24];
                            if (c) o[i] = c;
                        }
                        for (uint32_t bits = px >= 4 ? r1 << ((px - 4) * 8) : r1; i < run; i++, bits <<= 8) {
                            uint16_t c = pc[bits >> 24];
                            if (c) o[i] = c;
                        }
                    }
                    x += run;
                }
            }
        }
    }
}
#endif

/* name entry tx of a 64-entry name table row: the table's 32-bit words hold the left tile in the
   high half, so as 16-bit units the pair is swapped */
static inline uint32_t nt_entry(const uint8_t *row, uint32_t tx)
{
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return ((const uint16_t *)__builtin_assume_aligned(row, 4))[tx ^ 1];
#else
    uint32_t nw = rd32(row, (tx & ~1u) * 2);
    return (tx & 1) ? (nw & 0xFFFF) : (nw >> 16);
#endif
}

/* pixels x..xb-1 of one line from one layer: tile row py of tilemap row ty, scrolled by xs.
   direct: the line is still clear here (the bottom pair), so transparent pixels are stored too */
static inline void tg_span(uint16_t *line, int x, int xb, const uint8_t *vram, const uint8_t *ntrow, uint32_t xs, uint32_t py,
                           int fourbit, int direct)
{
    while (x < xb) {
        uint32_t mx = ((uint32_t)x + xs) & 511, px0 = mx & 7;
        int run = 8 - (int)px0;
        if (x + run > xb) run = xb - x;
        uint32_t e = nt_entry(ntrow, mx >> 3), r0, r1 = 0;
        const uint16_t *pc;
        if (fourbit) {
            r0 = *(const uint32_t *)(vram + (((e & 0x3FFF) << 1) | ((e >> 15) & 1)) * 32 + py * 4);
            pc = pal_cache + (e & 0x7FF0);
        } else {
            const uint32_t *t = (const uint32_t *)(vram + (e & 0x3FFF) * 64 + py * 8);
            r0 = t[0]; r1 = t[1];
            pc = pal_cache + (e & 0x7F00);
        }
        uint16_t *o = line + x;
        x += run;
        if (!(r0 | r1) && !pc[0]) continue;   /* an empty tile row (most of the HUD) */
        if (run == 8) {   /* a whole tile row (no scroll within the tile: the usual case) */
            if (fourbit) {
#define TG_PX(i, v) { uint16_t c = pc[v]; if (direct || c) o[i] = c; }
                TG_PX(0, r0 >> 28) TG_PX(1, (r0 >> 24) & 15) TG_PX(2, (r0 >> 20) & 15) TG_PX(3, (r0 >> 16) & 15)
                TG_PX(4, (r0 >> 12) & 15) TG_PX(5, (r0 >> 8) & 15) TG_PX(6, (r0 >> 4) & 15) TG_PX(7, r0 & 15)
            } else {
                TG_PX(0, r0 >> 24) TG_PX(1, (r0 >> 16) & 255) TG_PX(2, (r0 >> 8) & 255) TG_PX(3, r0 & 255)
                TG_PX(4, r1 >> 24) TG_PX(5, (r1 >> 16) & 255) TG_PX(6, (r1 >> 8) & 255) TG_PX(7, r1 & 255)
#undef TG_PX
            }
            continue;
        }
        if (fourbit) {
            uint32_t bits = r0 << (px0 * 4);
            for (int i = 0; i < run; i++, bits <<= 4) {
                uint16_t c = pc[bits >> 28];
                if (direct || c) o[i] = c;
            }
        } else {   /* pixels 0-3 in r0, 4-7 in r1 (32-bit shifts: no 64-bit arithmetic on the SH-4) */
            for (int i = 0; i < run; i++) {
                uint32_t px = px0 + (uint32_t)i;
                uint16_t c = pc[((px < 4 ? r0 : r1) >> (24 - (px & 3) * 8)) & 255];
                if (direct || c) o[i] = c;
            }
        }
    }
}

/* rows y0..y1-1, pixels x0..x1-1 (x0 a multiple of 32) into out (row y0 first, 512 pixels per row).
   The layers' settings are read once; per line, each layer draws only the 32-pixel columns the
   stencil gives it, a run of columns at a time */
void tilegen_compose_cols(uint16_t *out, int above, int y0, int y1, int x0, int x1)
{
    const uint8_t *vram = tilegen_vram();
    uint32_t ctrl = reg(0x20 >> 2);
    int xe = x1 < 496 ? x1 : 496;
    pal_update(vram);
    struct { int layer, fourbit, pair, alt; uint32_t sreg; } L[4];
    int nl = 0;
    for (int pair = 1; pair >= 0; pair--)   /* pairs drawn bottom to top: B/B' (2, 3), then A/A' (0, 1) */
        for (int which = 0; which < 2; which++) {
            int layer = pair * 2 + which;
            uint32_t sreg = reg((0x60 >> 2) + layer);
            if (!(sreg >> 31)) continue;
            if (((ctrl >> (8 + layer)) & 1) != (uint32_t)above) continue;
            L[nl].layer = layer; L[nl].fourbit = (ctrl >> (12 + layer)) & 1; L[nl].pair = pair; L[nl].alt = which; L[nl].sreg = sreg;
            nl++;
        }
    /* the call's columns as stencil bits (bit 15 - c = column c) */
    uint32_t c0 = (uint32_t)x0 >> 5, c1 = ((uint32_t)xe + 31) >> 5;
    uint32_t range = c1 > c0 ? ((0xFFFFu >> c0) & ~(0xFFFFu >> c1)) : 0;
    for (int y = y0; y < y1; y++) {
        uint16_t *line = out + (y - y0) * 512;
        memset(line + x0, 0, (x1 - x0) * 2);
        if (!nl || !range) continue;
        uint32_t mask = rd32(vram, 0xF7000 + y * 4);
        for (int li = 0; li < nl; li++) {
            int layer = L[li].layer;
            uint32_t sreg = L[li].sreg;
            uint32_t pmask = L[li].pair == 0 ? (mask >> 16) : (mask & 0xFFFF);   /* 1 = primary */
            uint32_t cm = (L[li].alt ? ~pmask : pmask) & range;
            if (!cm) continue;
            uint32_t ys = (sreg >> 16) & 0x1FF, xs = sreg & 0x3FF;
            if (sreg & 0x8000) {   /* per-line horizontal scroll from the VRAM table */
                uint32_t w = rd32(vram, 0xF6000 + layer * 0x400 + ((y & 511) >> 1) * 4);   /* by screen line */
                xs = ((y & 1) ? (w & 0xFFFF) : (w >> 16)) & 0x3FF;
            }
            uint32_t ty = ((y + ys) & 511) >> 3, py = (y + ys) & 7;
            const uint8_t *ntrow = vram + 0xF8000 + layer * 0x2000 + ty * 128;
            int direct = L[li].pair == 1;   /* B/B': nothing under it yet, and B and B' never share a column */
            while (cm) {   /* each run of columns, left to right */
                int hi = 31 - __builtin_clz(cm);   /* highest set bit = leftmost column */
                int ca = 15 - hi, cb = ca;
                while (cb < 16 && (cm >> (15 - cb) & 1)) cb++;
                cm &= ~((0xFFFFu >> ca) & ~(0xFFFFu >> cb));
                int xa = ca * 32, xb = cb * 32 < xe ? cb * 32 : xe;
                if (L[li].fourbit) tg_span(line, xa, xb, vram, ntrow, xs, py, 1, direct);
                else tg_span(line, xa, xb, vram, ntrow, xs, py, 0, direct);
            }
        }
    }
}

/* what changed since the last call, as screen areas: per side (0 behind the 3D, 1 in front), per
   8-line row (48; 32-line strips recomposed four times what a changed HUD digit needs), the 32-pixel columns (bit c = pixels 32c..32c+31) to recompose. Everything
   after a change other than name entries and patterns; else the screen positions of the changed
   name entries and of the entries showing a changed pattern, at each layer's current scroll (the
   attract's animated portrait is a third of the screen's width, on one side). Returns 0 if none. */
int tilegen_dirty_cols(uint16_t cols[2][48])
{
    if (g_tilegen_full) {
        g_tilegen_full = 0;
        memset((void *)g_tilegen_cells, 0, sizeof g_tilegen_cells);
        g_tilegen_pat_changed = 0;
        memset((void *)g_tilegen_patdirty, 0, sizeof g_tilegen_patdirty);
        for (int k = 0; k < 48; k++) cols[0][k] = cols[1][k] = 0xFFFF;
        return 1;
    }
    const uint8_t *vram = tilegen_vram();
    uint32_t ctrl = reg(0x20 >> 2);
    if (g_tilegen_pat_changed) {
        /* patterns written (the portrait window animates every frame): the name entries of each
           enabled layer that show one of them */
        static uint32_t snap[1024];
        int any = 0;
        g_tilegen_pat_changed = 0;
        for (int w = 0; w < 1024; w++) {
            snap[w] = g_tilegen_patdirty[w] ? __atomic_exchange_n(&g_tilegen_patdirty[w], 0u, __ATOMIC_ACQUIRE) : 0;
            any |= snap[w] != 0;
        }
        if (any)
            for (int layer = 0; layer < 4; layer++) {
                if (!(reg((0x60 >> 2) + layer) >> 31)) continue;
                int fourbit = (ctrl >> (12 + layer)) & 1;
                for (uint32_t ty = 0; ty < 64; ty++) {
                    uint64_t hits = 0;
                    for (uint32_t tx = 0; tx < 64; tx += 2) {
                        uint32_t nw = rd32(vram, 0xF8000 + layer * 0x2000 + (ty * 64 + tx) * 2);
                        for (int k = 0; k < 2; k++) {
                            uint32_t e = k ? (nw & 0xFFFF) : (nw >> 16), u, n, hit = 0;
                            if (fourbit) { u = (((e & 0x3FFF) << 1) | ((e >> 15) & 1)) & 32767; n = 1; }
                            else { u = ((e & 0x3FFF) * 2) & 32767; n = 2; }
                            for (uint32_t j = 0; j < n; j++, u = (u + 1) & 32767)
                                hit |= snap[u >> 5] >> (u & 31) & 1;
                            if (hit) hits |= 1ull << (tx + k);
                        }
                    }
                    g_tilegen_cells[layer][ty] |= hits;
                }
            }
    }
    int any = 0;
    for (int layer = 0; layer < 4; layer++) {
        volatile uint64_t *cells = g_tilegen_cells[layer];
        uint64_t rows_any = 0;
        static uint64_t c[64];
        for (int ty = 0; ty < 64; ty++) {   /* taken atomically, a 32-bit half at a time (see pal_update) */
            c[ty] = 0;
            if (!cells[ty]) continue;
            volatile uint32_t *h = (volatile uint32_t *)&cells[ty];
            c[ty] = (uint64_t)__atomic_exchange_n(&h[0], 0u, __ATOMIC_ACQUIRE) | (uint64_t)__atomic_exchange_n(&h[1], 0u, __ATOMIC_ACQUIRE) << 32;
            rows_any |= c[ty] != 0;
        }
        if (!rows_any) continue;
        uint32_t sreg = reg((0x60 >> 2) + layer);
        if (!(sreg >> 31)) continue;   /* disabled: not shown */
        int side = (ctrl >> (8 + layer)) & 1;
        uint32_t ys = (sreg >> 16) & 0x1FF, xs = sreg & 0x3FF;
        int perline = (sreg & 0x8000) != 0;   /* per-line scroll: any column */
        for (int st = 0; st < 48; st++) {
            /* the tilemap rows the 8 lines show (two unless the scroll is a multiple of 8) */
            uint32_t a = ((st * 8 + ys) & 511) >> 3;
            uint64_t m = c[a] | c[(a + 1) & 63];
            if (!m) continue;
            uint32_t cm = 0;
            if (perline) cm = 0xFFFF;
            else
                while (m) {
                    int tx = __builtin_ctzll(m);
                    m &= m - 1;
                    uint32_t x = ((uint32_t)tx * 8 - xs) & 511, xl = (x + 7) & 511;   /* the tile's first and last pixel */
                    if (x < 496) cm |= 1u << (x >> 5);
                    if (xl < 496) cm |= 1u << (xl >> 5);
                }
            if (cm) { cols[side][st] |= (uint16_t)cm; any = 1; }
        }
    }
    return any;
}

/* ---- support for drawing the layers as PVR tiles (render.c): the layers one side shows, bottom
   first, when every line uses the same stencil and none of them scrolls per line; -1 otherwise */
int tilegen_simple_side(int above, int layers[2])
{
    const uint8_t *vram = tilegen_vram();
    uint32_t ctrl = reg(0x20 >> 2), m0 = rd32(vram, 0xF7000);
    for (int y = 1; y < 384; y++)
        if (rd32(vram, 0xF7000 + y * 4) != m0) return -1;
    int n = 0;
    for (int pair = 1; pair >= 0; pair--) {   /* B/B' under A/A' */
        uint32_t pmask = pair == 0 ? (m0 >> 16) : (m0 & 0xFFFF);
        int layer;
        if (pmask == 0xFFFF) layer = pair * 2;          /* primary everywhere */
        else if (pmask == 0) layer = pair * 2 + 1;      /* alternate everywhere */
        else return -1;
        uint32_t sreg = reg((0x60 >> 2) + layer);
        if (!(sreg >> 31) || ((ctrl >> (8 + layer)) & 1) != (uint32_t)above) continue;
        if (sreg & 0x8000) return -1;   /* per-line scroll */
        layers[n++] = layer;
    }
    return n;
}
/* nonzero when a side (0 behind the 3D, 1 in front) shows any enabled layer */
int tilegen_side_used(int above)
{
    uint32_t ctrl = reg(0x20 >> 2);
    for (int layer = 0; layer < 4; layer++)
        if ((reg((0x60 >> 2) + layer) >> 31) && ((ctrl >> (8 + layer)) & 1) == (uint32_t)above) return 1;
    return 0;
}
uint32_t tilegen_scroll(int layer) { return reg((0x60 >> 2) + layer); }
int tilegen_fourbit(int layer) { return (reg(0x20 >> 2) >> (12 + layer)) & 1; }
/* the name entry of tile (tx, ty) of a layer */
uint32_t tilegen_entry(int layer, uint32_t tx, uint32_t ty)
{
    uint32_t nw = rd32(tilegen_vram(), 0xF8000 + layer * 0x2000 + (ty * 64 + tx) * 2 - ((tx & 1) * 2));
    return (tx & 1) ? (nw & 0xFFFF) : (nw >> 16);
}
/* the 8x8 pixels of a tile (ARGB1555, 0 = transparent); returns 0 if all are transparent */
int tilegen_tile_pixels(uint32_t e, int fourbit, uint16_t out[64])
{
    const uint8_t *vram = tilegen_vram();
    pal_update(vram);
    uint32_t any = 0;
    for (int py = 0; py < 8; py++) {
        if (fourbit) {
            uint32_t pat = ((e & 0x3FFF) << 1) | ((e >> 15) & 1), row = rd32(vram, pat * 32 + py * 4);
            const uint16_t *pc = pal_cache + (e & 0x7FF0);
            for (int px = 0; px < 8; px++) any |= out[py * 8 + px] = pc[(row >> (28 - px * 4)) & 15];
        } else {
            uint32_t pat = e & 0x3FFF, r0 = rd32(vram, pat * 64 + py * 8), r1 = rd32(vram, pat * 64 + py * 8 + 4);
            const uint16_t *pc = pal_cache + (e & 0x7F00);
            for (int px = 0; px < 8; px++)
                any |= out[py * 8 + px] = pc[((px < 4 ? r0 : r1) >> (24 - (px & 3) * 8)) & 0xFF];
        }
    }
    return any != 0;
}
