/* hand-written: 0x3330 is the second half of an object constructor, entered past its prologue (the
   mapper made it a function of its own) with r31 = the object, r30 / r29 = its position and a
   3-word vector, f19 = a scale, CR2.EQ set by the first half, in a 160-byte frame. It links the
   object (0xA4A04 on its +36 list), installs the vtable 0x4E70 (and, with CR2.EQ, a copy of the
   class header in the frame), stores position / vector / scale, registers two callbacks through
   0xDC1BC, and returns the object in r3, restoring r29-r31, f19 and CR2 and popping the frame.
   Converted, it kept the frame (found by the shadow test in a bot run to the ending). */
#include "decomp_rt.h"

#define D3330_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return c->r[3];                               \
    } while (0)

uint32_t d_00003330(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[3] = c->r[31] + 36u;
    WR32(c->r[31], c->r[3]);
    D3330_CALL(0x333Cu, f_000A4A04);
    c->r[9] = RD32(c->r[31]);
    c->r[10] = 0u;
    c->r[5] = 20080u;   /* 0x4E70 */
    WR32(c->r[9] + 48u, c->r[5]);
    if ((c->cr >> 21) & 1) {   /* CR2.EQ */
        c->r[0] = RD32(20080u);
        c->r[10] = RD32(c->r[5] + 8u);
        c->r[8] = RD32(c->r[5] + 12u);
        c->r[7] = RD32(c->r[5] + 16u);
        c->r[6] = RD32(c->r[5] + 20u);
        WR32(c->r[1] + 8u, c->r[0]);
        c->r[0] = RD32(c->r[5] + 4u);
        c->r[9] = c->r[1] + 8u;
        WR32(c->r[9] + 8u, c->r[10]);
        WR32(c->r[9] + 12u, c->r[8]);
        WR32(c->r[9] + 16u, c->r[7]);
        WR32(c->r[9] + 20u, c->r[6]);
        WR32(c->r[9] + 4u, c->r[0]);
        c->r[10] = RD32(c->r[31]);
        WR32(c->r[10] + 48u, c->r[9]);
        c->r[0] = RD32(c->r[31]);
        c->r[9] = RD16(c->r[5] + 8u);
        {
            uint32_t a = c->r[0];
            c->r[0] = a + 0xFFFFFFDCu;
            c->ca = c->r[0] < a;
        }
        c->r[0] = c->r[31] - c->r[0];
        c->r[9] = c->r[9] + c->r[0];
        WR16(c->r[1] + 16u, c->r[9]);
    }
    c->f[0] = mem_rf32(c->r[30]);
    mem_wf32(c->r[31] + 4u, (float)c->f[0]);
    c->f[0] = mem_rf32(c->r[30] + 4u);
    c->r[5] = 16u;
    mem_wf32(c->r[31] + 8u, (float)c->f[0]);
    c->f[0] = mem_rf32(c->r[30] + 8u);
    c->r[9] = c->r[31] + 16u;
    mem_wf32(c->r[31] + 12u, (float)c->f[0]);
    c->r[0] = RD32(c->r[29]);
    c->r[10] = RD32(c->r[29] + 4u);
    c->r[8] = RD32(c->r[29] + 8u);
    c->r[6] = 0xE0000u;
    WR32(c->r[31] + 16u, c->r[0]);
    WR32(c->r[9] + 4u, c->r[10]);
    WR32(c->r[9] + 8u, c->r[8]);
    c->r[3] = RD32(c->r[31]);
    c->r[6] += 0xFFFFDC08u;   /* 0xDDC08 */
    mem_wf32(c->r[31] + 32u, (float)c->f[19]);
    c->r[0] = 0xFFFFFFFFu;
    WR32(c->r[31] + 28u, c->r[0]);
    c->r[9] = 0xE0000u;
    c->r[4] = RD32(0xDDC80u);
    c->r[7] = c->r[31];
    D3330_CALL(0x3404u, f_000DC1BC);
    c->r[3] = RD32(c->r[31]);
    c->r[9] = 0xE0000u;
    c->r[4] = RD32(0xDDC88u);
    c->r[5] = 0x10000u;
    c->r[6] = 0xDDC20u;
    c->r[7] = c->r[31];
    D3330_CALL(0x3424u, f_000DC1BC);
    c->r[3] = c->r[31];
    c->r[0] = RD32(c->r[1] + 164u);
    c->r[12] = RD32(c->r[1] + 40u);
    c->lr = c->r[0];
    c->r[29] = RD32(c->r[1] + 44u);
    c->r[30] = RD32(c->r[1] + 48u);
    c->r[31] = RD32(c->r[1] + 52u);
    c->f[19] = mem_rf64(c->r[1] + 56u);
    c->cr = (c->r[12] & 0xF00000u) | (c->cr & 0xFF0FFFFFu);   /* mtcrf: CR2 */
    c->r[1] += 160u;
    if (c->lr != lr0)
        lr_jump(c);
    return c->r[3];
}

void DECOMP_BRIDGE(f_00003330)(cpu_t *c)
{
    TRACE_ENTER(c, 0x3330u);
    c->r[3] = d_00003330();
}
