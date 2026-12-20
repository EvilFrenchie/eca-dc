/* hand-written: 0x74F0C stores the eight results of 0x74E30(i) (f1-f8) through the pointers in
   r4-r10 and a ninth from the caller's outgoing parameter area (r1 + 8), which it loads into r16
   without saving it (assembly; kept). Ghidra's signature also lists f1-f8 as inputs (they are
   overwritten) and r4 as an integer: kept as it is, so callers' drafts match. */
#include "decomp_rt.h"

void table8_store(double_t_ f1, double_t_ f2, double_t_ f3, double_t_ f4, double_t_ f5, double_t_ f6, double_t_ f7, double_t_ f8, uint32_t idx, uint32_t p0, uint32_t p1, uint32_t p2, uint32_t p3, uint32_t p4, uint32_t p5, uint32_t p6, uint32_t p7)
{
    enum { DFUNC_ = 0x74F0C, DRET_ = 0x74F0C | 2 };
    cpu_t *c = g_cpu;
    (void)f1; (void)f2; (void)f3; (void)f4; (void)f5; (void)f6; (void)f7; (void)f8;
    uint32_t lr = c->lr;
    c->r[1] -= 16u;
    uint32_t sp = c->r[1];
    WR32(sp, lr);
    c->r[16] = p7;
    c->r[3] = idx;
    c->r[4] = p0; c->r[5] = p1; c->r[6] = p2; c->r[7] = p3; c->r[8] = p4; c->r[9] = p5; c->r[10] = p6;
    c->lr = DRET_;
    table8_load_ppc(c);
    if (g_unwind)
        return;
    WRF32(p0, (float)c->f[1]);
    WRF32(p1, (float)c->f[2]);
    WRF32(p2, (float)c->f[3]);
    WRF32(p3, (float)c->f[4]);
    WRF32(p4, (float)c->f[5]);
    WRF32(p5, (float)c->f[6]);
    WRF32(p6, (float)c->f[7]);
    WRF32(p7, (float)c->f[8]);
    c->r[0] = RD32(sp);
    c->lr = c->r[0];
    c->r[1] = sp + 16u;
}

void DECOMP_BRIDGE(f_00074F0C)(cpu_t *c)
{
    TRACE_ENTER(c, 0x74F0Cu);
    table8_store(c->f[1], c->f[2], c->f[3], c->f[4], c->f[5], c->f[6], c->f[7], c->f[8], c->r[3], c->r[4],
               c->r[5], c->r[6], c->r[7], c->r[8], c->r[9], c->r[10], mem_r32(c->r[1] + 8u));
}
