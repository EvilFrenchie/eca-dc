/* hand-written: 0x7FAA8 transforms (x, y, z) by the current matrix (0xCBC74, native, which
   returns the result in f1, f2, f3) and stores the three floats at r3 (the last argument, as the callers' drafts pass it), which it
   returns unchanged.
   Ghidra lost the r3 argument and saw only the f1 result. A leaf with no frame: it keeps LR in r4
   across the call (r4 = LR on return, as the original leaves it). */
#include "decomp_rt.h"

uint32_t mtx_rotate_vec_store2(double_t_ x, double_t_ y, double_t_ z, uint32_t out)
{
    enum { DFUNC_ = 0x7FAA8 };
    uint32_t lr = g_cpu->lr;
    g_cpu->f[1] = (fpr_t)x; g_cpu->f[2] = (fpr_t)y; g_cpu->f[3] = (fpr_t)z;
    g_cpu->r[3] = out;
    g_cpu->r[4] = lr;
    g_cpu->lr = DFUNC_;
    mtx_rotate_vec_ppc(g_cpu);
    WRF32(out, (float)g_cpu->f[1]);
    WRF32(out + 4u, (float)g_cpu->f[2]);
    WRF32(out + 8u, (float)g_cpu->f[3]);
    g_cpu->lr = lr;
    return out;
}

void DECOMP_BRIDGE(f_0007FAA8)(cpu_t *c)
{
    TRACE_ENTER(c, 0x7FAA8u);
    c->r[3] = (uint32_t)mtx_rotate_vec_store2((double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3], (uint32_t)c->r[3]);
}
