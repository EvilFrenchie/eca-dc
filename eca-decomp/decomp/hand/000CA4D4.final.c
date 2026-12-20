/* hand-written: 0xCA4D4 rotates (x, y) = (f1, f2) by the angle in r5 (0xCC5B0) and stores the
   result through r3 and r4. Ghidra saw only 0xCC5B0's first result and stored the unchanged y. The
   original pushes two 16-byte frames (LR, then r3 / r4) and reloads r3, r4 from them. */
#include "decomp_rt.h"

void vec2_rotate_to(uint32_t px, uint32_t py, uint32_t angle, double_t_ x, double_t_ y)
{
    enum { DFUNC_ = 0xCA4D4, DRET_ = 0xCA4D6 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    GFRAME(32);
    WR32(sp0_ - 16u, lr);   /* plain subtracts, no back chain */
    WR32(sp0_ - 32u, px);
    WR32(sp0_ - 32u + 4u, py);
    c->f[1] = x; c->f[2] = y;
    c->r[3] = angle;
    c->lr = DRET_;
    vec2_rotate_ppc(c);   /* (f1, f2) rotated */
    c->lr = lr;
    if (g_unwind)
        return;
    c->r[3] = px; c->r[4] = py;
    WRF32(px, (float)c->f[1]);
    WRF32(py, (float)c->f[2]);
}

void DECOMP_BRIDGE(f_000CA4D4)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCA4D4u);
    vec2_rotate_to((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (double_t_)c->f[1], (double_t_)c->f[2]);
}
