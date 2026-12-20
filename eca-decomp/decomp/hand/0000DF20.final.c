/* hand-written: 0xDF20 is a shared epilogue (other functions branch to it as their tail): restores f19 and pops a 208-byte frame.
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_0000DF20(void)
{
    cpu_t *c = g_cpu;
    c->f[19] = mem_rf64(c->r[1] + 104u);
    c->r[1] += 208u;
}

void DECOMP_BRIDGE(f_0000DF20)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDF20u);
    d_0000DF20();
}
