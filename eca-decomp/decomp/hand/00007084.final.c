/* hand-written: 0x7084 is a second entry into the function at 0x7080, past its stwu r1,-32(r1):
   callers that branch here have pushed the 32-byte frame already. It saves LR in that frame,
   reads a value through 0x78B84 into the frame (r3 = r1 + 8, r4 = the word at 0x1F00A0), and
   returns the float at r1 + 16 plus the constant at 0xDE860, popping the frame. The converted
   version did not pop it (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

double_t_ d_00007084(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[0] = c->lr;
    WR32(c->r[1] + 36u, c->r[0]);
    c->r[9] = 0x1F0000u;
    c->r[4] = RD32(0x1F00A0u);
    c->r[3] = c->r[1] + 8u;
    c->lr = 0x709Cu;
    f_00078B84(c);
    if (g_unwind == 0x709Cu)
        g_unwind = 0;
    else if (__builtin_expect(g_unwind != 0, 0))
        return c->f[1];
    c->f[0] = mem_rf32(c->r[1] + 16u);
    c->r[10] = 0xDE860u;
    c->f[1] = mem_rf32(0xDE860u);
    c->f[1] = RS(c->f[0] + c->f[1]);
    c->r[0] = RD32(c->r[1] + 36u);
    c->lr = c->r[0];
    c->r[1] += 32u;
    if (c->lr != lr0)
        lr_jump(c);
    return c->f[1];
}

void DECOMP_BRIDGE(f_00007084)(cpu_t *c)
{
    TRACE_ENTER(c, 0x7084u);
    c->f[1] = (fpr_t)d_00007084();
}
