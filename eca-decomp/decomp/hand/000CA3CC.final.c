/* hand-written: 0xCA3CC, the distance between (x1,y1,z1) = f1-f3 and (x2,y2,z2) = f4-f6.
   Mirrors the original's arithmetic exactly: dx squared, then dy and dz added with fused
   multiply-adds (each step rounded to single). Ghidra's C reorders the sum and rounds each product
   on its own, which changes the last bit. Leaves f0 and f5-f11 as the original does. */
#include "decomp_rt.h"

double_t_ vec_distance(double_t_ x1, double_t_ y1, double_t_ z1, double_t_ x2, double_t_ y2, double_t_ z2)
{
    enum { DFUNC_ = 0xCA3CC, DRET_ = 0xCA3CE };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    GFRAME(16);
    WR32(sp0_ - 16u, lr);   /* plain subtract, no back chain: LR at the frame's base */
    c->f[11] = z2; c->f[10] = y2; c->f[9] = x2;
    c->f[8] = z1; c->f[7] = y1; c->f[6] = x1;
    c->f[1] = RS(c->f[9] - c->f[6]);
    c->f[5] = RS(c->f[10] - c->f[7]);
    c->f[0] = RS(c->f[11] - c->f[8]);
    c->f[1] = RS(c->f[1] * c->f[1]);
    c->f[1] = RS(FMADD_(c->f[5], c->f[5], c->f[1]));
    c->f[1] = RS(FMADD_(c->f[0], c->f[0], c->f[1]));
    c->lr = DRET_;
    sqrt_keep_ppc(c);   /* square root (native) */
    c->f[5] = c->f[1];
    c->lr = lr;
    return (double_t_)c->f[1];
}

void DECOMP_BRIDGE(f_000CA3CC)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCA3CCu);
    c->f[1] = (fpr_t)vec_distance((double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3], (double_t_)c->f[4], (double_t_)c->f[5], (double_t_)c->f[6]);
}
