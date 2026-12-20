/* hand-written: 0xCA798, a matrix-library routine on the current matrix held in f20-f31
   (C cannot express that state, so the draft was empty): f29..f31 = f1..f3 (set row 3, the translation) */
#include "decomp_rt.h"

void mtx_set_row3(void)
{
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    GFRAME(16);
    WR32(sp0_ - 16u, lr);   /* the original's frame: plain subtract, LR at the base */
    c->f[29] = c->f[1];
    c->f[30] = c->f[2];
    c->f[31] = c->f[3];
}

void DECOMP_BRIDGE(f_000CA798)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCA798u);
    mtx_set_row3();
}
