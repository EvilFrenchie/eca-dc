/* hand-written: 0xE5B0 is a shared epilogue (other functions branch to it as their tail): restores r31 and f19 and pops a 240-byte frame.
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_0000E5B0(void)
{
    cpu_t *c = g_cpu;
    c->r[31] = RD32(c->r[1] + 132u);
    c->f[19] = mem_rf64(c->r[1] + 136u);
    c->r[1] += 240u;
}

void DECOMP_BRIDGE(f_0000E5B0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xE5B0u);
    d_0000E5B0();
}
