/* hand-written: 0xD7080 (kernel, boot) sets up the MMU. By board revision (the upper half of the
   word at 0x84): the 16 segment registers from a ROM table of (flags, offset) pairs (0xFF800000 for
   revision 2, 0xFF7FFFFC + 4 otherwise; mtsrin is a no-op here), SDR1 = 0xFF800000, a TLB flush of
   32 pages (tlbie / sync: no-ops), and the 603's three TLB-miss vectors (0x1000, 0x1100, 0x1200)
   patched with absolute branches (ba) to that revision's handlers. Register-level: r3-r8 and CR0
   as the original leaves them. */
#include "decomp_rt.h"

void mmu_setup(void)
{
    cpu_t *c = g_cpu;
    static const uint32_t miss[2][3] = { { 0xD71DCu, 0xD7264u, 0xD72F4u }, { 0xD73A0u, 0xD7428u, 0xD7488u } };
    c->r[3] = RD32(132u) >> 16;
    CMP_U(c, 0, c->r[3], 2u);
    const int rev2 = c->r[3] == 2u;
    c->r[3] = rev2 ? 0xFF80007Cu : 0xFF7FFFFCu;
    c->r[8] = c->r[3] + 4u;
    c->r[4] = 0u;
    c->r[5] = 16u;
    do {   /* segment registers (mtsrin r6,r4): no MMU here, the values only */
        c->r[3] += 4u;
        c->r[6] = RD32(c->r[3]);
        c->r[3] += 4u;
        c->r[7] = RD32(c->r[3]);
        c->r[7] += c->r[8];
        c->r[6] &= 0xFF000000u;
        c->r[6] = (ROTL32(c->r[7], 24) & 0xFFFFFFu) | c->r[6];
        c->r[4] += 0x10000000u;
        uint32_t a = c->r[5];
        c->r[5] = a - 1u;
        c->ca = c->r[5] < a;
        CR0_SET(c, (int32_t)c->r[5]);
        if (c->r[5] != 0u)
            IRQ_POLL(c, rev2 ? 0xD716Cu : 0xD70C8u);
    } while (c->r[5] != 0u);
    c->r[3] = 0xFF800000u;
    spr_write(c, 25, c->r[3]);   /* SDR1 */
    c->r[3] = 0u;
    c->r[4] = 32u;
    do {   /* tlbie / tlbsync per page: no-ops */
        c->r[3] += 4096u;
        uint32_t a = c->r[4];
        c->r[4] = a - 1u;
        c->ca = c->r[4] < a;
        CR0_SET(c, (int32_t)c->r[4]);
        if (c->r[4] != 0u)
            IRQ_POLL(c, rev2 ? 0xD7198u : 0xD70F4u);
    } while (c->r[4] != 0u);
    c->r[4] = 0x48000002u;   /* ba */
    for (int k = 0; k < 3; k++) {
        c->r[3] = 0xD0000u;
        c->r[3] = (c->r[4] & 0xFC000003u) | (miss[rev2][k] & 0x3FFFFFCu);
        WR32(0x1000u + 0x100u * (uint32_t)k, c->r[3]);
    }
}

void DECOMP_BRIDGE(f_000D7080)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD7080u);
    mmu_setup();
}
