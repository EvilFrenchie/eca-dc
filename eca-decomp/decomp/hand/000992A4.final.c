/* hand-written: 0x992A4 queues a tile update: an entry {handler, tile address, n, attribute} at the
   queue pointer 0x1E0050. The tile address is 0xCAEB0's second result, left in r11 (Ghidra took r11
   for a fifth argument, read before the call: the decompiled version queued a stale address).
   The handler is 0xD0CB8 for n < 0x399, else 0x99238; the attribute comes from the table at 0x1E0640. */
#include "decomp_rt.h"

void tile_queue_put(uint32_t x, uint32_t y, uint32_t flags, int32_t n)
{
    enum { DFUNC_ = 0x992A4, DRET_ = 0x992A6 };
    cpu_t *c = g_cpu;
    GFRAME(16);   /* the original frame: back chain, r30/r31 saved, LR in the caller's slot */
    WR32(sp0_ - 16u, sp0_);
    WR32(sp0_ - 16u + 8u, c->r[30]);
    WR32(sp0_ - 16u + 12u, c->r[31]);
    WR32(sp0_ + 4u, c->lr);
    uint32_t q = RD32(TILE_QUEUE_PTR);
    if (__builtin_expect((uint32_t)n >= 0x10000u, 0)) {   /* no such tile: a bad game state */
        extern void rt_diag(const char *fmt, ...); static int nd;
        if (nd++ < 20)
            rt_diag("tile_queue_put: n %08X x %08X y %08X flags %08X from lr %08X; r13 %08X r1 %08X r30 %08X r31 %08X where %08X\n",
                    (uint32_t)n, x, y, flags, c->lr, c->r[13], c->r[1], c->r[30], c->r[31], g_where);
    }
    c->r[3] = x; c->r[4] = y; c->r[5] = flags; c->r[6] = (uint32_t)n;
    uint32_t lr = c->lr;
    c->lr = DRET_;
    tile_address_ppc(c);   /* the tile address of (x, y) in r11 */
    c->lr = lr;
    if (g_unwind)
        return;
    uint32_t tile = c->r[11];
    WR32(q, n < 0x399 ? 0xD0CB8u : 0x99238u);
    WR32(q + 4u, tile);
    WR32(q + 8u, (uint32_t)n);
    WR32(TILE_QUEUE_PTR, q + 16u);
    WR32(q + 12u, RD16(0x1E0640u + (uint32_t)n * 2u));
}

void DECOMP_BRIDGE(f_000992A4)(cpu_t *c)
{
    TRACE_ENTER(c, 0x992A4u);
    tile_queue_put((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (int32_t)c->r[6]);
}
