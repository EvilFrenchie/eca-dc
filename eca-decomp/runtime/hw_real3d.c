/* Real3D (Model 3 Step 2.x graphics) as the game sees it over the bus: status/ping-pong register
 * (84000000), frame trigger (88000000), culling RAM low (8C000000, 4 MB) and high (8E000000, 1 MB),
 * texture port (90000000) and FIFO (94000000), polygon RAM (98000000, 4 MB), configuration
 * (9C000000), and the DMA engine (C2000000). Bus words are byte-reversed relative to the Real3D,
 * so memories store bswap(bus value), the Real3D's own word order (as Supermodel keeps them). */
#include <stdlib.h>
#include <string.h>
#include "hw.h"
#include "rt.h"

/* sparse memories: 64 KB pages allocated on first write (the attract loop uses ~2.2 MB of 9) */
static uint32_t *lo_pages[64], *hi_pages[16], *poly_pages[64];
volatile uint32_t g_r3d_hi_dirty = 0xFFFF;   /* high culling RAM pages written since the renderer's last snapshot */
uint32_t g_tex_data_bytes;
void r3d_mem_stats(uint32_t *lo, uint32_t *hi, uint32_t *poly)
{
    *lo = *hi = *poly = 0;
    for (int k = 0; k < 64; k++) { *lo += lo_pages[k] != 0; *poly += poly_pages[k] != 0; }
    for (int k = 0; k < 16; k++) *hi += hi_pages[k] != 0;
}
#ifdef ECA_PAGED
extern uint8_t g_zero_page[];   /* rt.c: an all-zero 64 KB page, never written (saves 64 KB) */
#define zero_page ((const uint32_t *)g_zero_page)
#else
static const uint32_t zero_page[16384];
#endif
uint32_t g_r3d_frames;          /* frame triggers seen */
static uint32_t config[4];
static int ping_pong;
static uint32_t dma_src, dma_dst, dma_len, dma_data;
static uint8_t dma_status, dma_config;
static uint32_t *tex_fifo;
static uint32_t tex_fifo_n;
static uint32_t tport[2], tport_n;

/* texture uploads: the latest upload covering each 32x32 cell of the two 2048x1024 sheets */
r3d_tex_upload_t g_tex_uploads[R3D_MAX_UPLOADS];
static uint16_t tex_cell[2][32][64];   /* upload index + 1 */
static uint16_t tex_refs[R3D_MAX_UPLOADS];   /* cells pointing at each record */
static uint32_t tex_next;
uint32_t g_tex_live_reuse;   /* records reused while cells still pointed at them (none expected) */
uint32_t g_tex_ring_live;    /* uploads where the next record in ring order was still in use */
uint32_t g_tex_generation;   /* bumped on every upload (renderer cache invalidation) */

const r3d_tex_upload_t *r3d_tex_lookup(uint32_t page, uint32_t x, uint32_t y)
{
    uint16_t k = tex_cell[page & 1][(y >> 5) & 31][(x >> 5) & 63];
    return k ? &g_tex_uploads[k - 1] : 0;
}

