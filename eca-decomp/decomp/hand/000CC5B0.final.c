/* hand-written: 0xCC5B0 rotates the 2-D vector (x, y) = (f1, f2) by the angle in r3 (0x10000 a
   turn): x' = x cos - y sin, y' = x sin + y cos, returned in f1 and f2 (Ghidra saw only f1). It keeps
   LR in r7 across the sine/cosine call 0xCBD28 (native: f1 = sin, f2 = cos) and leaves x, y in f3, f4
   and x cos in f5, as the original. The two sums are fused (fmadds / fnmsubs). */
#include "decomp_rt.h"

double_t_ vec2_rotate(double_t_ x, double_t_ y, uint32_t angle)
{
    enum { DFUNC_ = 0xCC5B0, DRET_ = 0xCC5B2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    c->f[3] = x; c->f[4] = y;
    c->r[7] = lr;
    c->r[3] = angle;
    c->lr = DRET_;
    sin_cos16_ppc(c);   /* f1 = sin, f2 = cos */
    c->lr = lr;
    fpr_t s = c->f[1], co = c->f[2];
    c->f[5] = RS(c->f[3] * co);
    c->f[2] = RS(c->f[4] * co);
    c->f[2] = RS(FMADD_(c->f[3], s, c->f[2]));          /* y' (fmadds) */
    c->f[1] = RS(-FMADD_(c->f[4], s, -c->f[5]));   /* x' (fnmsubs) */
    return (double_t_)c->f[1];
}

void DECOMP_BRIDGE(f_000CC5B0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCC5B0u);
    c->f[1] = (fpr_t)vec2_rotate((double_t_)c->f[1], (double_t_)c->f[2], (uint32_t)c->r[3]);   /* f2 set inside */
}
