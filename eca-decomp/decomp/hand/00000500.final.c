/* hand-written: 0x500, the external interrupt vector (it branches to 0xCD720). Saves the registers
   as 0x900 does, sets the MSR, acknowledges (0xCE6C8, 0xD21E8), reads the pending sources (the
   byte at 0xFE100018 masked by the enabled set at r13 - 0x7FF4) into CR field 7, and runs each
   pending source's handler: bit 6 (0x02: the serial port, 0xD2270, only when the transmit queue's
   flag at r13 - 0x7A3F has bit 6 set), then bits 0, 1 (the decrementer handler 0xCD8C0), 2, 3,
   5, 4, 7, 6 (CR bits 31 - n, re-read after each call, as the original: a handler may change CR).
   Restores everything and returns (rfi) with r3 = 5 left. Register-level by nature. */
#include "decomp_rt.h"

#define V500_CALL(ra, fn)                                 \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)
#define V500_BIT(sh) ((c->cr >> (sh)) & 1u)

void vec_external_irq(void)
{
    cpu_t *c = g_cpu;
    c->r[1] -= 64u;
    {   /* the 32 registers: straight into the stack page when the block is in one allocated page */
        uint32_t a = c->r[1] - 128u;
        uint8_t *p;
        if (a < 0x800000u && !(a & 3u) && (a >> 16) == ((a + 127u) >> 16) && (p = RAM_WPAGE(a)) != 0) {
            uint32_t *q = (uint32_t *)(p + (a & 0xFFFFu));
            for (int k = 0; k < 32; k++)
                q[k] = c->r[k];
        } else
            for (int k = 0; k < 32; k++)
                WR32(a + 4u * (uint32_t)k, c->r[k]);
    }
    c->r[1] -= 128u;
    c->r[31] = spr_read(c, 26);
    c->r[30] = spr_read(c, 27);
    c->r[29] = c->cr;
    c->r[28] = c->lr;
    c->r[27] = c->ctr;
    c->r[26] = (c->so << 31) | (c->ca << 29);
    for (int k = 26; k < 32; k++)
        WR32(c->r[1] - 24u + 4u * (uint32_t)(k - 26), c->r[k]);
    c->r[1] -= 64u;
    c->r[5] = (c->msr & 0xFFFFDFFFu) | 0x1032u;
    c->msr = c->r[5];
    msr_changed(c);
    V500_CALL(0xCD764u, r3d_dma_advance_ppc);
    V500_CALL(0xCD768u, irq_acknowledge_ppc);
    c->r[3] = 0xFE100000u;
    c->r[3] = RD8(c->r[3] + 24u);
    c->r[4] = RD8(c->r[13] - 0x7FF4u);
    c->r[3] &= c->r[4];
    c->r[5] = c->r[3] & 0xFFu;
    c->cr = (c->r[5] & 0xFFu) | (c->cr & 0xFFFFFF00u);   /* mtcrf: CR7 (and CR6) */
    if (V500_BIT(9)) {
        c->r[3] = RD8(c->r[13] - 0x7A3Fu);
        c->r[0] = ROTL32(c->r[3], 25) & 0x80000000u;
        CR0_SET(c, (int32_t)c->r[0]);
        if (c->r[0] != 0u)
            V500_CALL(0xCD794u, f_000D2270);
    }
    if (V500_BIT(0)) V500_CALL(0xCD798u, f_000CD89C);
    if (V500_BIT(1)) V500_CALL(0xCD79Cu, frame_tick_irq_ppc);
    if (V500_BIT(2)) V500_CALL(0xCD7A0u, f_000CD98C);
    if (V500_BIT(3)) V500_CALL(0xCD7A4u, f_000CD930);
    if (V500_BIT(5)) V500_CALL(0xCD7A8u, f_000CDA1C);
    if (V500_BIT(4)) V500_CALL(0xCD7ACu, f_000CD878);
    if (V500_BIT(7)) V500_CALL(0xCD7B0u, f_000CDA08);
    if (V500_BIT(6)) V500_CALL(0xCD7B4u, f_000CD9E8);
    c->r[3] = 5u;
    c->r[1] += 64u;
    for (int k = 26; k < 32; k++)
        c->r[k] = RD32(c->r[1] - 24u + 4u * (uint32_t)(k - 26));
    c->so = c->r[26] >> 31;
    c->ca = (c->r[26] >> 29) & 1u;
    c->ctr = c->r[27];
    c->lr = c->r[28];
    c->cr = c->r[29];
    spr_write(c, 27, c->r[30]);
    spr_write(c, 26, c->r[31]);
    {
        uint32_t a = c->r[1] + 8u;
        if (a < 0x800000u && !(a & 3u) && (a >> 16) == ((a + 119u) >> 16)) {
            const uint32_t *q = (const uint32_t *)RAM_RPTR(a);
            for (int k = 2; k < 32; k++)
                c->r[k] = q[k - 2];
        } else
            for (int k = 2; k < 32; k++)
                c->r[k] = RD32(a + 4u * (uint32_t)(k - 2));
    }
    c->r[0] = RD32(c->r[1]);
    c->r[1] = RD32(c->r[1] + 4u);
    c->r[1] += 64u;
    /* rfi */
}

void DECOMP_BRIDGE(f_00000500)(cpu_t *c)
{
    TRACE_ENTER(c, 0x500u);
    vec_external_irq();
}
