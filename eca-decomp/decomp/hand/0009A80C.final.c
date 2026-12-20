/* hand-written: 0x9A80C uploads tile set n (table at r13 - 0x7FBC, 8 bytes per set) to the TileGen,
   starting at tile index t. A set is {u16 kind, u16 count, groups...}; each group is {u16 n,
   n palette entries (queued for 0xF1100000 through 0x9A948), u16 words / 16 (kind 0x100) or / 8
   (kind 0x10), the pattern words, written byte-reversed to 0xF1000000 + 64 * tile}.
   kind 0x100: groups of 128 tiles from t rounded up to 256; kind 0x10: groups of 16 tiles from t.
   Returns n in r3, the first tile in r4 and the next free tile in r5 (callers 0x9A648 and 0x9A54C
   take r4 and r5: Ghidra kept r3 only). Its frame keeps LR, r16 and r17. */
#include "decomp_rt.h"

uint32_t tileset_upload(uint32_t set, uint32_t tile, uint32_t pal)
{
    enum { DFUNC_ = 0x9A80C, DRET_ = 0x9A80C | 2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    c->r[1] -= 16u;
    uint32_t sp = c->r[1];
    WR32(sp, lr);
    WR32(sp + 4u, c->r[16]);
    WR32(sp + 8u, c->r[17]);
    uint32_t first = c->r[17], t = set << 3;
    uint32_t p = RD32(RD32(c->r[13] - 0x7FBCu) + (set << 3));
#ifdef ECA_TSLOG   /* diagnostics: tile set uploads (set, first tile, source, Real3D frame, interrupts delivered) */
    { extern uint32_t g_r3d_frames, g_irq_delivered; extern void rt_diag(const char *fmt, ...);
      rt_diag("TSU set %u tile %u src %08X kind %X groups %u f %u irq %u\n", set, tile, p, RD16(p), RD16(p + 2u), g_r3d_frames, g_irq_delivered); }
#endif
    uint32_t kind = RD16(p), groups = RD16(p + 2u);
    if (kind == 0x100u || kind == 0x10u) {
        first = t = kind == 0x100u ? (((tile - 1u) >> 8) + 1u) << 8 : tile;
        uint32_t last = c->r[6];
        do {
            uint32_t n, words;
            if (kind == 0x100u) {   /* lhzu r5, 4(r3) */
                p += 4u;
                n = RD16(p);
                c->r[4] = (((t << 2) & 0xFC00u) + 0xF1100000u) | ((t << 9) & 0x10000u);
            } else {                /* addi r3, r3, 2 */
                p += 2u;
                n = 16u;
                c->r[4] = ((t << 2) & 0x1FFC0u) + 0xF1100000u;
            }
            /* the registers the original keeps live across the call */
            c->r[3] = p; c->r[5] = n; c->r[6] = pal;
            c->r[16] = set; c->r[17] = first; c->r[7] = pal; c->r[8] = groups; c->r[9] = t;
            c->lr = DRET_;
            copy_queue_push_ppc(c);   /* queue the palette entries: returns p + 2n */
            if (g_unwind)
                return c->r[3];
            p = c->r[3];
            if (kind == 0x100u) {
                p += (n << 1) & 2u;           /* n odd: realign */
                words = RD16(p + 2u) << 4;    /* lhz r5, 2(r3) */
            } else {
                p += 2u;                      /* lhzu r5, 2(r3) */
                words = RD16(p) << 3;
            }
            uint32_t dst = ((t << 6) & 0xFFFC0u) + 0xF1000000u;
            do {                              /* lwzu r6, 4(r3); stwbrx; bdnz */
                p += 4u;
                last = RD32(p);
                WR32(dst, BSWAP32(last));
                dst += 4u;
            } while (--words);
            c->r[4] = dst;
            t += kind == 0x100u ? 128u : 16u;
        } while (--groups);
        if (kind == 0x100u)
            t = (((t - 1u) >> 8) + 1u) << 8;
        c->r[6] = last;
        c->r[7] = pal;
        c->r[8] = 0;
        c->ctr = 0;
    }
    c->r[4] = first;
    c->r[5] = t;
    c->r[9] = t;
    c->r[17] = RD32(sp + 8u);
    c->r[16] = RD32(sp + 4u);
    c->r[0] = RD32(sp);
    c->lr = c->r[0];
    c->r[1] = sp + 16u;
    return set;
}

void DECOMP_BRIDGE(f_0009A80C)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9A80Cu);
    c->r[3] = tileset_upload((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5]);
}
