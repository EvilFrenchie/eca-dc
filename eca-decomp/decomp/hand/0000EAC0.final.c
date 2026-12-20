/* hand-written: 0xEAC0 is a shared epilogue (other functions branch to it as their tail): restores r31 and pops a 48-byte frame.
   Ghidra drafted it empty, so the decompiled version left the frame on the stack. */
#include "decomp_rt.h"

void d_0000EAC0(void)
{
    cpu_t *c = g_cpu;
    c->r[31] = RD32(c->r[1] + 44u);
    c->r[1] += 48u;
}

void DECOMP_BRIDGE(f_0000EAC0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xEAC0u);
    d_0000EAC0();
}
