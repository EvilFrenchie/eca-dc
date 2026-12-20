/* hand-written: 0xCE4FC (kernel) reads a Real3D register: offset r3 (bits 2-5), value in r3. Before
   the DMA device is set up (bit 7 of the flags byte at r13 - 0x7FA0 clear, see 0xCE2AC) it reads
   0x84000000 + offset directly (little-endian); afterwards it waits while the device is busy
   (bit 7 of the byte at 0xC200000C), writes the register's address (0x80000000 + offset) to
   0xC2000010 and reads the value from 0xC2000014. Leaves r0, r8-r10 and CR0 as the original. */
#include "decomp_rt.h"

uint32_t r3d_reg_read(uint32_t reg)
{
    cpu_t *c = g_cpu;
    c->r[10] = RD8(c->r[13] - 0x7FA0u);
    c->r[0] = (c->r[10] << 24) & 0x80000000u;
    CR0_SET(c, (int32_t)c->r[0]);
    if (c->r[0] == 0) {
        c->r[10] = 0x84000000u | (reg & 0x3Cu);
        c->r[3] = BSWAP32(RD32(c->r[10]));
        return c->r[3];
    }
    c->r[10] = 0xC2000000u;
    for (;;) {   /* busy-wait while the device's busy bit is set */
        c->r[9] = RD8(c->r[10] + 12u);
        c->r[0] = (c->r[9] << 24) & 0x80000000u;
        CR0_SET(c, (int32_t)c->r[0]);
        if (c->r[0] == 0)
            break;
        IRQ_POLL(c, 0xCE524u);
    }
    c->r[9] = 0x80000000u | (reg & 0xFCu);
    c->r[8] = c->r[10] + 16u;
    WR32(c->r[8], BSWAP32(c->r[9]));
    c->r[8] = c->r[10] + 20u;
    c->r[3] = BSWAP32(RD32(c->r[8]));
    return c->r[3];
}

void DECOMP_BRIDGE(f_000CE4FC)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCE4FCu);
    c->r[3] = r3d_reg_read(c->r[3]);
}
