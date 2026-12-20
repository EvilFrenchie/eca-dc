/* hand-written: 0xF800 is a shared epilogue (other functions branch to it as their tail): restores r30 / r31 and pops a 96-byte frame.
   Ghidra drafted it empty, so the decompiled version left the frame on the stack. */
#include "decomp_rt.h"

void d_0000F800(void)
{
    cpu_t *c = g_cpu;
    c->r[30] = RD32(c->r[1] + 88u);
    c->r[31] = RD32(c->r[1] + 92u);
    c->r[1] += 96u;
}

void DECOMP_BRIDGE(f_0000F800)(cpu_t *c)
{
    TRACE_ENTER(c, 0xF800u);
    d_0000F800();
}
