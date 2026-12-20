/* hand-written: 0xD347C is one of 0xD340C's size fragments (2 bytes), reached through LR: restores
   LR from r0 and reads the PCI data port's halfword at r9 + r10 (byte-reversed) into r7. */
#include "decomp_rt.h"

void d_000D347C(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->lr = c->r[0];
    c->r[7] = BSWAP16(RD16(c->r[10] + c->r[9]));
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000D347C)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD347Cu);
    d_000D347C();
}
