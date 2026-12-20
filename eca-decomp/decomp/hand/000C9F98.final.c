/* hand-written: 0xC9F98, a matrix-library routine on the current matrix held in f20-f31
   (C cannot express that state, so the draft was empty): f29..f31 += f20..f22 * f1 (row 3 += row 0 * s) */
#include "decomp_rt.h"

void mtx_translate_x(void)
{
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    GFRAME(16);
    WR32(sp0_ - 16u, lr);   /* the original's frame: plain subtract, LR at the base */
    c->f[29] = RS(FMADD_(c->f[20], c->f[1], c->f[29]));
    c->f[30] = RS(FMADD_(c->f[21], c->f[1], c->f[30]));
    c->f[31] = RS(FMADD_(c->f[22], c->f[1], c->f[31]));
}

void DECOMP_BRIDGE(f_000C9F98)(cpu_t *c)
{
    TRACE_ENTER(c, 0xC9F98u);
    mtx_translate_x();
}