/* the copies' memory (the platform may lend memory when the heap is full: dc_main.c) */
__attribute__((weak)) void *rt_tex_alloc(size_t n) { return malloc(n); }
__attribute__((weak)) void rt_tex_free(void *p) { free(p); }
static void tex_record(uint32_t header, int from_vrom, uint32_t vrom_word, const uint32_t *words, uint32_t nwords,
                       int rom_swap)
{
    uint32_t type = header >> 24;
    if (type > 1 && type != 0)   /* mipmap-only and gamma uploads: level 0 is what polygons use */
        return;
    /* a record is reused only once no cell points at it: a plain ring reused records that cells
       still used after 2048 uploads, and those cells then read another upload's texels (stage 1's
       intro: rainbow buildings, a sign drawn on the road) */
    uint32_t idx = tex_next;
    if (tex_refs[idx]) g_tex_ring_live++;
    for (uint32_t n = 0; n < R3D_MAX_UPLOADS && tex_refs[idx]; n++) idx = (idx + 1) % R3D_MAX_UPLOADS;
    if (tex_refs[idx]) {   /* every record in use (4096 cells, 2048 records): forget this one's cells */
        g_tex_live_reuse++;
        for (int pg = 0; pg < 2; pg++)
            for (int cy = 0; cy < 32; cy++)
                for (int cx = 0; cx < 64; cx++)
                    if (tex_cell[pg][cy][cx] == idx + 1) tex_cell[pg][cy][cx] = 0;
        tex_refs[idx] = 0;
    }
    r3d_tex_upload_t *u = &g_tex_uploads[idx];
    tex_next = (idx + 1) % R3D_MAX_UPLOADS;
    {   /* (the renderer's r3d_tex_reclaim may free it at the same time: whoever takes the pointer frees it) */
        uint32_t *d = __atomic_exchange_n(&u->data, (uint32_t *)0, __ATOMIC_SEQ_CST);
        if (d) { rt_tex_free(d); g_tex_data_bytes -= u->data_bytes; }
    }
    u->data_bytes = from_vrom ? 0 : nwords * 4;
    u->header = header;
    u->x = 32 * (header & 0x3F);
    u->y = 32 * ((header >> 7) & 0x1F);
    u->page = (header >> 20) & 1;
    u->w = 32 << ((header >> 14) & 7);
    u->h = 32 << ((header >> 17) & 7);
    u->sixteen = (header >> 23) & 1;
    u->vrom = from_vrom ? vrom_word : 0;
    u->from_vrom = from_vrom;
    u->rom_swap = rom_swap;
    u->gen = ++g_tex_generation;
    u->last_used = g_r3d_frames;
    if (u->gen <= 60)
        rt_log("tex upload #%u: page %u at (%u,%u) %ux%u %s-bit type %u from %s %06X\n", u->gen, u->page, u->x, u->y,
               u->w, u->h, u->sixteen ? "16" : "8", type, from_vrom ? "VROM" : "FIFO", from_vrom ? vrom_word : nwords);
    if (from_vrom == 0) {
        u->data = rt_tex_alloc(nwords * 4);
        if (u->data) { memcpy(u->data, words, nwords * 4); g_tex_data_bytes += nwords * 4; }
        else u->data_bytes = 0;   /* (the heap is full: the texture has no data) */
    }
    for (uint32_t cy = u->y >> 5; cy < ((u->y + u->h) >> 5) && cy < 32; cy++)
        for (uint32_t cx = u->x >> 5; cx < ((u->x + u->w) >> 5) && cx < 64; cx++)
        {
            uint16_t o = tex_cell[u->page][cy][cx];
            if (o) tex_refs[o - 1]--;
            tex_cell[u->page][cy][cx] = (uint16_t)(idx + 1);
            tex_refs[idx]++;
        }
}

uint32_t g_tex_reclaimed;
uint32_t r3d_tex_reclaim(uint32_t min_age, uint32_t want)
{
    uint32_t freed = 0;
    while (freed < want) {
        r3d_tex_upload_t *best = 0;   /* the copy looked up longest ago */
        for (int k = 0; k < R3D_MAX_UPLOADS; k++) {
            r3d_tex_upload_t *u = &g_tex_uploads[k];
            if (u->from_vrom || !u->data || g_r3d_frames - u->last_used < min_age) continue;
            if (!best || g_r3d_frames - u->last_used > g_r3d_frames - best->last_used) best = u;
        }
        if (!best) break;
        const uint32_t bytes = best->data_bytes;
        uint32_t *d = __atomic_exchange_n(&best->data, (uint32_t *)0, __ATOMIC_SEQ_CST);
        if (!d) continue;
        rt_tex_free(d);
        g_tex_data_bytes -= bytes;
        freed += bytes;
        g_tex_reclaimed++;
    }
    return freed;
}

/* FIFO data the DMA engine reads from the banked CROM is not copied (a stage's briefing streams
   2.3 MB of textures this way): its words are left out of the FIFO and the upload records where
   they are in the ROM, for the renderer to read through its disc cache */
#define FIFO_SPANS 8
static struct { uint32_t at, n, word, swap; } fifo_span[FIFO_SPANS];
static uint32_t fifo_nspans;
uint32_t g_tex_rom_uploads;

