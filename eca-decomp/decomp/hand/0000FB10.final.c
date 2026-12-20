/* hand-written: 0xFB10 is a shared epilogue (other functions branch to it as their tail): pops a 16-byte frame.
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_0000FB10(void)
{
    cpu_t *c = g_cpu;
    c->r[1] += 16u;
}

void DECOMP_BRIDGE(f_0000FB10)(cpu_t *c)
{
    TRACE_ENTER(c, 0xFB10u);
    d_0000FB10();
}
