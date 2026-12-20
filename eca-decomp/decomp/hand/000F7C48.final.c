/* hand-written: 0xF7C48 is a shared epilogue (other functions branch to it as their tail):
   restores r31 and pops a 48-byte frame. */
#include "decomp_rt.h"

void d_000F7C48(void)
{
    cpu_t *c = g_cpu;
    c->r[31] = RD32(c->r[1] + 44u);
    c->r[1] += 48u;
}

void DECOMP_BRIDGE(f_000F7C48)(cpu_t *c)
{
    TRACE_ENTER(c, 0xF7C48u);
    d_000F7C48();
}