static void tex_flush_fifo(void)
{
    for (uint32_t i = 0; i + 2 < tex_fifo_n;) {
        uint32_t size = (2 + tex_fifo[i] / 2) / 4;
        if (size == 0) break;
        uint32_t n = size > 2 ? size - 2 : 0, s;
        for (s = 0; s < fifo_nspans && fifo_span[s].at != i + 2; s++) {}
        if (s < fifo_nspans && fifo_span[s].n >= n) {
            tex_record(tex_fifo[i + 1], 2, fifo_span[s].word, 0, 0, (int)fifo_span[s].swap);
            g_tex_rom_uploads++;
        } else {
            tex_record(tex_fifo[i + 1], 0, 0, &tex_fifo[i + 2], n, 0);
        }
        i += size;
    }
    tex_fifo_n = 0;
    fifo_nspans = 0;
}
#define TEX_FIFO_MAX (1u << 16)   /* words; texture uploads are decoded later */

void r3d_init(void)
{
    tex_fifo = calloc(TEX_FIFO_MAX, 4);
}

void r3d_flip_ping_pong(void) { ping_pong = !ping_pong; }

static uint32_t read_register(unsigned reg)
{
    if (reg == 0)
        return 0xFDFFFFFFu | (ping_pong ? 0x02000000u : 0);
    return 0xFFFFFFFFu;
}

static uint32_t **region_pages(int region, uint32_t *npages)
{
    switch (region) {
    case 0: *npages = 64; return lo_pages;
    case 1: *npages = 16; return hi_pages;
    default: *npages = 64; return poly_pages;
    }
}
/* word i (word index) of region 0 = culling low, 1 = culling high, 2 = polygon RAM */
uint32_t r3d_word(int region, uint32_t i)
{
    uint32_t n;
    uint32_t **pages = region_pages(region, &n);
    uint32_t p = i >> 14;
    if (p >= n || !pages[p]) return 0;
    return pages[p][i & 16383];
}
const uint32_t *r3d_page(int region, uint32_t page)
{
    uint32_t n;
    uint32_t **pages = region_pages(region, &n);
    return (page < n && pages[page]) ? pages[page] : zero_page;
}
static void r3d_put(int region, uint32_t i, uint32_t v)
{
    uint32_t n;
    uint32_t **pages = region_pages(region, &n);
    uint32_t p = i >> 14;
    if (p >= n) return;
    if (region == 1) g_r3d_hi_dirty |= 1u << p;
    if (!pages[p]) {
        if (!v) return;
        pages[p] = rt_alloc_page();
        memset(pages[p], 0, 65536);
    }
    pages[p][i & 16383] = v;
}

/* fast path for the game's word stores into allocated culling/polygon RAM pages (most Real3D
   traffic); returns 0 when the full path must handle it */
int r3d_fast_w32(uint32_t a, uint32_t v)
{
    uint32_t **pg, i, n;
    switch (a >> 24) {
    case 0x8E: pg = hi_pages; i = (a & 0xFFFFF) >> 2; n = 16; break;
    case 0x98: pg = poly_pages; i = (a & 0x3FFFFF) >> 2; n = 64; break;
    case 0x8C: pg = lo_pages; i = (a & 0x3FFFFF) >> 2; n = 64; break;
    default: return 0;
    }
    uint32_t p = i >> 14;
    if (p >= n || !pg[p]) return 0;
    if (pg == hi_pages) g_r3d_hi_dirty |= 1u << p;
    pg[p][i & 16383] = __builtin_bswap32(v);
    return 1;
}

/* r3d_fast_w32 for a run of n words in one allocated page: where they go (stored words are the bus
   value byte-swapped), or 0 */
uint32_t *r3d_fast_run(uint32_t a, uint32_t n)
{
    uint32_t **pg, i, np;
    switch (a >> 24) {
    case 0x8E: pg = hi_pages; i = (a & 0xFFFFF) >> 2; np = 16; break;
    case 0x98: pg = poly_pages; i = (a & 0x3FFFFF) >> 2; np = 64; break;
    case 0x8C: pg = lo_pages; i = (a & 0x3FFFFF) >> 2; np = 64; break;
    default: return 0;
    }
    uint32_t p = i >> 14;
    if ((a & 3) || p >= np || !pg[p] || ((i + n - 1) >> 14) != p) return 0;
    if (pg == hi_pages) g_r3d_hi_dirty |= 1u << p;
    return pg[p] + (i & 16383);
}

