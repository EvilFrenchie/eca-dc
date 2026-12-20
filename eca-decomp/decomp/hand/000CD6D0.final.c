/* hand-written: 0xCD6D0 turns interrupts back on (pair of 0xCD708): writes the saved interrupt mask
   (byte at r13 - 0x7FF4) to the interrupt controller (0xF1180010, byte-reversed) and to 0xFE100014,
   reads that back (posting the write), then sets MSR[EE] (msr_changed may deliver a pending
   interrupt right here, as on the hardware). Leaves r2 = 0xFE100000, r5 = 0xF1180010, r3 = the new
   MSR, and CR bit 0 as the original's cror leaves it (unchanged). */
#include "decomp_rt.h"

uint32_t irq_restore(void)
{
    cpu_t *c = g_cpu;
    uint32_t mask = RD8(c->r[13] - 0x7FF4u);
    c->r[5] = 0xF1180010u;
    WR32(0xF1180010u, BSWAP32(mask));
    c->r[2] = 0xFE100000u;
    WR8(0xFE100014u, mask);
    (void)RD8(0xFE100014u);
    c->r[3] = c->msr | 0x8000u;
    c->msr = c->r[3];
    msr_changed(c);
    return c->r[3];   /* callers read it (the MSR) */
}

void DECOMP_BRIDGE(f_000CD6D0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCD6D0u);
    c->r[3] = irq_restore();
}
