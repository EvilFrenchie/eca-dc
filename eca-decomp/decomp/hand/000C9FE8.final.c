/* hand-written: 0xC9FE8, a matrix-library routine on the current matrix held in f20-f31
   (C cannot express that state, so the draft was empty): f29..f31 += f26..f28 * f1 (row 3 += row 2 * s) */
#include "decomp_rt.h"

void mtx_translate_z(void)
{
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    GFRAME(16);
    WR32(sp0_ - 16u, lr);   /* the original's frame: plain subtract, LR at the base */
    c->f[29] = RS(FMADD_(c->f[26], c->f[1], c->f[29]));
    c->f[30] = RS(FMADD_(c->f[27], c->f[1], c->f[30]));
    c->f[31] = RS(FMADD_(c->f[28], c->f[1], c->f[31]));
}

void DECOMP_BRIDGE(f_000C9FE8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xC9FE8u);
    mtx_translate_z();
}
