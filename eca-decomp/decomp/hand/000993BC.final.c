/* hand-written: 0x993BC queues a tile update {0xD0E70, tile address, a, b} at the queue pointer
   0x1E0050. The tile address is 0xCAEB0's second result, left in r11 (Ghidra took r11 for an argument
   read before the call). 0xCAEB0 gets x, y and the flags (r7 here, moved to r5). */
#include "decomp_rt.h"

void tile_queue_put_d0e70(uint32_t x, uint32_t y, uint32_t a, uint32_t b, uint32_t flags)
{
    enum { DFUNC_ = 0x993BC, DRET_ = 0x993BE };
    cpu_t *c = g_cpu;
    GFRAME(32);   /* the original frame: back chain, r26-r31 saved, LR in the caller's slot */
    WR32(sp0_ - 32u, sp0_);
    for (int k = 26; k <= 31; k++)
        WR32(sp0_ - 32u + 8u + (uint32_t)(k - 26) * 4u, c->r[k]);
    WR32(sp0_ + 4u, c->lr);
    uint32_t q = RD32(TILE_QUEUE_PTR);
    c->r[3] = x; c->r[4] = y; c->r[5] = flags; c->r[6] = b; c->r[7] = flags;
    uint32_t lr = c->lr;
    c->lr = DRET_;
    tile_address_ppc(c);   /* the tile address of (x, y) in r11 */
    c->lr = lr;
    if (g_unwind)
        return;
    uint32_t next = RD32(TILE_QUEUE_PTR) + 16u;   /* re-read after the call, as the original */
    WR32(q, 0xD0E70u);
    WR32(q + 4u, c->r[11]);
    WR32(q + 8u, a);
    WR32(q + 12u, b);
    WR32(TILE_QUEUE_PTR, next);
}

void DECOMP_BRIDGE(f_000993BC)(cpu_t *c)
{
    TRACE_ENTER(c, 0x993BCu);
    tile_queue_put_d0e70((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (uint32_t)c->r[6], (uint32_t)c->r[7]);
}
