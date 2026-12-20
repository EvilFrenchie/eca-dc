/* hand-written: 0xEE50 is a shared epilogue (other functions branch to it as their tail): pops a 16-byte frame.
   Ghidra drafted it empty, so the decompiled version left the frame on the stack. */
#include "decomp_rt.h"

void d_0000EE50(void)
{
    cpu_t *c = g_cpu;
    c->r[1] += 16u;
}

void DECOMP_BRIDGE(f_0000EE50)(cpu_t *c)
{
    TRACE_ENTER(c, 0xEE50u);
    d_0000EE50();
}
