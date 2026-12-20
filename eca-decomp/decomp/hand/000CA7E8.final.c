/* hand-written: 0xCA7E8 transforms (x, y, z) by the current matrix (0xCBC74, native, which returns
   the result in f1, f2, f3) and stores the three floats through r3, r4, r5. Ghidra saw only the f1
   result and stored the unchanged y and z. The original pushes two 16-byte frames (LR, then r3-r5);
   the callee here is native, so only the stack depth matters to it. */
#include "decomp_rt.h"

void mtx_rotate_vec_to(uint32_t px, uint32_t py, uint32_t pz, double_t_ x, double_t_ y, double_t_ z)
{
    enum { DFUNC_ = 0xCA7E8 };
    GFRAME(32);
    uint32_t lr = g_cpu->lr;
    WR32(sp0_ - 16u, lr);   /* plain subtracts, no back chain: LR at the first frame's base */
    WR32(sp0_ - 32u, px);
    WR32(sp0_ - 32u + 4u, py);
    WR32(sp0_ - 32u + 8u, pz);
    g_cpu->f[1] = (fpr_t)x; g_cpu->f[2] = (fpr_t)y; g_cpu->f[3] = (fpr_t)z;
    g_cpu->lr = 0xCA7E8u;
    mtx_rotate_vec_ppc(g_cpu);
    WRF32(px, (float)g_cpu->f[1]);
    WRF32(py, (float)g_cpu->f[2]);
    WRF32(pz, (float)g_cpu->f[3]);
    g_cpu->r[3] = px; g_cpu->r[4] = py; g_cpu->r[5] = pz;   /* reloaded from the stack, as the original */
    g_cpu->lr = lr;
}

void DECOMP_BRIDGE(f_000CA7E8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCA7E8u);
    mtx_rotate_vec_to((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3]);
}
