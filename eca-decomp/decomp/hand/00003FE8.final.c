/* hand-written: 0x3FE8 is a shared epilogue (other functions branch to it as their tail): restores LR, r29-r31, pops a 32-byte frame and continues in 0x4000 (a tail).
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_00003FE8(void)
{
    cpu_t *c = g_cpu;
    c->r[0] = RD32(c->r[1] + 36u);
    c->lr = c->r[0];
    c->r[29] = RD32(c->r[1] + 20u);
    c->r[30] = RD32(c->r[1] + 24u);
    c->r[31] = RD32(c->r[1] + 28u);
    c->r[1] += 32u;
    f_00004000(c);
}

void DECOMP_BRIDGE(f_00003FE8)(cpu_t *c)
{
    TRACE_ENTER(c, 0x3FE8u);
    d_00003FE8();
}
