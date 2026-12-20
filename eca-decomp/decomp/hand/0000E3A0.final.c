/* hand-written: 0xE3A0 is a shared epilogue (other functions branch to it as their tail): restores r28-r31 and continues in 0xE3B0 (f19, pops the 208-byte frame).
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_0000E3A0(void)
{
    cpu_t *c = g_cpu;
    c->r[28] = RD32(c->r[1] + 88u);
    c->r[29] = RD32(c->r[1] + 92u);
    c->r[30] = RD32(c->r[1] + 96u);
    c->r[31] = RD32(c->r[1] + 100u);
    f_0000E3B0(c);
}

void DECOMP_BRIDGE(f_0000E3A0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xE3A0u);
    d_0000E3A0();
}
