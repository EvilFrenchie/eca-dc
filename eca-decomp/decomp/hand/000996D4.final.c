/* hand-written: 0x996D4 queues a tile update {0x99444, tile address, a} at the queue pointer
   0x1E0050 when both counts are nonzero, with four bytes (b, c, n1, n2) stored in the entry's last
   word first. The tile address is 0xCAEB0's second result, left in r11 (Ghidra took r11 for an
   argument read before the call). */
#include "decomp_rt.h"

void tile_queue_put_99444(uint32_t x, uint32_t y, uint32_t flags, uint32_t a, uint32_t b, uint32_t cc, uint32_t n1, uint32_t n2)
{
    enum { DFUNC_ = 0x996D4, DRET_ = 0x996D6 };
    cpu_t *c = g_cpu;
    GFRAME(32);   /* the original frame: back chain, r28-r31 saved, LR in the caller's slot */
    WR32(sp0_ - 32u, sp0_);
    for (int k = 28; k <= 31; k++)
        WR32(sp0_ - 32u + 16u + (uint32_t)(k - 28) * 4u, c->r[k]);
    WR32(sp0_ + 4u, c->lr);
    uint32_t q = RD32(TILE_QUEUE_PTR);
    if (n1 == 0 || n2 == 0)
        return;
    WR8(q + 13u, (uint8_t)cc);
    WR8(q + 12u, (uint8_t)b);
    WR8(q + 14u, (uint8_t)n1);
    WR8(q + 15u, (uint8_t)n2);
    c->r[3] = x; c->r[4] = y; c->r[5] = flags;
    uint32_t lr = c->lr;
    c->lr = DRET_;
    tile_address_ppc(c);   /* the tile address of (x, y) in r11 */
    c->lr = lr;
    if (g_unwind)
        return;
    WR32(q, 0x99444u);
    WR32(q + 4u, c->r[11]);
    WR32(q + 8u, a);
    WR32(TILE_QUEUE_PTR, q + 16u);
}

void DECOMP_BRIDGE(f_000996D4)(cpu_t *c)
{
    TRACE_ENTER(c, 0x996D4u);
    tile_queue_put_99444((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (uint32_t)c->r[6],
               (uint32_t)c->r[7], (uint32_t)c->r[8], (uint32_t)c->r[9], (uint32_t)c->r[10]);
}
