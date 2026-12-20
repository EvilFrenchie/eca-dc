/* hand-written: 0x9A148 queues {0x9AAE0, tile address, colour} at the queue pointer 0x1E0050, the
   colour packed from three bytes (r | g << 8 | b << 16). The tile address is 0xCAEB0's second result
   for (0, 0, flags 1), left in r11 (Ghidra took r11 for an argument read before the call). */
#include "decomp_rt.h"

void tile_queue_put_colour(uint32_t r, uint32_t g, uint32_t b)
{
    enum { DFUNC_ = 0x9A148, DRET_ = 0x9A14A };
    cpu_t *c = g_cpu;
    GFRAME(32);   /* the original frame: back chain, r27-r31 saved, LR in the caller's slot */
    WR32(sp0_ - 32u, sp0_);
    for (int k = 27; k <= 31; k++)
        WR32(sp0_ - 32u + 12u + (uint32_t)(k - 27) * 4u, c->r[k]);
    WR32(sp0_ + 4u, c->lr);
    uint32_t q = RD32(TILE_QUEUE_PTR);
    uint32_t colour = ((b & 0xFFu) << 16) | ((g & 0xFFu) << 8) | (r & 0xFFu);
    c->r[3] = 0; c->r[4] = 0; c->r[5] = 1;
    uint32_t lr = c->lr;
    c->lr = DRET_;
    tile_address_ppc(c);   /* the tile address in r11 */
    c->lr = lr;
    if (g_unwind)
        return;
    uint32_t next = RD32(TILE_QUEUE_PTR) + 16u;   /* re-read after the call, as the original */
    WR32(q, 0x9AAE0u);
    WR32(q + 4u, c->r[11]);
    WR32(q + 8u, colour);
    WR32(TILE_QUEUE_PTR, next);
}

void DECOMP_BRIDGE(f_0009A148)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9A148u);
    tile_queue_put_colour((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5]);
}
