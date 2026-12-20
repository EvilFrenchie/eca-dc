/* hand-written: 0xD34C4 (kernel) writes a PCI configuration register. Kernel assembly with its own
   convention: register r3, device r4, bus r5, function r6, size r8 (1, 2 or 4), the value in r7. The board revision (the word at 0x84, upper half) picks the bridge: revision 2 has
   its address / data ports at 0xFEC00CF8 / 0xFEE00CFC, others at 0xF0800CF8 / 0xF0C00CFC. It writes
   the configuration address (little-endian), then jumps through LR to the size's write at
   0xD351C + 12 * size, which stores the data port (byte, or byte-reversed halfword / word) and
   returns through the LR it kept in r0. Leaves r0, r2, r9, r10 and CR1 as the original does. */
#include "decomp_rt.h"

void pci_config_write(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[10] = RD32(132u) >> 16;
    CMP_U(c, 1, c->r[10], 2u);
    const int rev2 = c->r[10] == 2u;
    c->r[9] = (rev2 ? 0xFEC00000u : 0xF0800000u) | 0xCF8u;
    c->r[10] = 0x80000000u | (c->r[3] & 0xFCu) | ((c->r[4] << 11) & 0xF800u) | ((c->r[5] << 16) & 0xFF0000u)
             | ((c->r[6] << 8) & 0x700u);
    WR32(c->r[9], BSWAP32(c->r[10]));
    c->r[9] = (rev2 ? 0xFEE00000u : 0xF0C00000u) | 0xCFCu;
    c->r[0] = lr0;
    c->r[2] = (uint32_t)((int32_t)c->r[8] * 12);
    c->r[10] = 0xD351Cu + c->r[2];
    c->lr = c->r[10];
    c->r[10] = c->r[3] & 3u;
    switch (c->lr) {
    case 0xD3528u:   /* 1 byte */
        c->lr = c->r[0];
        WR8(c->r[10] + c->r[9], c->r[7]);
        break;
    case 0xD3534u:   /* 2 bytes */
        c->lr = c->r[0];
        WR16(c->r[10] + c->r[9], BSWAP16((uint16_t)c->r[7]));
        break;
    case 0xD354Cu:   /* 4 bytes */
        c->lr = c->r[0];
        WR32(c->r[9], BSWAP32(c->r[7]));
        break;
    default:         /* any other size: wherever the table leads, as the original */
        lr_jump(c);
        return;
    }
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000D34C4)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD34C4u);
    pci_config_write();
}
