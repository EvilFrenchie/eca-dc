/* hand-written: 0x8C00 is a shared epilogue (other functions branch to it as their tail): pops a 64-byte frame.
   Ghidra drafted it empty, so the decompiled version left the frame on the stack. */
#include "decomp_rt.h"

void d_00008C00(void)
{
    cpu_t *c = g_cpu;
    c->r[1] += 64u;
}

void DECOMP_BRIDGE(f_00008C00)(cpu_t *c)
{
    TRACE_ENTER(c, 0x8C00u);
    d_00008C00();
}