/* plain memory write in Real3D order; a = bus address, v = Real3D word */
static void r3d_store(uint32_t a, uint32_t v)
{
    switch (a >> 24) {
    case 0x8C: r3d_put(0, (a & 0x3FFFFF) >> 2, v); break;
    case 0x8E: r3d_put(1, (a & 0xFFFFF) >> 2, v); break;
    case 0x98: r3d_put(2, (a & 0x3FFFFF) >> 2, v); break;
    case 0x94: if (tex_fifo_n < TEX_FIFO_MAX) tex_fifo[tex_fifo_n++] = v; break;
    case 0x90:   /* texture port (Step 2.x): VROM word address, header, then any write uploads */
        if (tport_n == 2) {
            tex_record(tport[1], tport[0] >= 0x100000, tport[0], 0, 0, 0);
            tport_n = 0;
        } else {
            tport[tport_n++] = v;
        }
        break;
    case 0x9C: config[(a >> 2) & 3] = v; break;
    case 0x88: tex_flush_fifo(); g_r3d_frames++; r3d_frame_trigger(); break;
    default: break;
    }
}

static void dma_copy(void)
{
    /* fast path: RAM -> culling / polygon RAM, region decoded once. On the bus the CPU word w
       arrives byte-reversed when config bit 7 is set; the Real3D then stores the bus value
       byte-swapped, so the stored word is w (bit 7 set) or bswap(w) (clear). */
    uint32_t t = dma_dst >> 24;
    int region = t == 0x8C ? 0 : t == 0x8E ? 1 : t == 0x98 ? 2 : -1;
    if (region >= 0 && dma_src + dma_len * 4 <= 0x800000u && !(dma_src & 3)) {
        /* runs within one RAM page and one Real3D page, copied directly */
        uint32_t mask = region == 1 ? 0xFFFFF : 0x3FFFFF, np;
        uint32_t **pages = region_pages(region, &np);
        int swap = !(dma_config & 0x80);
        while (dma_len) {
            uint32_t idx = (dma_dst & mask) >> 2, p = idx >> 14;
            uint32_t n = dma_len, room = (0x10000u - (dma_src & 0xFFFFu)) >> 2;
            if (n > room) n = room;
            room = 16384 - (idx & 16383);
            if (n > room) n = room;
            const uint32_t *s = (const uint32_t *)RAM_RPTR(dma_src);
            if (p < np) {
                if (!pages[p]) {   /* allocated only when something non-zero arrives */
                    uint32_t any = 0;
                    for (uint32_t k = 0; k < n; k++) any |= s[k];
                    if (any) { pages[p] = rt_alloc_page(); memset(pages[p], 0, 65536); }
                }
                if (pages[p]) {
                    uint32_t *d = pages[p] + (idx & 16383);
                    if (swap) {   /* unrolled: the loop overhead was a third of each word */
                        uint32_t k = 0;
                        for (; k + 4 <= n; k += 4) {
                            uint32_t a0 = s[k], a1 = s[k + 1], a2 = s[k + 2], a3 = s[k + 3];
                            d[k] = __builtin_bswap32(a0); d[k + 1] = __builtin_bswap32(a1);
                            d[k + 2] = __builtin_bswap32(a2); d[k + 3] = __builtin_bswap32(a3);
                        }
                        for (; k < n; k++) d[k] = __builtin_bswap32(s[k]);
                    } else
                        memcpy(d, s, n * 4);
                    if (region == 1) g_r3d_hi_dirty |= 1u << p;
                }
            }
            dma_src += 4 * n;
            dma_dst += 4 * n;
            dma_len -= n;
        }
        return;
    }
    if (t == 0x94 && dma_len && !(dma_src & 3) && fifo_nspans < FIFO_SPANS && tex_fifo_n + dma_len <= TEX_FIFO_MAX) {
        /* banked CROM -> texture FIFO: recorded, not copied (each stored word is the ROM word,
           byte-swapped unless config bit 7 is set: the bus value is swapped once more) */
        uint32_t o = rt_banked_offset(dma_src);
        if (o != 0xFFFFFFFFu && rt_banked_offset(dma_src + (dma_len - 1) * 4) == o + (dma_len - 1) * 4) {
            fifo_span[fifo_nspans].at = tex_fifo_n;
            fifo_span[fifo_nspans].n = dma_len;
            fifo_span[fifo_nspans].word = o >> 2;
            fifo_span[fifo_nspans].swap = !(dma_config & 0x80);
            fifo_nspans++;
            tex_fifo_n += dma_len;
            dma_src += 4 * dma_len;
            dma_dst += 4 * dma_len;
            dma_len = 0;
            return;
        }
    }
    for (uint32_t i = 0; i < dma_len; i++, dma_src += 4, dma_dst += 4) {
        uint32_t w = mem_r32(dma_src);
        if (dma_config & 0x80)
            w = __builtin_bswap32(w);
        mem_w32(dma_dst, w);   /* goes through the bus, as the hardware does */
    }
    dma_len = 0;
}

