/* hand-written: 0x69BC is a shared epilogue (other functions branch to it as their tail): restores r29-r31 and pops a 48-byte frame.
   Ghidra drafted it empty or without the frame, so the converted version left the frame on the stack
   (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

void d_000069BC(void)
{
    cpu_t *c = g_cpu;
    c->r[29] = RD32(c->r[1] + 36u);
    c->r[30] = RD32(c->r[1] + 40u);
    c->r[31] = RD32(c->r[1] + 44u);
    c->r[1] += 48u;
}

void DECOMP_BRIDGE(f_000069BC)(cpu_t *c)
{
    TRACE_ENTER(c, 0x69BCu);
    d_000069BC();
}
