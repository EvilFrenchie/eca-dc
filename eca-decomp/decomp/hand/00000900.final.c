/* hand-written: 0x900, the decrementer exception vector (it branches to 0xCD7F0). Saves r0-r31 in a
   128-byte block 64 bytes below the interrupted r1, then SRR0 / SRR1 / CR / LR / CTR / XER (in
   r26-r31) below that, sets MSR (FP, machine check, address translation: | 0x1032, external
   interrupts off: & ~0x2000), counts the tick in the byte at r13 - 0x7FC5, runs the scheduler tick
   0xCDB54, and restores everything in the reverse order before rfi (here: return to the runtime,
   which resumes the interrupted code). Register-level by nature. */
#include "decomp_rt.h"

void vec_decrementer(void)
{
    cpu_t *c = g_cpu;
    c->r[1] -= 64u;
    for (int k = 0; k < 32; k++)
        WR32(c->r[1] - 128u + 4u * (uint32_t)k, c->r[k]);
    c->r[1] -= 128u;
    c->r[31] = spr_read(c, 26);   /* SRR0 */
    c->r[30] = spr_read(c, 27);   /* SRR1 */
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
    c->r[5] = RD8(c->r[13] - 0x7FC5u) + 1u;
    WR8(c->r[13] - 0x7FC5u, c->r[5]);
    c->lr = 0xCD840u;
    f_000CDB54(c);
    if (g_unwind == 0xCD840u)
        g_unwind = 0;
    else if (__builtin_expect(g_unwind != 0, 0))
        return;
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
    for (int k = 2; k < 32; k++)
        c->r[k] = RD32(c->r[1] + 8u + 4u * (uint32_t)(k - 2));
    c->r[0] = RD32(c->r[1]);
    c->r[1] = RD32(c->r[1] + 4u);
    c->r[1] += 64u;
    /* rfi */
}

void DECOMP_BRIDGE(f_00000900)(cpu_t *c)
{
    TRACE_ENTER(c, 0x900u);
    vec_decrementer();
}
