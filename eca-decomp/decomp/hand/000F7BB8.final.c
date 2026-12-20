/* hand-written: 0xF7BB8 is the second half of an object constructor, entered past its first half
   with r31 = the object, r9 = its header, r30 = the flags, CR0 set by the first half, in a 48-byte
   frame (LR at +52, r30 at +40, r31 at +44). It installs the vtable 0x2BA90; with CR0.EQ it copies
   the class header to the frame (r1 + 8) and continues in 0xF7C00 (a tail); otherwise it links the
   object (0x77204), with flag 2 also calls 0xF7B74, and returns through the shared epilogue
   0xF7C48. */
#include "decomp_rt.h"

#define F7BB8_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

void d_000F7BB8(void)
{
    cpu_t *c = g_cpu;
    c->r[10] = 0x30000u;
    c->r[5] = 0x2BA90u;
    WR32(c->r[9] + 48u, c->r[5]);
    if ((c->cr >> 29) & 1u) {   /* CR0.EQ (the first half's compare) */
        c->r[0] = RD32(0x2BA90u);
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
        f_000F7C00(c);
        return;
    }
    c->r[3] = c->r[31];
    c->r[4] = 0u;
    F7BB8_CALL(0xF7C28u, f_00077204);
    c->r[0] = c->r[30] & 2u;
    CR0_SET(c, (int32_t)c->r[0]);
    if (c->r[0] != 0u) {
        c->r[3] = RD32(c->r[31]);
        c->r[4] = 0u;
        F7BB8_CALL(0xF7C3Cu, f_000F7B74);
    }
    c->r[0] = RD32(c->r[1] + 52u);
    c->lr = c->r[0];
    c->r[30] = RD32(c->r[1] + 40u);
    f_000F7C48(c);
}

void DECOMP_BRIDGE(f_000F7BB8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xF7BB8u);
    d_000F7BB8();
}