/* a RAM -> polygon RAM transfer as the DMA makes it (same word order for the current config),
   without touching the DMA registers, status or interrupt: the late character mesh uploads of
   decomp/hand/0006BD58.final.c */
void r3d_poly_store(uint32_t idx, uint32_t src, uint32_t n)
{
    const uint32_t s0 = dma_src, d0 = dma_dst, l0 = dma_len;
    dma_src = src; dma_dst = 0x98000000u + idx * 4; dma_len = n;
    dma_copy();
    dma_src = s0; dma_dst = d0; dma_len = l0;
}

int r3d_handles(uint32_t a)
{
    uint32_t t = a >> 24;
    return t == 0x84 || t == 0x88 || t == 0x8C || t == 0x8E || t == 0x90 || t == 0x94 || t == 0x98 ||
           t == 0x9C || (a & 0xFFFFFF00u) == 0xC2000000u;
}

uint32_t r3d_read(uint32_t a, int size)
{
    if ((a & 0xFFFFFF00u) == 0xC2000000u) {
        unsigned reg = a & 0xFF;
        if (size == 1) {
            if (reg == 0x0C) return dma_status;
            if (reg == 0x0E) return dma_config;
            return 0;
        }
        return __builtin_bswap32(reg == 0x14 ? dma_data : 0);
    }
    switch (a >> 24) {
    case 0x84: return __builtin_bswap32(read_register((a & 0x3F) >> 2 << 2));
    case 0x8C: return __builtin_bswap32(r3d_word(0, (a & 0x3FFFFF) >> 2));
    case 0x8E: return __builtin_bswap32(r3d_word(1, (a & 0xFFFFF) >> 2));
    case 0x98: return __builtin_bswap32(r3d_word(2, (a & 0x3FFFFF) >> 2));
    default: return 0xFFFFFFFFu;
    }
}

void r3d_write(uint32_t a, uint32_t v, int size)
{
    if ((a & 0xFFFFFF00u) == 0xC2000000u) {
        unsigned reg = a & 0xFF;
        if (size == 1) {
            if (reg == 0x0D && (v & 1)) { dma_status &= ~1; rt_nmi(0); }
            else if (reg == 0x0E) dma_config = (uint8_t)v;
            return;
        }
        uint32_t d = __builtin_bswap32(v);
        switch (reg) {
        case 0x00: dma_src = d; break;
        case 0x04: dma_dst = d; break;
        case 0x08:
            dma_len = d;
            dma_copy();
            if (dma_config & 1) { dma_status |= 1; rt_nmi(1); }
            break;
        case 0x10:
            if (d & 0x20000000) dma_data = 0x16C311DBu;   /* DMA ID: games expect the Step 1.x value */
            else if (d & 0x80000000) dma_data = read_register(d & 0x3F);
            break;
        case 0x14: dma_data = 0xFFFFFFFFu; break;
        default: break;
        }
        return;
    }
    if (size == 4)
        r3d_store(a, __builtin_bswap32(v));
}
