/* hand-written: 0xE3B0 is a shared epilogue (other functions branch to it as their tail): restores f19 and pops a 208-byte frame.
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_0000E3B0(void)
{
    cpu_t *c = g_cpu;
    c->f[19] = mem_rf64(c->r[1] + 104u);
    c->r[1] += 208u;
}

void DECOMP_BRIDGE(f_0000E3B0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xE3B0u);
    d_0000E3B0();
}
