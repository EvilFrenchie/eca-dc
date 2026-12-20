/* hand-written: 0x63D4 is the second half of the function before it, entered past that function's
   prologue (the mapper made it a function of its own): r7 = 0xE0000, r28 = the object's vector
   (r1 + 8 of the 176-byte frame), r29 = the object. It fills the vector with the constant at
   0xDE79C, resets it through 0x2CDF0, transforms it through 0x77A14 into the frame (r1 + 40),
   copies the result to the object at +92 and +108 with a 0xCA45C call after each (the result in
   f1 goes to +104 / +120), then restores r28-r31 and f19 and pops the frame. Converted, it kept
   the frame (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

#define D63D4_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

static void d63d4_copy3(cpu_t *c, uint32_t at)   /* r1 + 40..48 to the object at +at, then f1-f3 */
{
    c->r[0] = RD32(c->r[1] + 40u);
    c->r[10] = RD32(c->r[1] + 44u);
    c->r[8] = RD32(c->r[1] + 48u);
    c->r[9] = c->r[29] + at;
    WR32(c->r[29] + at, c->r[0]);
    WR32(c->r[9] + 4u, c->r[10]);
    WR32(c->r[9] + 8u, c->r[8]);
    c->f[1] = mem_rf32(c->r[29] + at);
    c->f[2] = mem_rf32(c->r[29] + at + 4u);
    c->f[3] = mem_rf32(c->r[29] + at + 8u);
}

void d_000063D4(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[7] += 0xFFFFE79Cu;   /* 0xDE79C */
    c->f[19] = mem_rf32(c->r[7]);
    c->r[3] = c->r[28];
    mem_wf32(c->r[1] + 8u, (float)c->f[19]);
    mem_wf32(c->r[1] + 12u, (float)c->f[19]);
    mem_wf32(c->r[28] + 8u, (float)c->f[19]);
    D63D4_CALL(0x63F0u, vec_hook_ppc);
    c->r[3] = c->r[29];
    c->r[0] = 0u;
    c->r[4] = c->r[28];
    c->r[5] = c->r[1] + 24u;
    WR32(c->r[1] + 24u, c->r[0]);
    WR32(c->r[1] + 28u, c->r[0]);
    WR32(c->r[1] + 32u, c->r[0]);
    mem_wf32(c->r[1] + 40u, (float)c->f[19]);
    mem_wf32(c->r[1] + 44u, (float)c->f[19]);
    mem_wf32(c->r[1] + 48u, (float)c->f[19]);
    D63D4_CALL(0x641Cu, f_00077A14);
    d63d4_copy3(c, 92u);
    D63D4_CALL(0x6448u, vec_length_ppc);
    mem_wf32(c->r[29] + 104u, (float)c->f[1]);
    d63d4_copy3(c, 108u);
    D63D4_CALL(0x6478u, vec_length_ppc);
    mem_wf32(c->r[29] + 120u, (float)c->f[1]);
    c->r[0] = RD32(c->r[1] + 180u);
    c->lr = c->r[0];
    c->r[28] = RD32(c->r[1] + 56u);
    c->r[29] = RD32(c->r[1] + 60u);
    c->r[30] = RD32(c->r[1] + 64u);
    c->r[31] = RD32(c->r[1] + 68u);
    c->f[19] = mem_rf64(c->r[1] + 72u);
    c->r[1] += 176u;
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000063D4)(cpu_t *c)
{
    TRACE_ENTER(c, 0x63D4u);
    d_000063D4();
}
