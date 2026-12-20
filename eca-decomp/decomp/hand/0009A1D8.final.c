/* hand-written: 0x9A1D8 queues {handler 0x9AB14, tile address, colour, value} at the queue pointer
   0x1E0050, the colour packed from three bytes (r | g << 8 | b << 16). The tile address is 0xCAEB0's
   second result for (0, 0, flags 1), left in r11 (Ghidra took r11 for a fifth argument). */
#include "decomp_rt.h"

void tile_queue_put_colour2(uint32_t r, uint32_t g, uint32_t b, uint32_t value)
{
    enum { DFUNC_ = 0x9A1D8, DRET_ = 0x9A1D8 | 2 };
    cpu_t *c = g_cpu;
    GFRAME(32);   /* the original frame: back chain, r26-r31 saved, LR in the caller's slot */
    WR32(sp0_ - 32u, sp0_);
    for (int k = 26; k <= 31; k++)
        WR32(sp0_ - 32u + 8u + (uint32_t)(k - 26) * 4u, c->r[k]);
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
    WR32(q, 0x9AB14u);
    WR32(q + 4u, c->r[11]);
    WR32(q + 8u, colour);
    WR32(q + 12u, value);
    WR32(TILE_QUEUE_PTR, next);
    c->r[0] = next; c->r[9] = 0x9AB14u;   /* the volatile registers the original leaves */
}

void DECOMP_BRIDGE(f_0009A1D8)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9A1D8u);
    tile_queue_put_colour2((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (uint32_t)c->r[6]);
}
