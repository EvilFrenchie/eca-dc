/* hand-written: 0xCAF50 writes a tile: 0xCAEB0 turns (x, y, flags) = r3-r5 into the tile address in
   r11, then 0xD0FF0 stores the value in r6 there (it takes r3 = the value and the address in r11:
   register conventions of the kernel, which C drafts could not follow). */
#include "decomp_rt.h"

void tile_write(void)
{
    enum { DFUNC_ = 0xCAF50, DRET_ = 0xCAF52 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    GFRAME(16);
    WR32(sp0_ - 16u, lr);   /* plain subtract: LR at the frame's base */
    c->lr = DRET_;
    tile_address_ppc(c);   /* r11 = the tile address */
    if (g_unwind) { c->lr = lr; return; }
    c->r[3] = c->r[6];
    c->lr = DRET_;
    f_000D0FF0(c);
    c->lr = lr;
}

void DECOMP_BRIDGE(f_000CAF50)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCAF50u);
    tile_write();
}
